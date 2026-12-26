// Read completed hourly aggregates from replay_water_left.py and run the
// actual receiver update. Missing observations remain absent.
// With --hours (verify_water_left.mjs): every hour's start, last watering, 100 % level and water left instead of alerts.
#include "slope_local_host_stubs.h"
#include "../arduino/Treebeard_ESP32_Display_Runtime/src/watering/SlopeLocal.h"
#include <iostream>

int main(int argc, char** argv)
{
  const bool each = argc > 1 && std::string(argv[1]) == "--hours";
  std::cout.precision(10);
  using namespace msv4_soil;
  std::string name;
  int count, line;
  double air;
  while (std::cin >> name >> count >> air >> line)
  {
    SlopeSlot slot{};
    std::vector<SlopeHourRec> buffer(SLOPE_LOCAL_WINDOW_H);
    slot.rows = buffer.data();
    slot.water.air = air;
    std::cout << name << " " << line;
    for (int i = 0; i < count; ++i)
    {
      Row r;
      if (!(std::cin >> r.hour >> r.n >> r.open >> r.y >> r.cd >> r.cm >> r.rsoil >> r.tip)) return 1;
      for (double* p : {&r.open, &r.y, &r.cd, &r.cm, &r.rsoil, &r.tip})
        if (*p == -100000) *p = NA;
      auto& m = slot.water;
      const int lastAlert = m.alert;
      waterAdvance(m, slot, r, line);
      if (each) std::cout << "\n" << r.hour << " " << m.start << " " << m.wet << " " << m.floor << " " << m.left;
      else if (m.alert >= 0 && m.alert != lastAlert)
        std::cout << " " << m.alert << "/" << (m.alert - (m.wet >= 0 ? m.wet : m.start));

      // Only the preceding six hours enter the air check. Keep the same
      // doubled integer medians as the receiver for those observations.
      SlopeHourRec rec{};
      rec.n = std::min(255, r.n);
      rec.nOpen = std::lround(rec.n * r.open);
      if (has(r.y)) rec.flags |= SLOPE_HAS_Y;
      if (has(r.cd)) { rec.flags |= SLOPE_HAS_CD; rec.cd2lo = std::lround(r.cd*200); }
      if (has(r.cm)) { rec.flags |= SLOPE_HAS_CM; rec.cm2lo = std::lround(r.cm*20); }
      if (has(r.rsoil)) { rec.flags |= SLOPE_HAS_RSOIL; rec.rsoil2 = std::lround(r.rsoil*20); }
      slopeAppendHour(slot, r.hour, rec);
    }
    std::cout << "\n";
  }
  return std::cin.eof() ? 0 : 1;
}
