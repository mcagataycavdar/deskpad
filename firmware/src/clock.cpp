#include "clock.h"

namespace clock_ {

static bool haveTime = false;
static uint32_t unixAtBoot = 0;  // açılış anının unix zamanı
static int32_t offset = 0;

uint32_t uptimeSec() { return millis() / 1000; }

void set(uint32_t unixUtc, int32_t utcOffsetSec) {
  unixAtBoot = unixUtc - uptimeSec();
  offset = utcOffsetSec;
  haveTime = true;
}

bool known() { return haveTime; }

uint32_t now() { return haveTime ? unixAtBoot + uptimeSec() : 0; }

int localHour() {
  if (!haveTime) return -1;
  return (int)(((now() + offset) % 86400) / 3600);
}

}  // namespace clock_
