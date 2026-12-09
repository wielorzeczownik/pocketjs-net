#include "log.h"

#include "files.h"

#include <pspkernel.h>
#include <stdarg.h>
#include <stdio.h>

#define LINE_BYTES 320

static const char *log_path = "ms0:/mbed.log";

void log_set_path(const char *path) {
  log_path = path;
}

void log_reset(void) {
  sceIoRemove(log_path);
}

void log_line(const char *format, ...) {
  char line[LINE_BYTES];
  va_list arguments;
  va_start(arguments, format);
  int length = vsnprintf(line, sizeof line, format, arguments);
  va_end(arguments);
  if (length < 0) {
    return;
  }
  if (length >= (int)sizeof line) {
    length = sizeof line - 1;
  }
  SceUID file = sceIoOpen(log_path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, DEFAULT_FILE_MODE);
  if (file >= 0) {
    sceIoWrite(file, line, (SceSize)length);
    sceIoClose(file);
  }
}
