#include "device.h"

#include <kubridge.h>
#include <pspiofilemgr.h>
#include <systemctrl.h>

#define EMULATOR_DEVCTL_IS_EMULATOR 3

int device_is_emulator(void) {
  static int known;
  static int emulator;
  if (!known) {
    int answer = 0;
    emulator =
      sceIoDevctl("kemulator:", EMULATOR_DEVCTL_IS_EMULATOR, NULL, 0, &answer, sizeof answer) ==
        0 &&
      answer == 1;
    known = 1;
  }
  return emulator;
}

int device_model(void) {
  return device_is_emulator() ? -1 : kuKernelGetModel();
}
unsigned device_custom_firmware_version(void) {
  return device_is_emulator() ? 0 : (unsigned)sctrlHENGetVersion();
}
unsigned device_custom_firmware_minor(void) {
  return device_is_emulator() ? 0 : (unsigned)sctrlHENGetMinorVersion();
}
