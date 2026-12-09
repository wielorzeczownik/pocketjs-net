#include "device_info.h"

#include <stdio.h>

#define PRODUCT "PocketJS-net/2.0"
#define FIRMWARE_MAJOR_SHIFT 24U
#define FIRMWARE_MINOR_SHIFT 16U
#define FIRMWARE_REVISION_SHIFT 8U
#define FIRMWARE_FIELD_MASK 0xffU
#define FIRMWARE_TEXT_BYTES 16

static const char *const MODELS[] = {
  "PSP-1000",
  "PSP-2000",
  "PSP-3000",
  "PSP-3000",
  "PSP Go",
  0,
  "PSP-3000",
  0,
  "PSP-3000",
  0,
  "PSP-E1000",
};
static const char *const BOARDS[] = {
  "01g",
  "02g",
  "03g",
  "04g",
  "05g",
  0,
  "07g",
  0,
  "09g",
  0,
  "11g",
};
#define KNOWN (int)(sizeof MODELS / sizeof MODELS[0])

const char *device_model_name(int model) {
  return model >= 0 && model < KNOWN && MODELS[model] ? MODELS[model] : "PSP";
}

const char *device_board_name(int model) {
  return model >= 0 && model < KNOWN && BOARDS[model] ? BOARDS[model] : "";
}

char *device_firmware(unsigned version, char *out, size_t size) {
  snprintf(
    out,
    size,
    "%u.%u%u",
    (version >> FIRMWARE_MAJOR_SHIFT) & FIRMWARE_FIELD_MASK,
    (version >> FIRMWARE_MINOR_SHIFT) & FIRMWARE_FIELD_MASK,
    (version >> FIRMWARE_REVISION_SHIFT) & FIRMWARE_FIELD_MASK
  );
  return out;
}

char *device_user_agent(
  const char *product,
  int model,
  unsigned firmware,
  const char *tls_version,
  char *out,
  size_t size
) {
  char firmware_text[FIRMWARE_TEXT_BYTES];
  const char *board = device_board_name(model);
  snprintf(
    out,
    size,
    "%s (%s; %s%s%s) mbedTLS/%s",
    product ? product : PRODUCT,
    device_model_name(model),
    board,
    *board ? "; " : "",
    device_firmware(firmware, firmware_text, sizeof firmware_text),
    tls_version
  );
  return out;
}
