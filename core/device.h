#ifndef DEVICE_H
#define DEVICE_H

int device_is_emulator(void);
int device_model(void);

unsigned device_custom_firmware_version(void);
unsigned device_custom_firmware_minor(void);

#endif
