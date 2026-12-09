-- MSV4 slope rule review fixes (2026-12-08). Redefines msv2_read_sensor_hourly_moisture (046) with
-- two more fields per sensor; nothing else changes and no table changes.
--
-- latestDisplayMoisture: the latest reading as the display showed it (history.display_moisture,
--   migration 028). receiver-snapshot places an MSV4 sensor's dryBound/wetBound around its latest
--   reading so that the receiver and the dashboard, decoding with their own reading, show the rule's
--   percent. Both decode with the DISPLAYED (filtered) reading, but the bounds were placed around the
--   raw one (history.moisture): an OK at 0 % with raw 32000 and display 31500 decoded to -1 %, WATER
--   NOW. slope.ts now prefers this field and falls back to latestMoisture for older rows.
--
-- airRows: the air hours at the start of an MSV4 probe's record, served only when a calibration reset
--   cuts balanceRows after them. A reset made with the probe in soil otherwise removed the hours the
--   probe's air reference (Cd in air) is taken from, and the rule read "no air reference" until a
--   value was stored by hand (on the sensor-14 record, 23.7825 pF -> none).
--
-- Record: MSV4/docs/MSV4_WATERING_MODEL_TEST_2026-12-07.md, "Review fixes (2026-12-08)".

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
    select i.sensor_id, l.moisture_scale, l.moisture as latest_moisture, l.display_moisture as latest_display_moisture,
           l.received_at as latest_at
    from generate_series(1, 32) as i(sensor_id)
    cross join lateral (
      select h.moisture_scale, h.moisture, h.display_moisture, h.received_at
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
      'latestDisplayMoisture', s.latest_display_moisture,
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
      ), '[]'::jsonb) else null end,
      -- 047: the air hours at the start of the probe's record (the same columns), when a calibration
      -- reset cuts balanceRows after them: the probe's air reference belongs to the board, not to the
      -- pot's watering history. The leading run only, as water-balance.ts autoAirCd() reads it: rows
      -- up to the first hour that is not dry (open share >= 0.5, no soil number, or Rsoil > 50 kohm).
      'airRows', case when s.moisture_scale = 4 and r.reset_at is not null then coalesce((
        select jsonb_agg(jsonb_build_array(a.hour, a.n_rows, a.open_share, a.y_soil, a.cd_pf, a.cm_pf, a.rsoil_ohm, a.tip_c)
                         order by a.hour)
        from (
          select d.*
          from (
            select c.hour, c.n_rows, round(c.open_share, 4) as open_share, round(c.y_soil, 4) as y_soil,
                   round(c.cd_pf, 4) as cd_pf, round(c.cm_pf, 4) as cm_pf, round(c.rsoil_ohm, 4) as rsoil_ohm,
                   round(c.tip_c, 4) as tip_c,
                   count(*) filter (where not (coalesce(round(c.open_share, 4), 0) >= 0.5 or c.y_soil is null
                                               or (c.rsoil_ohm is not null and round(c.rsoil_ohm, 4) > 50000)))
                     over (order by c.hour rows between unbounded preceding and current row) as wet_so_far
            from public.msv2_sensor_hourly_moisture c
            where c.receiver_id = p_receiver_id
              and c.sensor_id = s.sensor_id
              and c.moisture_scale = 4
              and c.n_rows is not null
              and c.n_rows > 0
              and c.hour >= ceil(extract(epoch from v_balance_lookback) / 3600)::bigint
              and c.hour < ceil(extract(epoch from r.reset_at) / 3600)::bigint
          ) d
          where d.wet_so_far = 0
          order by d.hour
          limit 2000
        ) a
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
