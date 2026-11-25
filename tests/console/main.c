#include "hardware_random.h"
#include "https.h"
#include "image.h"
#include "log.h"
#include "wifi.h"

#include <curl/curl.h>
#include <pspkernel.h>
#include <psprtc.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unity.h>

PSP_MODULE_INFO("consoletests", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(-1024);

#define LOG_PATH "ms0:/mbed.log"
#define IMAGE_SOURCE_PATH "ms0:/image.source"
#define IMAGE_TARGET_PATH "ms0:/image.img"
#define IMAGE_MAX_SIDE_TESTED 64
#define BODY_CAPACITY 512
#define MAX_RESPONSE_BYTES (256 * 1024)
#define RESPONSE_LIMIT_BYTES 16
#define DEADLINE_MILLISECONDS 100
#define DEADLINE_LIMIT_MILLISECONDS 5000

typedef struct {
  char text[BODY_CAPACITY];
  size_t length;
} body_buffer;

void setUp(void) {
}
void tearDown(void) {
}

static void finish(void) {
  https_shutdown();
  log_line("DONE\n");
  sceKernelExitGame();
}

static void log_clock(void) {
  ScePspDateTime clock;
  int result = sceRtcGetCurrentClock(&clock, 0);
  log_line(
    "rtc rc=%x %04u-%02u-%02u %02u:%02u:%02u time=%ld\n",
    result,
    clock.year,
    clock.month,
    clock.day,
    clock.hour,
    clock.minute,
    clock.second,
    (long)time(NULL)
  );
}

static void log_random_sample(void) {
  unsigned char sample[4] = {0};
  int result = hardware_random_read(NULL, sample, sizeof sample);
  log_line(
    "rng sample rc=%d %02x%02x%02x%02x\n",
    result,
    sample[0],
    sample[1],
    sample[2],
    sample[3]
  );
}

static https_response fetch(const char *name, https_request request) {
  https_response response;
  https_fetch(&request, &response);
  log_line(
    "%s: %s error=%s curl=%d handshake=%ums total=%ums redirects=%u "
    "status=%d body=%u\n",
    name,
    response.tls_version ? response.tls_version : "-",
    https_error_name(response.error),
    response.curl_code,
    response.handshake_milliseconds,
    response.total_milliseconds,
    response.redirects,
    response.status,
    response.body_bytes
  );
  return response;
}

static int count_bytes(void *context, const unsigned char *bytes, size_t length) {
  (void)bytes;
  *(size_t *)context += length;
  return 0;
}

static int keep_body(void *context, const unsigned char *bytes, size_t length) {
  body_buffer *body = context;
  if (length > sizeof body->text - 1 - body->length) {
    return -1;
  }
  memcpy(body->text + body->length, bytes, length);
  body->length += length;
  body->text[body->length] = 0;
  return 0;
}

static int head_contains(const https_response *response, const char *text) {
  size_t length = strlen(text);
  for (size_t index = 0; index + length <= response->head_length; index++) {
    if (strncasecmp(response->head + index, text, length) == 0) {
      return 1;
    }
  }
  return 0;
}

static void test_valid_certificate(void) {
  https_response response = fetch("valid", (https_request){.url = "https://example.com/"});
  TEST_ASSERT_EQUAL_INT(HTTPS_OK, response.error);
  TEST_ASSERT_EQUAL_INT(200, response.status);
  TEST_ASSERT_GREATER_THAN_UINT(0, response.body_bytes);
}

static void test_gzip_json(void) {
  size_t delivered = 0;
  https_response response = fetch(
    "gzip",
    (https_request){
      .url = "https://httpbin.org/gzip",
      .on_body = count_bytes,
      .context = &delivered,
    }
  );
  TEST_ASSERT_EQUAL_INT(HTTPS_OK, response.error);
  TEST_ASSERT_EQUAL_INT(200, response.status);
  TEST_ASSERT_GREATER_THAN_UINT(0, response.body_bytes);
  TEST_ASSERT_EQUAL_size_t(response.body_bytes, delivered);
  TEST_ASSERT_TRUE(head_contains(&response, "content-encoding: gzip"));
}

static void test_redirect_followed(void) {
  size_t delivered = 0;
  https_response response = fetch(
    "redirect",
    (https_request){
      .url = "https://httpbin.org/redirect/1",
      .on_body = count_bytes,
      .context = &delivered,
      .max_body_bytes = MAX_RESPONSE_BYTES,
    }
  );
  TEST_ASSERT_EQUAL_INT(HTTPS_OK, response.error);
  TEST_ASSERT_EQUAL_UINT(1, response.redirects);
  TEST_ASSERT_EQUAL_INT(200, response.status);
  TEST_ASSERT_EQUAL_size_t(response.body_bytes, delivered);
}

static https_response post_through_redirect(const char *name, const char *url, body_buffer *body) {
  return fetch(
    name,
    (https_request){
      .method = "POST",
      .url = url,
      .body = (const unsigned char *)"a=1",
      .body_length = 3,
      .on_body = keep_body,
      .context = body,
    }
  );
}

static void test_post_continues_as_get_after_see_other(void) {
  body_buffer body = {.length = 0};
  https_response response = post_through_redirect(
    "post 303",
    "https://httpbin.org/redirect-to?url=%2Fget&status_code=303",
    &body
  );
  TEST_ASSERT_EQUAL_INT(HTTPS_OK, response.error);
  TEST_ASSERT_EQUAL_UINT(1, response.redirects);
  TEST_ASSERT_EQUAL_INT(200, response.status);
  TEST_ASSERT_NOT_NULL(strstr(body.text, "httpbin.org/get"));
}

static void test_post_repeated_after_temporary_redirect(void) {
  body_buffer body = {.length = 0};
  https_response response = post_through_redirect(
    "post 307",
    "https://httpbin.org/redirect-to?url=%2Fpost&status_code=307",
    &body
  );
  TEST_ASSERT_EQUAL_INT(HTTPS_OK, response.error);
  TEST_ASSERT_EQUAL_UINT(1, response.redirects);
  TEST_ASSERT_EQUAL_INT(200, response.status);
  TEST_ASSERT_NOT_NULL(strstr(body.text, "\"a\": \"1\""));
}

static void assert_negotiates(const char *name, const char *url, const char *version) {
  https_response response = fetch(name, (https_request){.url = url});
  TEST_ASSERT_EQUAL_INT(HTTPS_OK, response.error);
  TEST_ASSERT_EQUAL_INT(200, response.status);
  TEST_ASSERT_EQUAL_STRING(version, response.tls_version);
}

static void test_tls13_negotiated(void) {
  assert_negotiates("tls1.3", "https://furryunicorn.com/", "TLSv1.3");
}

static void test_tls12_negotiated(void) {
  assert_negotiates("tls1.2", "https://tls-v1-2.badssl.com:1012/", "TLSv1.2");
}

static void test_user_agent_sent(void) {
  body_buffer body = {.length = 0};
  https_response response = fetch(
    "user-agent",
    (https_request){
      .url = "https://httpbin.org/user-agent",
      .on_body = keep_body,
      .context = &body,
    }
  );
  TEST_ASSERT_EQUAL_INT(HTTPS_OK, response.error);
  TEST_ASSERT_EQUAL_INT(200, response.status);
  TEST_ASSERT_NOT_NULL(strstr(body.text, "\"PocketJS-net/2.0 ("));
}

static void test_app_product_keeps_device_details(void) {
  body_buffer body = {.length = 0};
  https_response response = fetch(
    "user-agent product",
    (https_request){
      .url = "https://httpbin.org/user-agent",
      .product = "MyApp/2",
      .on_body = keep_body,
      .context = &body,
    }
  );
  TEST_ASSERT_EQUAL_INT(HTTPS_OK, response.error);
  TEST_ASSERT_NOT_NULL(strstr(body.text, "\"MyApp/2 (PSP"));
  TEST_ASSERT_NOT_NULL(strstr(body.text, "mbedTLS/"));
}

static void test_app_user_agent_replaces_default(void) {
  static const char *const headers[] = {"User-Agent: MyApp/2", NULL};
  body_buffer body = {.length = 0};
  https_response response = fetch(
    "user-agent override",
    (https_request){
      .url = "https://httpbin.org/user-agent",
      .headers = headers,
      .on_body = keep_body,
      .context = &body,
    }
  );
  TEST_ASSERT_EQUAL_INT(HTTPS_OK, response.error);
  TEST_ASSERT_NOT_NULL(strstr(body.text, "\"MyApp/2\""));
  TEST_ASSERT_NULL(strstr(body.text, "PocketJS"));
}

static void test_plain_http_works(void) {
  https_response response = fetch("http", (https_request){.url = "http://example.com/"});
  TEST_ASSERT_EQUAL_INT(HTTPS_OK, response.error);
  TEST_ASSERT_EQUAL_INT(200, response.status);
  TEST_ASSERT_NULL(response.tls_version);
}

static void test_redirect_to_http_refused(void) {
  https_response response = fetch(
    "https to http",
    (https_request){.url = "https://httpbin.org/redirect-to?url=http%3A%2F%2Fexample.com%2F"}
  );
  TEST_ASSERT_EQUAL_INT(HTTPS_ERROR_REDIRECT, response.error);
}

static void assert_refused(const char *name, const char *url) {
  https_response response = fetch(name, (https_request){.url = url});
  TEST_ASSERT_EQUAL_INT(HTTPS_ERROR_TLS, response.error);
  TEST_ASSERT_EQUAL_INT(CURLE_PEER_FAILED_VERIFICATION, response.curl_code);
  TEST_ASSERT_EQUAL_INT(0, response.status);
}

static void test_expired_refused(void) {
  assert_refused("expired", "https://expired.badssl.com/");
}

static void test_self_signed_refused(void) {
  assert_refused("self-signed", "https://self-signed.badssl.com/");
}

static void test_untrusted_root_refused(void) {
  assert_refused("untrusted", "https://untrusted-root.badssl.com/");
}

static void test_wrong_host_refused(void) {
  assert_refused("wrong-host", "https://wrong.host.badssl.com/");
}

static void test_response_limit_enforced(void) {
  https_response response = fetch(
    "limit",
    (https_request){
      .url = "https://example.com/",
      .max_body_bytes = RESPONSE_LIMIT_BYTES,
    }
  );
  TEST_ASSERT_EQUAL_INT(HTTPS_ERROR_RESPONSE_TOO_LARGE, response.error);
}

static void test_deadline_enforced(void) {
  https_response response = fetch(
    "deadline",
    (https_request){
      .url = "https://example.com/",
      .timeout_milliseconds = DEADLINE_MILLISECONDS,
    }
  );
  TEST_ASSERT_EQUAL_INT(HTTPS_ERROR_TIMEOUT, response.error);
  TEST_ASSERT_LESS_THAN_UINT(DEADLINE_LIMIT_MILLISECONDS, response.total_milliseconds);
}

static int write_file(void *context, const unsigned char *bytes, size_t length) {
  return fwrite(bytes, length, 1, (FILE *)context) == 1 ? 0 : -1;
}

static void assert_image_converts(const char *name, const char *url) {
  FILE *source = fopen(IMAGE_SOURCE_PATH, "wb");
  TEST_ASSERT_NOT_NULL(source);
  https_response response =
    fetch(name, (https_request){.url = url, .on_body = write_file, .context = source});
  fclose(source);
  TEST_ASSERT_EQUAL_INT(HTTPS_OK, response.error);
  TEST_ASSERT_EQUAL_INT(200, response.status);
  image_options options = {.max_side = IMAGE_MAX_SIDE_TESTED, .pixels = IMAGE_PIXELS_AUTOMATIC};
  image_size size;
  u64 started = (u64)sceKernelGetSystemTimeWide();
  image_error error = image_convert(IMAGE_SOURCE_PATH, IMAGE_TARGET_PATH, &options, &size);
  log_line(
    "%s image: %s %ux%u, %ums\n",
    name,
    image_error_name(error),
    size.width,
    size.height,
    (unsigned)(((u64)sceKernelGetSystemTimeWide() - started) / 1000)
  );
  remove(IMAGE_SOURCE_PATH);
  remove(IMAGE_TARGET_PATH);
  TEST_ASSERT_EQUAL_INT(IMAGE_OK, error);
  TEST_ASSERT_EQUAL_UINT(
    IMAGE_MAX_SIDE_TESTED,
    size.width > size.height ? size.width : size.height
  );
}

static void test_jpeg_converts(void) {
  assert_image_converts("jpeg", "https://httpbin.org/image/jpeg");
}

static void test_png_converts(void) {
  assert_image_converts("png", "https://httpbin.org/image/png");
}

static void test_webp_converts(void) {
  assert_image_converts("webp", "https://httpbin.org/image/webp");
}

static int run_tests(void) {
  UNITY_BEGIN();
  RUN_TEST(test_valid_certificate);
  RUN_TEST(test_gzip_json);
  RUN_TEST(test_redirect_followed);
  RUN_TEST(test_post_continues_as_get_after_see_other);
  RUN_TEST(test_post_repeated_after_temporary_redirect);
  RUN_TEST(test_tls13_negotiated);
  RUN_TEST(test_tls12_negotiated);
  RUN_TEST(test_user_agent_sent);
  RUN_TEST(test_app_user_agent_replaces_default);
  RUN_TEST(test_app_product_keeps_device_details);
  RUN_TEST(test_plain_http_works);
  RUN_TEST(test_redirect_to_http_refused);
  RUN_TEST(test_expired_refused);
  RUN_TEST(test_self_signed_refused);
  RUN_TEST(test_untrusted_root_refused);
  RUN_TEST(test_wrong_host_refused);
  RUN_TEST(test_response_limit_enforced);
  RUN_TEST(test_deadline_enforced);
  RUN_TEST(test_jpeg_converts);
  RUN_TEST(test_png_converts);
  RUN_TEST(test_webp_converts);
  return UNITY_END();
}

int main(void) {
  log_reset();
  log_clock();
  if (wifi_init() || wifi_ensure()) {
    log_line("WIFI FAILED\n");
    finish();
    return 0;
  }
  log_random_sample();
  if (https_init()) {
    log_line("TLS INIT FAILED\n");
    finish();
    return 0;
  }
  if (!freopen(LOG_PATH, "a", stdout)) {
    log_line("LOG REDIRECT FAILED\n");
    finish();
    return 0;
  }
  setvbuf(stdout, NULL, _IONBF, 0);
  int failures = run_tests();
  log_line("RESULT %s\n", failures ? "FAILED" : "OK");
  finish();
  return 0;
}
