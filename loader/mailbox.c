#include "mailbox.h"

#include "files.h"
#include "https.h"
#include "image.h"
#include "log.h"
#include "request.h"
#include "wifi.h"

#include <cjson/cJSON.h>
#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define FAST_POLL_MICROSECONDS 100000
#define MEDIUM_POLL_MICROSECONDS 1000000
#define SLOW_POLL_MICROSECONDS 3000000
#define FAST_FOR_MICROSECONDS 5000000ULL
#define MEDIUM_FOR_MICROSECONDS 60000000ULL
#define STATUS_EVERY_MICROSECONDS 5000000ULL
#define MAX_ID_DIGITS 9
#define REQUEST_SUFFIX ".req"
#define SUFFIX_LEN (sizeof REQUEST_SUFFIX - 1)
#define PROTOCOL_VERSION "1"
#define DIRECTORY_PATH_BYTES 160
#define WIFI_ERROR_BYTES 64
#define WIFI_STATUS_JSON_BYTES 2048
#define SLOT_OVERFLOW_GUARD 1000
#define FILE_MISSING (-1)
#define FILE_UNUSABLE (-2)
#define STATE_BYTES 16
#define SLOT_TEXT_BYTES 8
#define DECIMAL_BASE 10
#define MICROSECONDS_PER_MILLISECOND 1000

static char network_directory[DIRECTORY_PATH_BYTES];
static char mailbox_directory[DIRECTORY_PATH_BYTES];
static char request_data[REQUEST_MAX_FILE_BYTES];
static unsigned char request_body[REQUEST_MAX_BODY_BYTES + 1];
static char chosen_slot_path[MAX_PATH];
static int remembered_slot;
static char wifi_error[WIFI_ERROR_BYTES];
static char last_status_json[WIFI_STATUS_JSON_BYTES];
static wifi_saved saved[WIFI_MAX_SAVED];
static int saved_count;

static long request_id(const char *name) {
  size_t length = strlen(name);
  if (
    length <= SUFFIX_LEN || length > MAX_ID_DIGITS + SUFFIX_LEN ||
    strcasecmp(name + length - SUFFIX_LEN, REQUEST_SUFFIX) != 0
  ) {
    return -1;
  }
  long id = 0;
  for (size_t index = 0; index < length - SUFFIX_LEN; index++) {
    if (name[index] < '0' || name[index] > '9') {
      return -1;
    }
    id = (id * DECIMAL_BASE) + (name[index] - '0');
  }
  return id;
}

static int path_of(char *out, const char *name) {
  int count = snprintf(out, MAX_PATH, "%s%s", network_directory, name);
  return count < 0 || count >= MAX_PATH ? -1 : 0;
}

static void path_of_id(char *out, long id, const char *suffix) {
  snprintf(out, MAX_PATH, "%s%ld%s", network_directory, id, suffix);
}

static long scan_mailbox(int *connect_waiting) {
  *connect_waiting = 0;
  SceUID directory = sceIoDopen(mailbox_directory);
  if (directory < 0) {
    return -1;
  }
  long oldest = -1;
  SceIoDirent entry;
  memset(&entry, 0, sizeof entry);
  while (sceIoDread(directory, &entry) > 0) {
    // FAT short names can come back in upper case.
    if (strcasecmp(entry.d_name, "connect") == 0) {
      *connect_waiting = 1;
    }
    long id = request_id(entry.d_name);
    if (id >= 0 && (oldest < 0 || id < oldest)) {
      oldest = id;
    }
    memset(&entry, 0, sizeof entry);
  }
  sceIoDclose(directory);
  return oldest;
}

static void clear_directory(void) {
  SceUID directory = sceIoDopen(mailbox_directory);
  if (directory < 0) {
    return;
  }
  SceIoDirent entry;
  memset(&entry, 0, sizeof entry);
  while (sceIoDread(directory, &entry) > 0) {
    if (entry.d_name[0] != '.' || (entry.d_name[1] && strcmp(entry.d_name, "..") != 0)) {
      char path[MAX_PATH];
      if (path_of(path, entry.d_name) == 0) {
        sceIoRemove(path);
      }
    }
    memset(&entry, 0, sizeof entry);
  }
  sceIoDclose(directory);
}

static long take_file(const char *path, void *buffer, size_t size) {
  SceUID file = sceIoOpen(path, PSP_O_RDONLY, 0);
  if (file < 0) {
    return FILE_MISSING;
  }
  long total = 0;
  for (;;) {
    int count = sceIoRead(file, (char *)buffer + total, size - (size_t)total);
    if (count < 0) {
      total = FILE_UNUSABLE;
      break;
    }
    if (count == 0) {
      break;
    }
    total += count;
    if ((size_t)total == size) {
      total = FILE_UNUSABLE;
      break;
    }
  }
  sceIoClose(file);
  sceIoRemove(path);
  return total;
}

static void
publish(const char *final_path, const char *temporary, const char *data, size_t length) {
  SceUID file = sceIoOpen(temporary, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, DEFAULT_FILE_MODE);
  if (file < 0) {
    log_line("open %s rc=%x\n", temporary, file);
    return;
  }
  int written = sceIoWrite(file, data, length);
  sceIoClose(file);
  if (written != (int)length) {
    log_line("write %s rc=%x\n", temporary, written);
    sceIoRemove(temporary);
    return;
  }
  // sceIoRename does not replace a file, so the reader can briefly find nothing here.
  sceIoRemove(final_path);
  sceIoRename(temporary, final_path);
}

static void publish_json(const char *final_path, const char *temporary, cJSON *document) {
  char *text = document ? cJSON_PrintUnformatted(document) : NULL;
  if (text) {
    publish(final_path, temporary, text, strlen(text));
  }
  cJSON_free(text);
  cJSON_Delete(document);
}

static int write_body(void *context, const unsigned char *bytes, size_t length) {
  return sceIoWrite(*(SceUID *)context, bytes, length) == (int)length ? 0 : -1;
}

typedef struct {
  int is_requested;
  image_error error;
  image_size size;
} image_result;

static void add_image(cJSON *result, const image_result *image) {
  if (!image->is_requested || image->error != IMAGE_OK) {
    return;
  }
  cJSON *size = cJSON_AddObjectToObject(result, "image");
  if (size) {
    cJSON_AddNumberToObject(size, "width", image->size.width);
    cJSON_AddNumberToObject(size, "height", image->size.height);
    cJSON_AddNumberToObject(size, "textureWidth", image->size.texture_width);
    cJSON_AddNumberToObject(size, "textureHeight", image->size.texture_height);
  }
}

static void write_result(long id, const https_response *response, const image_result *image) {
  char temporary[MAX_PATH];
  char final_path[MAX_PATH];
  path_of_id(temporary, id, ".tmp");
  path_of_id(final_path, id, ".res");
  cJSON *result = cJSON_CreateObject();
  if (result) {
    const char *error = https_error_name(response->error);
    if (response->error == HTTPS_OK && image->is_requested && image->error != IMAGE_OK) {
      error = "image";
    }
    cJSON_AddStringToObject(result, "error", error);
    add_image(result, image);
    cJSON_AddNumberToObject(result, "status", response->status);
    cJSON_AddNumberToObject(result, "bodyBytes", response->body_bytes);
    char *head = cJSON_malloc(response->head_length + 1);
    if (head) {
      memcpy(head, response->head ? response->head : "", response->head_length);
      head[response->head_length] = 0;
      cJSON_AddStringToObject(result, "head", head);
    }
    cJSON_free(head);
  }
  publish_json(final_path, temporary, result);
}

static void publish_wifi_status(void) {
  static char last_state[STATE_BYTES];
  static int last_strength;
  wifi_status status;
  wifi_get_status(&status);
  // Signal strength is written only with a state change, to keep card writes rare.
  if (strcmp(last_state, status.state) != 0) {
    snprintf(last_state, sizeof last_state, "%s", status.state);
    last_strength = status.strength;
  }
  cJSON *document = cJSON_CreateObject();
  cJSON *list = document ? cJSON_AddArrayToObject(document, "saved") : NULL;
  if (!list) {
    cJSON_Delete(document);
    return;
  }
  cJSON_AddStringToObject(document, "state", status.state);
  cJSON_AddNumberToObject(document, "slot", status.slot);
  cJSON_AddStringToObject(document, "ssid", status.ssid);
  cJSON_AddNumberToObject(document, "strength", last_strength);
  cJSON_AddStringToObject(document, "address", status.address);
  cJSON_AddStringToObject(document, "error", wifi_error);
  for (int index = 0; index < saved_count; index++) {
    cJSON *network = cJSON_CreateObject();
    if (!network || !cJSON_AddItemToArray(list, network)) {
      cJSON_Delete(network);
      break;
    }
    cJSON_AddNumberToObject(network, "slot", saved[index].slot);
    cJSON_AddStringToObject(network, "ssid", saved[index].ssid);
    cJSON_AddStringToObject(network, "name", saved[index].name);
  }
  char *text = cJSON_PrintUnformatted(document);
  cJSON_Delete(document);
  if (!text) {
    return;
  }
  // A status longer than the copy never matches it, so it is still written, only every time.
  if (strcmp(text, last_status_json) != 0) {
    snprintf(last_status_json, sizeof last_status_json, "%s", text);
    char temporary[MAX_PATH];
    char final_path[MAX_PATH];
    path_of(temporary, "wifi.tmp");
    path_of(final_path, "wifi");
    publish(final_path, temporary, text, strlen(text));
  }
  cJSON_free(text);
}

static int read_slot(const char *path) {
  char text[SLOT_TEXT_BYTES];
  SceUID file = sceIoOpen(path, PSP_O_RDONLY, 0);
  if (file < 0) {
    return -1;
  }
  int count = sceIoRead(file, text, sizeof text - 1);
  sceIoClose(file);
  if (count <= 0) {
    return 0;
  }
  text[count] = 0;
  int slot = 0;
  for (char *cursor = text; *cursor; cursor++) {
    if (*cursor < '0' || *cursor > '9' || slot > SLOT_OVERFLOW_GUARD) {
      return 0;
    }
    slot = (slot * DECIMAL_BASE) + (*cursor - '0');
  }
  return slot;
}

static void remember_slot(int slot) {
  if (slot <= 0 || slot == remembered_slot) {
    return;
  }
  SceUID file =
    sceIoOpen(chosen_slot_path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, DEFAULT_FILE_MODE);
  if (file < 0) {
    return;
  }
  char text[SLOT_TEXT_BYTES];
  int length = snprintf(text, sizeof text, "%d", slot);
  sceIoWrite(file, text, (SceSize)length);
  sceIoClose(file);
  remembered_slot = slot;
}

static int join_network(void) {
  publish_wifi_status();
  u64 started = (u64)sceKernelGetSystemTimeWide();
  int result = wifi_ensure();
  log_line(
    "join: %s in %ums\n",
    result ? "failed" : "ok",
    (unsigned)(((u64)sceKernelGetSystemTimeWide() - started) / MICROSECONDS_PER_MILLISECOND)
  );
  snprintf(wifi_error, sizeof wifi_error, "%s", result ? "connection failed" : "");
  if (!result) {
    wifi_status status;
    wifi_get_status(&status);
    remember_slot(status.slot);
  }
  publish_wifi_status();
  return result;
}

static void apply_connect_request(int network_ok) {
  char path[MAX_PATH];
  path_of(path, "connect");
  int slot = read_slot(path);
  if (slot < 0) {
    return;
  }
  sceIoRemove(path);
  if (!network_ok) {
    snprintf(wifi_error, sizeof wifi_error, "%s", "network unavailable");
  } else if (wifi_select(slot)) {
    snprintf(wifi_error, sizeof wifi_error, "%s", "no saved network in this slot");
    log_line("connect: slot %d is empty\n", slot);
  } else {
    remember_slot(slot);
    join_network();
    return;
  }
  publish_wifi_status();
}

static int is_success(int status) {
  return status >= HTTP_FIRST_SUCCESS_STATUS && status < HTTP_FIRST_REDIRECT_STATUS;
}

static void convert_image(long id, const parsed_request *parsed, image_result *image) {
  char body_path[MAX_PATH];
  char image_path[MAX_PATH];
  path_of_id(body_path, id, ".body");
  path_of_id(image_path, id, ".img");
  image_options options = {
    .max_side = parsed->image_max_side,
    .pixels = parsed->image_pixels,
  };
  u64 started = (u64)sceKernelGetSystemTimeWide();
  image->error = image_convert(body_path, image_path, &options, &image->size);
  sceIoRemove(body_path);
  log_line(
    "%ld image: %s %ux%u in %ux%u, %ums\n",
    id,
    image_error_name(image->error),
    image->size.width,
    image->size.height,
    image->size.texture_width,
    image->size.texture_height,
    (unsigned)(((u64)sceKernelGetSystemTimeWide() - started) / MICROSECONDS_PER_MILLISECOND)
  );
}

static void serve(long id, int network_ok) {
  https_response response;
  memset(&response, 0, sizeof response);
  image_result image = {.is_requested = 0};
  char path[MAX_PATH];
  path_of_id(path, id, REQUEST_SUFFIX);
  long size = take_file(path, request_data, sizeof request_data);
  path_of_id(path, id, ".in");
  long body_length = take_file(path, request_body, sizeof request_body);
  parsed_request parsed = {.json = NULL};
  int malformed =
    size < 0 || body_length == FILE_UNUSABLE || request_parse(request_data, (size_t)size, &parsed);
  if (malformed) {
    response.error = HTTPS_ERROR_INVALID_REQUEST;
  } else if (!network_ok || join_network()) {
    response.error = HTTPS_ERROR_UNAVAILABLE;
  } else {
    path_of_id(path, id, ".body");
    SceUID file = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, DEFAULT_FILE_MODE);
    if (file < 0) {
      response.error = HTTPS_ERROR_OTHER;
    } else {
      https_request request = {
        .method = parsed.method,
        .url = parsed.url,
        .headers = parsed.headers,
        .body = request_body,
        .body_length = body_length > 0 ? (size_t)body_length : 0,
        .max_body_bytes = parsed.max_body_bytes,
        .timeout_milliseconds = parsed.timeout_milliseconds,
        .product = parsed.product,
        .on_body = write_body,
        .context = &file,
      };
      https_fetch(&request, &response);
      sceIoClose(file);
      int host_length = 0;
      const char *host = request_host(parsed.url, &host_length);
      log_line(
        "%ld %s %.*s: %s status=%d %s handshake=%ums total=%ums body=%u\n",
        id,
        parsed.method,
        host_length,
        host,
        https_error_name(response.error),
        response.status,
        response.tls_version ? response.tls_version : "-",
        response.handshake_milliseconds,
        response.total_milliseconds,
        response.body_bytes
      );
      image.is_requested = parsed.is_image && response.error == HTTPS_OK;
      if (image.is_requested && is_success(response.status)) {
        convert_image(id, &parsed, &image);
      }
    }
  }
  request_free(&parsed);
  write_result(id, &response, &image);
}

// Every scan reads the card and lights its LED, so poll less often when idle.
static unsigned idle_poll_interval(u64 idle) {
  if (idle < FAST_FOR_MICROSECONDS) {
    return FAST_POLL_MICROSECONDS;
  }
  return idle < MEDIUM_FOR_MICROSECONDS ? MEDIUM_POLL_MICROSECONDS : SLOW_POLL_MICROSECONDS;
}

void mailbox_prepare(const char *data_directory) {
  snprintf(network_directory, sizeof network_directory, "%snet/", data_directory);
  snprintf(mailbox_directory, sizeof mailbox_directory, "%snet", data_directory);
  sceIoMkdir(mailbox_directory, DEFAULT_FILE_MODE);
  clear_directory();
  snprintf(chosen_slot_path, sizeof chosen_slot_path, "%swifi.slot", data_directory);

  char ready[MAX_PATH];
  path_of(ready, "ready");
  SceUID file = sceIoOpen(ready, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, DEFAULT_FILE_MODE);
  if (file >= 0) {
    sceIoWrite(file, PROTOCOL_VERSION, sizeof PROTOCOL_VERSION - 1);
    sceIoClose(file);
  }
}

void mailbox_run(int network_ok) {
  remembered_slot = read_slot(chosen_slot_path);
  if (network_ok) {
    saved_count = wifi_list_saved(saved, WIFI_MAX_SAVED);
    wifi_prefer(remembered_slot);
  }
  publish_wifi_status();
  // Joining takes seconds, so it starts while the app boots instead of holding up its first
  // request.
  if (network_ok && saved_count > 0) {
    join_network();
  }
  u64 last_activity = (u64)sceKernelGetSystemTimeWide();
  u64 last_status = last_activity;
  for (;;) {
    int connect_waiting;
    long id = scan_mailbox(&connect_waiting);
    u64 now = (u64)sceKernelGetSystemTimeWide();
    if (connect_waiting) {
      apply_connect_request(network_ok);
    }
    if (id >= 0) {
      serve(id, network_ok);
    }
    if (connect_waiting || id >= 0) {
      last_activity = (u64)sceKernelGetSystemTimeWide();
    }
    if (now - last_status >= STATUS_EVERY_MICROSECONDS) {
      publish_wifi_status();
      last_status = now;
    }
    if (id < 0) {
      u64 idle = now - last_activity;
      sceKernelDelayThread(idle_poll_interval(idle));
    }
  }
}
