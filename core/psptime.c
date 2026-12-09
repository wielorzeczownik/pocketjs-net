#include <mbedtls/platform_time.h>
#include <pspkernel.h>
#include <psprtc.h>
#include <time.h>

#define MICROSECONDS_PER_SECOND 1000000ULL
#define MICROSECONDS_PER_MILLISECOND 1000
#define SECONDS_FROM_YEAR_1_TO_UNIX_EPOCH 62135596800ULL

// libcglue returns only the seconds since midnight, which breaks certificate date checks.
// NOLINTNEXTLINE(readability-inconsistent-declaration-parameter-name): libc names it _timer
time_t time(time_t *out) {
  u64 tick = 0;
  sceRtcGetCurrentTick(&tick);
  time_t now = (time_t)((tick / MICROSECONDS_PER_SECOND) - SECONDS_FROM_YEAR_1_TO_UNIX_EPOCH);
  if (out) {
    *out = now;
  }
  return now;
}

mbedtls_ms_time_t mbedtls_ms_time(void) {
  return (mbedtls_ms_time_t)(sceKernelGetSystemTimeWide() / MICROSECONDS_PER_MILLISECOND);
}
