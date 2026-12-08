-- MSV4 water-balance model inputs (2026-12-07).
--
-- receiver-snapshot's water-balance.ts (the cloud port of MSV4/scripts/msv4_watering_model.py, the
-- 2026-12-07 default: a running water balance credited by each watering's measured refill) replaces
-- region.ts for moisture-scale-4 probes. It needs more than the hourly median moisture number: per
-- hour, the share of readings reading nothing conducting, the median stored number of the others,
-- the direct capacitance Cd, the contact capacitance Cm, Rsoil and the tip temperature. Those are
-- decoded here from msv2_sensor_history exactly as MSV4/scripts/msv4_experimental_moisture.py
-- parse() does (raw_fdc_counts = Rsoil in 0.1 ohm, 4,000,000 = open; bare_tank_fdc_counts packs
-- Cd in 0.01 pF at bits 32-47 and Cm in 0.1 pF at bits 0-15), and the model's reference
-- (cloud_hour_rows() in that script) aggregates the same way.
--
-- It replays a probe's record from its insertion, so it reads up to 400 days back (region.ts kept
-- a stored line instead and reads 60). The soil capacitance needs the board's Cd in air: taken by
-- the model from the air hours before the first insertion, or from msv4_sensor_air_reference when
-- a value is stored there by hand.

alter table public.msv2_sensor_hourly_moisture
  add column if not exists n_rows integer,
  add column if not exists open_share numeric,
  add column if not exists y_soil numeric,
  add column if not exists cd_pf numeric,
  add column if not exists cm_pf numeric,
  add column if not exists rsoil_ohm numeric,
  add column if not exists tip_c numeric;

create table if not exists public.msv4_sensor_air_reference (
  receiver_id text not null,
  sensor_id integer not null,
  cd_air_pf numeric not null,          -- Cd with the blade in air, on the Cp compiled into its firmware
  set_at timestamptz not null default now(),
  note text,
  primary key (receiver_id, sensor_id)
);

alter table public.msv4_sensor_air_reference enable row level security;

create or replace function public.msv2_refresh_sensor_hourly_moisture(
  p_receiver_id text,
  p_since timestamptz
)
returns void
language sql
security definer
set search_path = public
as $$
  insert into public.msv2_sensor_hourly_moisture (receiver_id, sensor_id, moisture_scale, hour, moisture, sample_count,
                                                   n_rows, open_share, y_soil, cd_pf, cm_pf, rsoil_ohm, tip_c)
  select p_receiver_id, i.sensor_id, x.moisture_scale, x.hour, x.moisture, x.sample_count,
         x.n_rows, x.open_share, x.y_soil, x.cd_pf, x.cm_pf, x.rsoil_ohm, x.tip_c
  from generate_series(1, 32) as i(sensor_id)
  cross join lateral (
    select
      p.moisture_scale,
      p.hour,
      percentile_cont(0.50) within group (order by (
        case when p.moisture_scale = 4 and p.raw_fdc_counts >= 600000 then 0 else p.moisture end
      )::numeric) as moisture,
      count(*)::integer as sample_count,
      count(*)::integer as n_rows,
      ((count(*) filter (where p.parsed and p.raw_fdc_counts >= 4000000))
        + (count(*) filter (where not p.parsed and p.moisture = 0)))::numeric / count(*) as open_share,
      percentile_cont(0.50) within group (order by (
        case when p.parsed and p.raw_fdc_counts < 4000000 then p.moisture end)::numeric) as y_soil,
      percentile_cont(0.50) within group (order by (
        case when p.parsed and ((p.bare_tank_fdc_counts >> 32) & 65535) <> 0
             then ((p.bare_tank_fdc_counts >> 32) & 65535) / 100.0 end)::numeric) as cd_pf,
      percentile_cont(0.50) within group (order by (
        case when p.parsed then case when p.raw_fdc_counts >= 4000000 then 0
                                     else (p.bare_tank_fdc_counts & 65535) / 10.0 end end)::numeric) as cm_pf,
      percentile_cont(0.50) within group (order by (
        case when p.parsed and p.raw_fdc_counts < 4000000 then p.raw_fdc_counts / 10.0 end)::numeric) as rsoil_ohm,
      percentile_cont(0.50) within group (order by (p.board_temp_quarter_c / 4.0)::numeric) as tip_c
    from (
      select
        h.moisture_scale,
        h.moisture,
        h.raw_fdc_counts,
        h.bare_tank_fdc_counts,
        h.board_temp_quarter_c,
        floor(extract(epoch from h.received_at) / 3600)::bigint as hour,
        (h.moisture_scale = 4 and h.tank_phase = 1 and h.raw_fdc_counts is not null
          and h.bare_tank_fdc_counts is not null) as parsed
      from public.msv2_sensor_history h
      where h.receiver_id = p_receiver_id
        and h.sensor_id = i.sensor_id
        and h.received_at >= date_trunc('hour', p_since)
        and h.moisture is not null
    ) p
    group by p.moisture_scale, p.hour
  ) x
  on conflict (receiver_id, sensor_id, moisture_scale, hour) do update
    set moisture = excluded.moisture,
        sample_count = excluded.sample_count,
        n_rows = excluded.n_rows,
        open_share = excluded.open_share,
        y_soil = excluded.y_soil,
        cd_pf = excluded.cd_pf,
        cm_pf = excluded.cm_pf,
        rsoil_ohm = excluded.rsoil_ohm,
        tip_c = excluded.tip_c;
$$;

revoke execute on function public.msv2_refresh_sensor_hourly_moisture(text, timestamptz) from public, anon, authenticated;
grant execute on function public.msv2_refresh_sensor_hourly_moisture(text, timestamptz) to service_role;

create or replace function public.msv2_read_sensor_hourly_moisture(
  p_receiver_id text,
  p_lookback_days integer default 60
)
returns jsonb
language plpgsql
security definer
set search_path = public
as $$
declare
  v_result jsonb;
  v_lookback timestamptz := now() - (p_lookback_days || ' days')::interval;
  v_balance_lookback timestamptz := now() - interval '400 days';
  v_last_hour bigint;
begin
  select max(c.hour) into v_last_hour
  from public.msv2_sensor_hourly_moisture c
  where c.receiver_id = p_receiver_id;

  perform public.msv2_refresh_sensor_hourly_moisture(
    p_receiver_id,
    greatest(v_lookback, least(now() - interval '48 hours', coalesce(to_timestamp(v_last_hour * 3600.0), v_lookback)))
  );

  with resets as (
    select sensor_id, reset_at, region_drop, region_mode, region_base, region_top, region_bottom, region_full, region_line_hour
    from public.msv2_sensor_calibration_reset
    where receiver_id = p_receiver_id
  ),
  latest_scale as (
    select i.sensor_id, l.moisture_scale, l.moisture as latest_moisture, l.received_at as latest_at
    from generate_series(1, 32) as i(sensor_id)
    cross join lateral (
      select h.moisture_scale, h.moisture, h.received_at
      from public.msv2_sensor_history h
      where h.receiver_id = p_receiver_id
        and h.sensor_id = i.sensor_id
        and h.received_at >= v_lookback
      order by h.received_at desc
      limit 1
    ) l
  )
  select jsonb_agg(
    jsonb_build_object(
      'sensorId', s.sensor_id,
      'scale', s.moisture_scale,
      'latestMoisture', s.latest_moisture,
      'latestAtMs', floor(extract(epoch from s.latest_at) * 1000),
      'regionDrop', r.region_drop,
      'regionMode', r.region_mode,
      'regionBase', r.region_base,
      'regionTop', r.region_top,
      'regionBottom', r.region_bottom,
      'regionFull', r.region_full,
      'regionLineHour', r.region_line_hour,
      'airCdPf', a.cd_air_pf,
      'hours', coalesce((
        select jsonb_agg(jsonb_build_array(c.hour, round(c.moisture)) order by c.hour)
        from public.msv2_sensor_hourly_moisture c
        where c.receiver_id = p_receiver_id
          and c.sensor_id = s.sensor_id
          and c.moisture_scale = s.moisture_scale
          -- ceil: the hour a reset falls in still holds readings from before it
          and c.hour >= ceil(extract(epoch from greatest(v_lookback, coalesce(r.reset_at, '-infinity'::timestamptz))) / 3600)::bigint
      ), '[]'::jsonb),
      -- [hour, readings, open share, stored number, Cd pF, Cm pF, Rsoil ohm, tip C]; MSV4 only
      'balanceRows', case when s.moisture_scale = 4 then coalesce((
        select jsonb_agg(jsonb_build_array(c.hour, c.n_rows, round(c.open_share, 4), round(c.y_soil, 4),
                                           round(c.cd_pf, 4), round(c.cm_pf, 4), round(c.rsoil_ohm, 4), round(c.tip_c, 4))
                         order by c.hour)
        from public.msv2_sensor_hourly_moisture c
        where c.receiver_id = p_receiver_id
          and c.sensor_id = s.sensor_id
          and c.moisture_scale = 4
          and c.n_rows is not null
          and c.hour >= ceil(extract(epoch from greatest(v_balance_lookback, coalesce(r.reset_at, '-infinity'::timestamptz))) / 3600)::bigint
      ), '[]'::jsonb) else null end
    )
    order by s.sensor_id
  )
  into v_result
  from latest_scale s
  left join resets r on r.sensor_id = s.sensor_id
  left join public.msv4_sensor_air_reference a on a.receiver_id = p_receiver_id and a.sensor_id = s.sensor_id;

  return coalesce(v_result, '[]'::jsonb);
end;
$$;

revoke execute on function public.msv2_read_sensor_hourly_moisture(text, integer) from public, anon, authenticated;
grant execute on function public.msv2_read_sensor_hourly_moisture(text, integer) to service_role;

-- Fill the new columns for every receiver with MSV4 hours, over the model's 400-day reach.
do $$
declare
  r record;
begin
  for r in select distinct receiver_id from public.msv2_sensor_history where moisture_scale = 4 loop
    perform public.msv2_refresh_sensor_hourly_moisture(r.receiver_id, now() - interval '400 days');
  end loop;
end $$;
