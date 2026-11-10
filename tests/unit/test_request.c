#include "request.h"

#include <stdio.h>
#include <string.h>
#include <unity.h>

#define REQUEST_PREFIX "{\"method\":\"GET\",\"url\":\"https://a.pl/\""
#define HEADERS_PREFIX REQUEST_PREFIX ",\"headers\":{"

static char large_request[64 * 1024];

void setUp(void) {
}
void tearDown(void) {
}

static int parse(const char *text, parsed_request *output) {
  return request_parse(text, strlen(text), output);
}

static int is_rejected(const char *text) {
  parsed_request parsed;
  int result = parse(text, &parsed);
  request_free(&parsed);
  return result == -1;
}

static void build_headers(int header_count) {
  size_t used = (size_t)snprintf(large_request, sizeof large_request, "%s", HEADERS_PREFIX);
  for (int index = 0; index < header_count; index++) {
    used += (size_t)snprintf(
      large_request + used,
      sizeof large_request - used,
      "%s\"X-%d\":\"v\"",
      index ? "," : "",
      index
    );
  }
  snprintf(large_request + used, sizeof large_request - used, "}}");
}

static void test_parses_minimal_request(void) {
  parsed_request parsed;
  TEST_ASSERT_EQUAL_INT(0, parse("{\"method\":\"GET\",\"url\":\"https://a.pl/\"}", &parsed));
  TEST_ASSERT_EQUAL_STRING("GET", parsed.method);
  TEST_ASSERT_EQUAL_STRING("https://a.pl/", parsed.url);
  TEST_ASSERT_EQUAL_UINT(0, parsed.timeout_milliseconds);
  TEST_ASSERT_EQUAL_UINT(0, parsed.max_body_bytes);
  TEST_ASSERT_EQUAL_STRING("Content-Type:", parsed.headers[0]);
  TEST_ASSERT_NULL(parsed.headers[1]);
  request_free(&parsed);
}

static void test_limits_response_by_kind(void) {
  parsed_request parsed;
  TEST_ASSERT_EQUAL_INT(0, parse(REQUEST_PREFIX ",\"maxBytes\":999999999}", &parsed));
  TEST_ASSERT_FALSE(parsed.is_image);
  TEST_ASSERT_EQUAL_UINT(REQUEST_MAX_RESPONSE_BYTES, parsed.max_body_bytes);
  request_free(&parsed);
  TEST_ASSERT_EQUAL_INT(0, parse(REQUEST_PREFIX ",\"image\":{}}", &parsed));
  TEST_ASSERT_TRUE(parsed.is_image);
  TEST_ASSERT_EQUAL_UINT(REQUEST_DEFAULT_IMAGE_BYTES, parsed.max_body_bytes);
  TEST_ASSERT_EQUAL_INT(IMAGE_PIXELS_AUTOMATIC, parsed.image_pixels);
  request_free(&parsed);
  TEST_ASSERT_EQUAL_INT(
    0,
    parse(REQUEST_PREFIX ",\"maxBytes\":999999999,\"image\":{\"maxSide\":128,\"psm\":3}}", &parsed)
  );
  TEST_ASSERT_EQUAL_UINT(REQUEST_MAX_IMAGE_BYTES, parsed.max_body_bytes);
  TEST_ASSERT_EQUAL_UINT(128, parsed.image_max_side);
  TEST_ASSERT_EQUAL_INT(IMAGE_PIXELS_8888, parsed.image_pixels);
  request_free(&parsed);
}

static void test_rejects_malformed_product(void) {
  TEST_ASSERT_TRUE(is_rejected(REQUEST_PREFIX ",\"userAgentProduct\":2}"));
  TEST_ASSERT_TRUE(is_rejected(REQUEST_PREFIX ",\"userAgentProduct\":\"\"}"));
  TEST_ASSERT_TRUE(is_rejected(REQUEST_PREFIX ",\"userAgentProduct\":\"A\\r\\nX: y\"}"));
}

static void test_rejects_malformed_image_options(void) {
  TEST_ASSERT_TRUE(is_rejected(REQUEST_PREFIX ",\"image\":true}"));
  TEST_ASSERT_TRUE(is_rejected(REQUEST_PREFIX ",\"image\":{\"maxSide\":-1}}"));
  TEST_ASSERT_TRUE(is_rejected(REQUEST_PREFIX ",\"image\":{\"psm\":2}}"));
  TEST_ASSERT_TRUE(is_rejected(REQUEST_PREFIX ",\"image\":{\"psm\":3.5}}"));
  TEST_ASSERT_TRUE(is_rejected(REQUEST_PREFIX ",\"image\":{\"psm\":\"3\"}}"));
}

static void test_parses_limits_and_headers(void) {
  parsed_request parsed;
  TEST_ASSERT_EQUAL_INT(
    0,
    parse(
      "{\"method\":\"POST\",\"url\":\"https://a.pl/x\","
      "\"timeoutMs\":5000,\"maxBytes\":1024,"
      "\"userAgentProduct\":\"MyApp/2\","
      "\"headers\":{\"Accept\":\"text/plain\",\"X-A\":\"b:c\","
      "\"User-Agent\":\"Bot/1\"}}",
      &parsed
    )
  );
  TEST_ASSERT_EQUAL_UINT(5000, parsed.timeout_milliseconds);
  TEST_ASSERT_EQUAL_UINT(1024, parsed.max_body_bytes);
  TEST_ASSERT_EQUAL_STRING("Accept: text/plain", parsed.headers[0]);
  TEST_ASSERT_EQUAL_STRING("X-A: b:c", parsed.headers[1]);
  TEST_ASSERT_EQUAL_STRING("User-Agent: Bot/1", parsed.headers[2]);
  TEST_ASSERT_EQUAL_STRING("MyApp/2", parsed.product);
  TEST_ASSERT_EQUAL_STRING("Content-Type:", parsed.headers[3]);
  TEST_ASSERT_NULL(parsed.headers[4]);
  request_free(&parsed);
}

static void test_rejects_malformed_requests(void) {
  static const char *const requests[] = {
    "",
    "not json",
    "[]",
    "{\"url\":\"https://a.pl/\"}",
    "{\"method\":\"GET\"}",
    "{\"method\":\"TRACE\",\"url\":\"https://a.pl/\"}",
    "{\"method\":\"get\",\"url\":\"https://a.pl/\"}",
    "{\"method\":\"GET\",\"url\":\"https://a.pl/\\r\\nEvil: 1\"}",
    REQUEST_PREFIX ",\"timeoutMs\":-1}",
    REQUEST_PREFIX ",\"timeoutMs\":1.5}",
    REQUEST_PREFIX ",\"timeoutMs\":\"5\"}",
    REQUEST_PREFIX ",\"headers\":[]}",
    HEADERS_PREFIX "\"X\":1}}",
    HEADERS_PREFIX "\"Bad Name\":\"v\"}}",
    HEADERS_PREFIX "\"\":\"v\"}}",
    HEADERS_PREFIX "\"X\":\"a\\rb\"}}",
    HEADERS_PREFIX "\"host\":\"evil\"}}",
    HEADERS_PREFIX "\"Content-Length\":\"1\"}}",
    HEADERS_PREFIX "\"Transfer-Encoding\":\"chunked\"}}",
  };
  for (size_t index = 0; index < sizeof requests / sizeof requests[0]; index++) {
    TEST_ASSERT_TRUE_MESSAGE(is_rejected(requests[index]), requests[index]);
  }
}

static void test_accepts_maximum_header_count(void) {
  parsed_request parsed;
  build_headers(REQUEST_MAX_HEADERS);
  TEST_ASSERT_EQUAL_INT(0, parse(large_request, &parsed));
  TEST_ASSERT_NOT_NULL(parsed.headers[REQUEST_MAX_HEADERS - 1]);
  TEST_ASSERT_EQUAL_STRING("Content-Type:", parsed.headers[REQUEST_MAX_HEADERS]);
  TEST_ASSERT_NULL(parsed.headers[REQUEST_MAX_HEADERS + 1]);
  request_free(&parsed);
}

static void test_rejects_too_many_headers(void) {
  build_headers(REQUEST_MAX_HEADERS + 1);
  TEST_ASSERT_TRUE(is_rejected(large_request));
}

static void test_rejects_oversized_header(void) {
  size_t used = (size_t)snprintf(large_request, sizeof large_request, "%s\"X\":\"", HEADERS_PREFIX);
  memset(large_request + used, 'v', REQUEST_MAX_HEADER_BYTES + 800);
  used += REQUEST_MAX_HEADER_BYTES + 800;
  snprintf(large_request + used, sizeof large_request - used, "\"}}");
  TEST_ASSERT_TRUE(is_rejected(large_request));
}

static void test_keeps_content_type_from_caller(void) {
  parsed_request parsed;
  TEST_ASSERT_EQUAL_INT(0, parse(HEADERS_PREFIX "\"content-type\":\"text/csv\"}}", &parsed));
  TEST_ASSERT_EQUAL_STRING("content-type: text/csv", parsed.headers[0]);
  TEST_ASSERT_NULL(parsed.headers[1]);
  request_free(&parsed);
}

static void test_similar_header_is_not_content_type(void) {
  parsed_request parsed;
  TEST_ASSERT_EQUAL_INT(0, parse(HEADERS_PREFIX "\"Content-Type-X\":\"v\"}}", &parsed));
  TEST_ASSERT_EQUAL_STRING("Content-Type:", parsed.headers[1]);
  request_free(&parsed);
}

static void assert_host(const char *expected, const char *url) {
  int length = 0;
  const char *host = request_host(url, &length);
  TEST_ASSERT_EQUAL_INT((int)strlen(expected), length);
  TEST_ASSERT_EQUAL_MEMORY(expected, host, strlen(expected));
}

static void test_host_leaves_out_everything_else(void) {
  assert_host("a.pl", "https://a.pl");
  assert_host("a.pl:8443", "https://a.pl:8443/secret?key=value");
  assert_host("a.pl", "https://user:password@a.pl/path");
  assert_host("a.pl", "https://a.pl?key=value@other");
  assert_host("a.pl", "https://a.pl#fragment");
  assert_host("a.pl", "a.pl/secret");
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_keeps_content_type_from_caller);
  RUN_TEST(test_similar_header_is_not_content_type);
  RUN_TEST(test_host_leaves_out_everything_else);
  RUN_TEST(test_parses_minimal_request);
  RUN_TEST(test_parses_limits_and_headers);
  RUN_TEST(test_limits_response_by_kind);
  RUN_TEST(test_rejects_malformed_image_options);
  RUN_TEST(test_rejects_malformed_product);
  RUN_TEST(test_rejects_malformed_requests);
  RUN_TEST(test_accepts_maximum_header_count);
  RUN_TEST(test_rejects_too_many_headers);
  RUN_TEST(test_rejects_oversized_header);
  return UNITY_END();
}
