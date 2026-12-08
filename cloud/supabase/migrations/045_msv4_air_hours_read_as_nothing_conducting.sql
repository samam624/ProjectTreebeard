-- MSV4 in air at R15 = 5.6 kohm reads as "nothing conducting" in the hourly series (2026-12-07).
--
-- region.ts tells an insertion from a watering by the hours before it: a probe coming out of
-- "nothing conducting" (an hourly median of 0) went into soil, and the next day is quiet; any
-- other rise of a step is a watering. At R15 = 1 kohm an MSV4 blade in air read open (Rsoil at
-- the 400 kohm wire limit) and stored moisture 0, so that worked. Every board has had R15 =
-- 5.6 kohm since 2026-11-21, and in air the fit now returns Rsoil 120-137 kohm with a valid
-- stored number (~5,100). Board 5 (sensor 14) sat on the desk until it went into its pot between
-- 21:56 and 22:06 PST on 2026-12-04; the snapshot booked that hour as its first watering and
-- served a dry bound of 5,769 taken from a pre-insertion air reading of 5,102.
--
-- The threshold: every MSV4 reading at or above 60 kohm on record is from a known in-air
-- stretch (sensor 11 on the desk 2026-10-14/15 and at the 11-20 pull, sensor 14 on 12-04); no
-- soil reading of any board has reached 40 kohm (the Alocasia and Begonia dry ends are
-- 15-20 kohm, the pothos 20 kohm). MSV4/scripts/msv4_watering_model.py's hours_to_buckets()
-- applies the same rule to its offline replay.
--
-- Only moisture_scale 4 rows are touched; raw_fdc_counts is MSV4's Rsoil in 0.1 ohm.

create or replace function public.msv2_refresh_sensor_hourly_moisture(
  p_receiver_id text,
  p_since timestamptz
)
returns void
language sql
security definer
set search_path = public
as $$
  insert into public.msv2_sensor_hourly_moisture (receiver_id, sensor_id, moisture_scale, hour, moisture, sample_count)
  select p_receiver_id, i.sensor_id, x.moisture_scale, x.hour, x.moisture, x.sample_count
  from generate_series(1, 32) as i(sensor_id)
  cross join lateral (
    select
      h.moisture_scale,
      floor(extract(epoch from h.received_at) / 3600)::bigint as hour,
      percentile_cont(0.50) within group (order by (
        case when h.moisture_scale = 4 and h.raw_fdc_counts >= 600000 then 0 else h.moisture end
      )::numeric) as moisture,
      count(*)::integer as sample_count
    from public.msv2_sensor_history h
    where h.receiver_id = p_receiver_id
      and h.sensor_id = i.sensor_id
      and h.received_at >= date_trunc('hour', p_since)
      and h.moisture is not null
    group by h.moisture_scale, floor(extract(epoch from h.received_at) / 3600)::bigint
  ) x
  on conflict (receiver_id, sensor_id, moisture_scale, hour) do update
    set moisture = excluded.moisture,
        sample_count = excluded.sample_count;
$$;

revoke execute on function public.msv2_refresh_sensor_hourly_moisture(text, timestamptz) from public, anon, authenticated;
grant execute on function public.msv2_refresh_sensor_hourly_moisture(text, timestamptz) to service_role;

-- The cached hours are only refreshed 48 h back on each read, so recompute every receiver that
-- has MSV4 hours over the region's 60-day lookback once, now.
do $$
declare
  r record;
begin
  for r in select distinct receiver_id from public.msv2_sensor_hourly_moisture where moisture_scale = 4 loop
    perform public.msv2_refresh_sensor_hourly_moisture(r.receiver_id, now() - interval '60 days');
  end loop;
end $$;
