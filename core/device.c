#include "device.h"

#include <kubridge.h>
#include <systemctrl.h>

#ifdef EMULATOR_WEAK_RANDOM
int device_model(void) {
  return -1;
}
unsigned device_custom_firmware_version(void) {
  return 0;
}
unsigned device_custom_firmware_minor(void) {
  return 0;
}
#else
int device_model(void) {
  return kuKernelGetModel();
}
unsigned device_custom_firmware_version(void) {
  return (unsigned)sctrlHENGetVersion();
}
unsigned device_custom_firmware_minor(void) {
  return (unsigned)sctrlHENGetMinorVersion();
}
#endif
