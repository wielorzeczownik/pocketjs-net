#ifndef DEVICE_INFO_H
#define DEVICE_INFO_H
#include <stddef.h>

const char *device_model_name(int model);
const char *device_board_name(int model);

char *device_firmware(unsigned version, char *out, size_t size);

char *device_user_agent(
  const char *product,
  int model,
  unsigned firmware,
  const char *tls_version,
  char *out,
  size_t size
);

#endif
