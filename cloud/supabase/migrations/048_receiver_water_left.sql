-- Local MSV4 firmware sends its own decision with the snapshot. Only
-- legacy sensors still need the 60-day region calculation. Keep 047
-- available for older receivers and explicit History requests.
create or replace function public.msv2_read_receiver_calibration(p_receiver_id text)
returns jsonb language plpgsql security definer set search_path = public as $$
declare
  cutoff timestamptz := now() - interval '60 days';
  last_hour bigint;
  latest jsonb;
begin
  select coalesce(jsonb_agg(jsonb_build_object('id', i.sensor_id, 'scale', l.moisture_scale)), '[]'::jsonb)
    into latest
    from generate_series(1,32) as i(sensor_id)
    cross join lateral (
      select h.moisture_scale from public.msv2_sensor_history h
      where h.receiver_id = p_receiver_id and h.sensor_id = i.sensor_id and h.received_at >= cutoff
      order by h.received_at desc limit 1
    ) l;

  if exists (select 1 from jsonb_to_recordset(latest) s(id int, scale int) where s.scale is distinct from 4) then
    select max(c.hour) into last_hour from public.msv2_sensor_hourly_moisture c
      where c.receiver_id = p_receiver_id and c.moisture_scale is distinct from 4;
    perform public.msv2_refresh_sensor_hourly_moisture(p_receiver_id,
      greatest(cutoff, least(now() - interval '48 hours', coalesce(to_timestamp(last_hour * 3600.0), cutoff))));
  end if;

  return (select coalesce(jsonb_agg(
    case when s.scale = 4 then jsonb_build_object(
      'sensorId', s.id, 'scale', 4, 'airCdPf', a.cd_air_pf,
      'resetAt', floor(extract(epoch from r.reset_at)))
    else jsonb_build_object(
      'sensorId', s.id, 'scale', s.scale, 'regionDrop', r.region_drop, 'regionMode', r.region_mode,
      'regionBase', r.region_base, 'regionTop', r.region_top, 'regionBottom', r.region_bottom,
      'regionFull', r.region_full, 'regionLineHour', r.region_line_hour,
      'hours', coalesce((
        select jsonb_agg(jsonb_build_array(c.hour, round(c.moisture)) order by c.hour)
        from public.msv2_sensor_hourly_moisture c
        where c.receiver_id = p_receiver_id and c.sensor_id = s.id and c.moisture_scale = s.scale
          and c.hour >= ceil(extract(epoch from greatest(cutoff, r.reset_at)) / 3600)::bigint
      ), '[]'::jsonb))
    end order by s.id), '[]'::jsonb)
    from jsonb_to_recordset(latest) s(id int, scale int)
    left join public.msv2_sensor_calibration_reset r on r.receiver_id = p_receiver_id and r.sensor_id = s.id
    left join public.msv4_sensor_air_reference a on a.receiver_id = p_receiver_id and a.sensor_id = s.id);
end;
$$;
revoke execute on function public.msv2_read_receiver_calibration(text) from public, anon, authenticated;
grant execute on function public.msv2_read_receiver_calibration(text) to service_role;
