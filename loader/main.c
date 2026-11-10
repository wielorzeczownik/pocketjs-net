#include "https.h"
#include "log.h"
#include "mailbox.h"
#include "wifi.h"

#include <pspkernel.h>
#include <stdio.h>
#include <string.h>

PSP_MODULE_INFO("pocketloader", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(2048);

// A PBP header ends with the offsets of its eight sections, DATA.PSAR being the last one.
#define PBP_HEADER_BYTES 40
#define PBP_RUNTIME_OFFSET_FIELD 36
#define SAVE_ROOT "ms0:/PSP/SAVEDATA/POCKETJS/"
#define MAX_PATH 256
#define BYTES_PER_KIB 1024
#define DEFAULT_FILE_MODE 0777
// Lower than the PocketJS threads, so a TLS handshake does not take time from frames.
#define NETWORK_PRIORITY 48

static void log_memory(const char *when) {
  log_line(
    "%s: free=%uKB largest=%uKB\n",
    when,
    (unsigned)sceKernelTotalFreeMemSize() / BYTES_PER_KIB,
    (unsigned)sceKernelMaxFreeMemSize() / BYTES_PER_KIB
  );
}

static int folder_of(const char *program_path, char *out, size_t size) {
  const char *last = strrchr(program_path, '/');
  if (!last || last == program_path) {
    return -1;
  }
  const char *start = last;
  while (start > program_path && start[-1] != '/') {
    start--;
  }
  size_t length = (size_t)(last - start);
  if (length == 0 || length >= size) {
    return -1;
  }
  memcpy(out, start, length);
  out[length] = 0;
  return 0;
}

static void create_data_directory(const char *data_directory) {
  char path[MAX_PATH];
  snprintf(path, sizeof path, "ms0:/PSP/SAVEDATA");
  sceIoMkdir(path, DEFAULT_FILE_MODE);
  snprintf(path, sizeof path, "ms0:/PSP/SAVEDATA/POCKETJS");
  sceIoMkdir(path, DEFAULT_FILE_MODE);
  snprintf(path, sizeof path, "%s", data_directory);
  size_t length = strlen(path);
  if (length && path[length - 1] == '/') {
    path[length - 1] = 0;
  }
  sceIoMkdir(path, DEFAULT_FILE_MODE);
}

// pocket pack rewrites only PARAM.SFO and ICON0, so the runtime survives in DATA.PSAR.
static SceUID load_embedded_runtime(const char *program_path) {
  unsigned char header[PBP_HEADER_BYTES];
  unsigned offset = 0;
  SceUID program = sceIoOpen(program_path, PSP_O_RDONLY, 0);
  if (program < 0) {
    return program;
  }
  SceUID module = -1;
  if (sceIoRead(program, header, sizeof header) == (int)sizeof header) {
    memcpy(&offset, header + PBP_RUNTIME_OFFSET_FIELD, sizeof offset);
    sceIoLseek32(program, (int)offset, PSP_SEEK_SET);
    module = sceKernelLoadModuleByID(program, 0, NULL);
  }
  sceIoClose(program);
  return module;
}

static int start_runtime(const char *program_path) {
  SceUID module = load_embedded_runtime(program_path);
  log_line("load embedded runtime rc=%x\n", module);
  if (module < 0) {
    return module;
  }
  int status = 0;
  int result =
    sceKernelStartModule(module, strlen(program_path) + 1, (void *)program_path, &status, NULL);
  log_line("start rc=%x status=%x\n", result, status);
  return result < 0 ? result : 0;
}

int main(int argument_count, char **arguments) {
  static char log_path[MAX_PATH];
  static char data_directory[128];
  char folder[64];
  if (argument_count < 1 || folder_of(arguments[0], folder, sizeof folder)) {
    sceKernelExitGame();
    return 0;
  }
  snprintf(data_directory, sizeof data_directory, SAVE_ROOT "%s/", folder);
  snprintf(log_path, sizeof log_path, "%snet.log", data_directory);
  create_data_directory(data_directory);
  log_set_path(log_path);
  log_reset();
  log_memory("start");

  // Before the runtime starts: PocketJS takes all free memory but 2 MB at its first allocation.
  int network_ok = wifi_init() == 0 && https_init() == 0;
  log_memory("network ready");

  mailbox_prepare(data_directory);
  if (start_runtime(arguments[0])) {
    log_line("runtime failed\n");
    sceKernelExitGame();
    return 0;
  }
  sceKernelChangeThreadPriority(0, NETWORK_PRIORITY);
  mailbox_run(network_ok);
  return 0;
}
