#include "device_info.h"

#include <string.h>
#include <unity.h>

void setUp(void) {
}
void tearDown(void) {
}

static void test_names_known_models(void) {
  TEST_ASSERT_EQUAL_STRING("PSP-3000", device_model_name(3));
  TEST_ASSERT_EQUAL_STRING("04g", device_board_name(3));
  TEST_ASSERT_EQUAL_STRING("PSP Go", device_model_name(4));
  TEST_ASSERT_EQUAL_STRING("PSP-E1000", device_model_name(10));
  TEST_ASSERT_EQUAL_STRING("11g", device_board_name(10));
}

static void test_falls_back_for_unknown_models(void) {
  TEST_ASSERT_EQUAL_STRING("PSP", device_model_name(5));
  TEST_ASSERT_EQUAL_STRING("", device_board_name(5));
  TEST_ASSERT_EQUAL_STRING("PSP", device_model_name(-1));
  TEST_ASSERT_EQUAL_STRING("PSP", device_model_name(99));
}

static void test_formats_firmware(void) {
  char text[16];
  TEST_ASSERT_EQUAL_STRING("6.61", device_firmware(0x06060110, text, sizeof text));
  TEST_ASSERT_EQUAL_STRING("5.00", device_firmware(0x05000010, text, sizeof text));
}

static void test_builds_user_agent(void) {
  char text[96];
  TEST_ASSERT_EQUAL_STRING(
    "PocketJS-net/0.1 (PSP-3000; 04g; 6.61) mbedTLS/3.6.7",
    device_user_agent(NULL, 3, 0x06060110, "3.6.7", text, sizeof text)
  );
  TEST_ASSERT_EQUAL_STRING(
    "PocketJS-net/0.1 (PSP; 6.61) mbedTLS/3.6.7",
    device_user_agent(NULL, 42, 0x06060110, "3.6.7", text, sizeof text)
  );
  TEST_ASSERT_EQUAL_STRING(
    "MyApp/2 (PSP-3000; 04g; 6.61) mbedTLS/3.6.7",
    device_user_agent("MyApp/2", 3, 0x06060110, "3.6.7", text, sizeof text)
  );
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_names_known_models);
  RUN_TEST(test_falls_back_for_unknown_models);
  RUN_TEST(test_formats_firmware);
  RUN_TEST(test_builds_user_agent);
  return UNITY_END();
}
