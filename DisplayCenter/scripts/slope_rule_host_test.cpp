// Host driver for verify_slope_rule_cpp.mjs: reads cases on stdin, answers with SlopeRule.h.
//   CASE <name> <storedCdAir|NA> <nrows>   then nrows lines: hour n open y cd cm rsoil tip csGiven cs
//   HOURLY                                 -> "H <i> <state> <percent> <ratio>" per hour of the record
//   STATUS <cut> <nowHour> <reading>       -> status of the first <cut> rows and its display bounds
//   TIMER <cut> <nowHour> <reading> <days> -> the same through applyWaterDays (watering timer, 2026-12-17)
//   END
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "../arduino/Treebeard_ESP32_Display_Runtime/SlopeRule.h"

using namespace slope_rule;

static double num(const char* t) { return strcmp(t, "NA") == 0 ? NA : strtod(t, nullptr); }
static void put(double x) { if (has(x)) printf(" %.17g", x); else printf(" NA"); }

int main()
{
  char tok[11][256];
  std::vector<Row> rows;
  double stored = NA;
  std::string caseName;
  while (scanf("%255s", tok[0]) == 1)
  {
    if (strcmp(tok[0], "CASE") == 0)
    {
      int count = 0;
      scanf("%255s %255s %d", tok[1], tok[2], &count);
      stored = num(tok[2]);
      const std::string name = tok[1];
      rows.assign(count, Row());
      for (int r = 0; r < count; r++)
      {
        for (int f = 0; f < 10; f++) scanf("%255s", tok[f]);
        Row& row = rows[r];
        row.hour = (int32_t)strtol(tok[0], nullptr, 10);
        row.n = atoi(tok[1]);
        row.open = num(tok[2]);
        row.y = num(tok[3]);
        row.cd = num(tok[4]);
        row.cm = num(tok[5]);
        row.rsoil = num(tok[6]);
        row.tip = num(tok[7]);
        row.csGiven = atoi(tok[8]) != 0;
        row.cs = num(tok[9]);
      }
      printf("C %s\n", name.c_str());
    }
    else if (strcmp(tok[0], "HOURLY") == 0)
    {
      const double autoCd = autoAirCd(rows);
      const double cdAir = has(stored) ? stored : has(autoCd) ? autoCd : DEFAULT_AIR_CD_PF;
      const Run run = runBalance(rows, cdAir);
      const Hourly sl = slopeHourly(run);
      for (size_t i = 0; i < sl.state.size(); i++)
      {
        printf("H %zu %s", i, stateText(sl.state[i]));
        put(sl.percent[i]);
        put(sl.ratio[i]);
        put(sl.left[i]);
        printf("\n");
      }
    }
    else if (strcmp(tok[0], "LINE") == 0)
    {
      // the rule with a card's water-now line (percent), as SlopeLocal.h runs it
      scanf("%255s", tok[1]);
      const double autoCd = autoAirCd(rows);
      const double cdAir = has(stored) ? stored : has(autoCd) ? autoCd : DEFAULT_AIR_CD_PF;
      const Run run = runBalance(rows, cdAir);
      SlopeParams P;
      P.level = levelOf(num(tok[1]));
      const Hourly sl = slopeHourly(run, P);
      for (size_t i = 0; i < sl.state.size(); i++)
      {
        printf("L %zu %s", i, stateText(sl.state[i]));
        put(sl.percent[i]);
        printf("\n");
      }
    }
    else if (strcmp(tok[0], "STATUS") == 0 || strcmp(tok[0], "TIMER") == 0)
    {
      const bool timer = strcmp(tok[0], "TIMER") == 0;
      int cut = 0;
      int days = 0;
      scanf("%d %255s %255s", &cut, tok[1], tok[2]);
      if (timer) scanf("%d", &days);
      // the same cut and hour asked again (another reading): reuse its status
      static int lastCut = -1;
      static std::string lastNow, lastCase;
      static Status st;
      if (cut != lastCut || lastNow != tok[1] || lastCase != caseName)
      {
        const std::vector<Row> part(rows.begin(), rows.begin() + cut);
        st = slopeStatus(part, stored, num(tok[1]));
        lastCut = cut;
        lastNow = tok[1];
        lastCase = caseName;
      }
      const Status shown = timer ? applyWaterDays(st, days, num(tok[1])) : st;
      printf("S %d %d %s %d %d %d %s", cut, shown.ready ? 1 : 0, reasonText(shown.reason), shown.learning ? 1 : 0,
             shown.uncertain ? 1 : 0, shown.outOfSoil ? 1 : 0, shown.ready ? stateText(shown.verdict) : "NA");
      put(shown.percent);
      put(shown.ratio);
      put(shown.lastWateredHour);
      put(shown.hoursSinceWatering);
      put(shown.cdAir);
      put(shown.waterLeft);
      int32_t dry = 0, wet = 0;
      if (slopeBounds(shown, num(tok[2]), dry, wet)) printf(" %d %d\n", (int)dry, (int)wet);
      else printf(" NA NA\n");
    }
  }
  return 0;
}
