// Prints localMinuteOfDay, soundMuted and ledDark for each UTC millisecond on stdin.
// Run by verify_quiet_hours.mjs.
#include "../arduino/Treebeard_ESP32_Display_Runtime/src/QuietHours.h"
#include <cstdio>
int main()
{
  unsigned long long ms;
  while (scanf("%llu", &ms) == 1)
    printf("%d %d %d\n", quiet_hours::localMinuteOfDay(ms), quiet_hours::soundMuted(ms), quiet_hours::ledDark(ms));
  return 0;
}
