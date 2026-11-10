#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <unity.h>

#define PSP_O_RDONLY 1
#define PSP_O_WRONLY 2
#define PSP_O_CREAT 4
#define PSP_O_TRUNC 8
#define MAX_FILES 8
#define MAX_FILE_BYTES (70 * 1024)
#define MAX_PATH_BYTES 256
#define DATA_DIRECTORY "ms0:/data/"
#define REQUEST_PATH DATA_DIRECTORY "net/1.req"
#define BODY_PATH DATA_DIRECTORY "net/1.in"
#define RESULT_PATH DATA_DIRECTORY "net/1.res"
#define TEMPORARY_PATH DATA_DIRECTORY "net/1.tmp"
#define IMAGE_REQUEST                                                                              \
  "{\"method\":\"GET\",\"url\":\"https://a.pl/a.png\",\"image\":{\"maxSide\":64}}"
#define POST_REQUEST "{\"method\":\"POST\",\"url\":\"https://a.pl/\"}"
#define SECRET_REQUEST                                                                             \
  "{\"method\":\"GET\",\"url\":\"https://login:hidden@a.pl/path-token?key=query-token\"}"

typedef int SceUID;
typedef size_t SceSize;
typedef unsigned long long u64;

typedef struct {
  char d_name[MAX_PATH_BYTES];
} SceIoDirent;

typedef struct {
  char path[MAX_PATH_BYTES];
  unsigned char bytes[MAX_FILE_BYTES];
  size_t length;
  size_t position;
  int is_used;
} fake_file;

static fake_file files[MAX_FILES];
static size_t writable_bytes;

static int find_file(const char *path) {
  for (int index = 0; index < MAX_FILES; index++) {
    if (files[index].is_used && strcmp(files[index].path, path) == 0) {
      return index;
    }
  }
  return -1;
}

static fake_file *create_file(const char *path) {
  int index = find_file(path);
  for (int candidate = 0; index < 0 && candidate < MAX_FILES; candidate++) {
    if (!files[candidate].is_used) {
      index = candidate;
    }
  }
  TEST_ASSERT_GREATER_OR_EQUAL_INT(0, index);
  fake_file *created = &files[index];
  snprintf(created->path, sizeof created->path, "%s", path);
  created->is_used = 1;
  created->length = 0;
  created->position = 0;
  return created;
}

static void put_text(const char *path, const char *text) {
  fake_file *created = create_file(path);
  created->length = strlen(text);
  memcpy(created->bytes, text, created->length);
}

static void put_filled(const char *path, size_t length) {
  fake_file *created = create_file(path);
  created->length = length;
  memset(created->bytes, 'x', length);
}

SceUID sceIoOpen(const char *path, int flags, int mode) {
  (void)mode;
  if (flags != PSP_O_RDONLY) {
    return (SceUID)(create_file(path) - files);
  }
  return find_file(path);
}

int sceIoRead(SceUID file, void *buffer, size_t size) {
  fake_file *source = &files[file];
  size_t remaining = source->length - source->position;
  size_t count = size < remaining ? size : remaining;
  memcpy(buffer, source->bytes + source->position, count);
  source->position += count;
  return (int)count;
}

int sceIoWrite(SceUID file, const void *data, size_t size) {
  fake_file *target = &files[file];
  size_t count = size < writable_bytes ? size : writable_bytes;
  memcpy(target->bytes + target->length, data, count);
  target->length += count;
  writable_bytes -= count;
  return (int)count;
}

int sceIoClose(SceUID file) {
  (void)file;
  return 0;
}

int sceIoRemove(const char *path) {
  int index = find_file(path);
  if (index >= 0) {
    memset(&files[index], 0, sizeof files[index]);
  }
  return index >= 0 ? 0 : -1;
}

int sceIoRename(const char *from, const char *target) {
  int index = find_file(from);
  if (index < 0 || find_file(target) >= 0) {
    return -1;
  }
  snprintf(files[index].path, sizeof files[index].path, "%s", target);
  return 0;
}

int sceIoMkdir(const char *path, int mode) {
  (void)path;
  (void)mode;
  return 0;
}

SceUID sceIoDopen(const char *path) {
  (void)path;
  return -1;
}

int sceIoDread(SceUID directory, SceIoDirent *entry) {
  (void)directory;
  (void)entry;
  return 0;
}

int sceIoDclose(SceUID directory) {
  (void)directory;
  return 0;
}

long long sceKernelGetSystemTimeWide(void) {
  return 0;
}

int sceKernelDelayThread(unsigned microseconds) {
  (void)microseconds;
  return 0;
}

// NOLINTNEXTLINE(bugprone-suspicious-include): tests reach the module's statics
#include "mailbox.c"

static int fetch_count;
static int fetched_status;
static int convert_count;
static image_error convert_result;
static unsigned converted_max_side;
static size_t fetched_body_length;
static char log_text[2048];

void log_line(const char *format, ...) {
  va_list arguments;
  size_t used = strlen(log_text);
  va_start(arguments, format);
  vsnprintf(log_text + used, sizeof log_text - used, format, arguments);
  va_end(arguments);
}

https_error https_fetch(const https_request *request, https_response *response) {
  fetch_count++;
  fetched_body_length = request->body_length;
  memset(response, 0, sizeof *response);
  response->status = fetched_status;
  return HTTPS_OK;
}

image_error image_convert(
  const char *source_path,
  const char *target_path,
  const image_options *options,
  image_size *size
) {
  (void)source_path;
  (void)target_path;
  convert_count++;
  converted_max_side = options->max_side;
  image_size converted = {.width = 50, .height = 30, .texture_width = 64, .texture_height = 32};
  *size = convert_result == IMAGE_OK ? converted : (image_size){0};
  return convert_result;
}

const char *image_error_name(image_error error) {
  return error == IMAGE_OK ? "ok" : "invalid";
}

const char *https_error_name(https_error error) {
  return error == HTTPS_OK ? "ok" : "invalid_request";
}

int wifi_ensure(void) {
  return 0;
}

int wifi_list_saved(wifi_saved *out, int max) {
  (void)out;
  (void)max;
  return 0;
}

int wifi_select(int slot) {
  (void)slot;
  return 0;
}

void wifi_prefer(int slot) {
  (void)slot;
}

void wifi_get_status(wifi_status *out) {
  memset(out, 0, sizeof *out);
  out->state = "connected";
}

void setUp(void) {
  memset(files, 0, sizeof files);
  writable_bytes = (size_t)MAX_FILE_BYTES;
  fetch_count = 0;
  fetched_status = 200;
  convert_count = 0;
  convert_result = IMAGE_OK;
  converted_max_side = 0;
  fetched_body_length = 0;
  log_text[0] = 0;
  mailbox_prepare(DATA_DIRECTORY);
}

void tearDown(void) {
}

static void assert_result_contains(const char *expected) {
  int index = find_file(RESULT_PATH);
  TEST_ASSERT_GREATER_OR_EQUAL_INT(0, index);
  TEST_ASSERT_NOT_NULL(strstr((const char *)files[index].bytes, expected));
}

static void test_request_without_body_is_sent(void) {
  put_text(REQUEST_PATH, POST_REQUEST);
  serve(1, 1);
  TEST_ASSERT_EQUAL_INT(1, fetch_count);
  TEST_ASSERT_EQUAL_size_t(0, fetched_body_length);
  assert_result_contains("\"error\":\"ok\"");
}

static void test_body_of_maximum_size_is_sent_whole(void) {
  put_text(REQUEST_PATH, POST_REQUEST);
  put_filled(BODY_PATH, (size_t)REQUEST_MAX_BODY_BYTES);
  serve(1, 1);
  TEST_ASSERT_EQUAL_INT(1, fetch_count);
  TEST_ASSERT_EQUAL_size_t(REQUEST_MAX_BODY_BYTES, fetched_body_length);
}

static void test_oversized_body_is_rejected_without_sending(void) {
  put_text(REQUEST_PATH, POST_REQUEST);
  put_filled(BODY_PATH, REQUEST_MAX_BODY_BYTES + 1);
  serve(1, 1);
  TEST_ASSERT_EQUAL_INT(0, fetch_count);
  assert_result_contains("\"error\":\"invalid_request\"");
  TEST_ASSERT_EQUAL_INT(-1, find_file(BODY_PATH));
}

static void test_full_card_never_publishes_partial_result(void) {
  put_text(REQUEST_PATH, POST_REQUEST);
  writable_bytes = 4;
  serve(1, 1);
  TEST_ASSERT_EQUAL_INT(-1, find_file(RESULT_PATH));
  TEST_ASSERT_EQUAL_INT(-1, find_file(TEMPORARY_PATH));
}

static void test_log_names_host_without_secrets(void) {
  put_text(REQUEST_PATH, SECRET_REQUEST);
  serve(1, 1);
  TEST_ASSERT_NOT_NULL(strstr(log_text, "GET a.pl:"));
  TEST_ASSERT_NULL(strstr(log_text, "hidden"));
  TEST_ASSERT_NULL(strstr(log_text, "path-token"));
  TEST_ASSERT_NULL(strstr(log_text, "query-token"));
}

static void test_image_is_converted_and_described(void) {
  put_text(REQUEST_PATH, IMAGE_REQUEST);
  serve(1, 1);
  TEST_ASSERT_EQUAL_INT(1, convert_count);
  TEST_ASSERT_EQUAL_UINT(64, converted_max_side);
  assert_result_contains("\"error\":\"ok\"");
  assert_result_contains(
    "\"image\":{\"width\":50,\"height\":30,\"textureWidth\":64,\"textureHeight\":32}"
  );
}

static void test_undecodable_image_reports_image_error(void) {
  convert_result = IMAGE_INVALID;
  put_text(REQUEST_PATH, IMAGE_REQUEST);
  serve(1, 1);
  assert_result_contains("\"error\":\"image\"");
  assert_result_contains("\"status\":200");
}

static void test_image_with_error_status_is_not_decoded(void) {
  fetched_status = 404;
  put_text(REQUEST_PATH, IMAGE_REQUEST);
  serve(1, 1);
  TEST_ASSERT_EQUAL_INT(0, convert_count);
  assert_result_contains("\"error\":\"ok\"");
  assert_result_contains("\"status\":404");
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_request_without_body_is_sent);
  RUN_TEST(test_body_of_maximum_size_is_sent_whole);
  RUN_TEST(test_oversized_body_is_rejected_without_sending);
  RUN_TEST(test_full_card_never_publishes_partial_result);
  RUN_TEST(test_log_names_host_without_secrets);
  RUN_TEST(test_image_is_converted_and_described);
  RUN_TEST(test_undecodable_image_reports_image_error);
  RUN_TEST(test_image_with_error_status_is_not_decoded);
  return UNITY_END();
}
