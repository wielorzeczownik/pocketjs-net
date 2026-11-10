#include "hardware_random.h"

#include <string.h>

#ifdef EMULATOR_WEAK_RANDOM
#include <unistd.h>
const char hardware_random_source[] = "EMULATOR-ONLY libc getentropy, NOT SECURE";
int hardware_random_read(void *context, unsigned char *out, size_t length) {
  (void)context;
  return getentropy(out, length);
}
#else
#include <kubridge.h>
#include <pspcrypt.h>
#include <pspkernel.h>
#include <systemctrl.h>

#define NID_BUFFER_COPY_WITH_RANGE 0x4C537C72
#define KIRK_PRNG_BYTES 20

const char hardware_random_source[] = "KIRK PRNG";

int hardware_random_read(void *context, unsigned char *out, size_t length) {
  (void)context;
  // A whole cache line, so invalidating it cannot destroy neighbouring data.
  static unsigned char block[64] __attribute__((aligned(64)));
  static unsigned char previous[KIRK_PRNG_BYTES];
  static u32 kirk;

  if (!kirk) {
    kirk = sctrlHENFindFunction("sceMemlmd", "semaphore", NID_BUFFER_COPY_WITH_RANGE);
  }
  if (!kirk) {
    return -1;
  }

  while (length) {
    struct KernelCallArg arguments = {
      // The SDK header names these buffers the wrong way round: the output comes first.
      .arg1 = (u32)block,
      .arg2 = KIRK_PRNG_BYTES,
      .arg3 = 0,
      .arg4 = 0,
      .arg5 = KIRK_CMD_PRNG,
    };
    memset(block, 0, sizeof block);
    sceKernelDcacheWritebackInvalidateRange(block, sizeof block);
    // NOLINTNEXTLINE(performance-no-int-to-ptr): the firmware returns an address as u32
    int result = kuKernelCall((void *)kirk, &arguments);
    sceKernelDcacheInvalidateRange(block, sizeof block);
    if (result < 0 || arguments.ret1 != 0) {
      return -2;
    }
    // A repeated block, leading zeros included, means the generator has failed.
    if (memcmp(block, previous, KIRK_PRNG_BYTES) == 0) {
      return -3;
    }
    memcpy(previous, block, KIRK_PRNG_BYTES);

    size_t chunk_length = length < KIRK_PRNG_BYTES ? length : KIRK_PRNG_BYTES;
    memcpy(out, block, chunk_length);
    out += chunk_length;
    length -= chunk_length;
  }
  return 0;
}
#endif

int mbedtls_hardware_poll(void *data, unsigned char *output, size_t length, size_t *olen) {
  (void)data;
  if (hardware_random_read(NULL, output, length)) {
    return -1;
  }
  *olen = length;
  return 0;
}
