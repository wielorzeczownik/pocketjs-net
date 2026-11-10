#include "log.h"

#include <string.h>
#include <unity.h>

#define PSP_NETPARAM_NAME 0
#define PSP_NETPARAM_SSID 1
#define PSP_NET_MODULE_COMMON 1
#define PSP_NET_MODULE_INET 2
#define PSP_NET_APCTL_STATE_DISCONNECTED 0
#define PSP_NET_APCTL_STATE_JOINING 2
#define PSP_NET_APCTL_STATE_GOT_IP 4
#define PSP_NET_APCTL_INFO_SSID 1
#define PSP_NET_APCTL_INFO_IP 2
#define PSP_NET_APCTL_INFO_STRENGTH 3
#define MAX_RECORDED_ATTEMPTS 16
#define SAVED_SLOTS ((1U << 2U) | (1U << 3U) | (1U << 5U))

typedef union {
  char asString[128];
} netData;

union SceNetApctlInfo {
  char ssid[33];
  char ip[16];
  unsigned strength;
};

static unsigned saved_mask;
static int reachable_slot;
static int hanging_slot;
static int every_slot_hangs;
static int switch_position;
static int current_slot;
static int current_phase;
static int delay_count;
static int disconnect_count;
static int attempts[MAX_RECORDED_ATTEMPTS];
static int attempt_count;

int sceUtilityCheckNetParam(int slot) {
  return saved_mask & (1U << (unsigned)slot) ? 0 : -1;
}
// NOLINTBEGIN(readability-named-parameter): these stubs ignore their arguments
int sceUtilityGetNetParam(int, int, netData *) {
  return -1;
}
int sceUtilityLoadNetModule(int) {
  return 0;
}
int sceNetInit(int, int, int, int, int) {
  return 0;
}
int sceNetInetInit(void) {
  return 0;
}
int sceNetResolverInit(void) {
  return 0;
}
int sceNetApctlInit(int, int) {
  return 0;
}
int sceNetApctlAddHandler(void (*)(int, int, int, int, void *), void *) {
  return 0;
}
int sceNetApctlGetInfo(int, union SceNetApctlInfo *) {
  return -1;
}
int sceWlanGetSwitchState(void) {
  return switch_position;
}
void log_line(const char *, ...) {
}

int sceKernelDelayThread(unsigned) {
  delay_count++;
  return 0;
}
// NOLINTEND(readability-named-parameter)

int sceNetApctlConnect(int slot) {
  attempts[attempt_count++] = slot;
  current_slot = slot;
  current_phase = 0;
  return 0;
}

int sceNetApctlDisconnect(void) {
  disconnect_count++;
  current_slot = 0;
  return 0;
}

int sceNetApctlGetState(int *state) {
  *state = PSP_NET_APCTL_STATE_DISCONNECTED;
  if (!current_slot) {
    return 0;
  }
  current_phase++;
  if (current_phase == 1) {
    return 0;
  }
  *state = PSP_NET_APCTL_STATE_JOINING;
  if (current_phase == 2 || current_slot == hanging_slot || every_slot_hangs) {
    return 0;
  }
  if (current_slot == reachable_slot) {
    *state = PSP_NET_APCTL_STATE_GOT_IP;
    return 0;
  }
  current_slot = 0;
  *state = PSP_NET_APCTL_STATE_DISCONNECTED;
  return 0;
}

// NOLINTNEXTLINE(bugprone-suspicious-include): tests reach the module's statics
#include "wifi.c"

void setUp(void) {
  saved_mask = SAVED_SLOTS;
  reachable_slot = 3;
  hanging_slot = 0;
  every_slot_hangs = 0;
  switch_position = 1;
  current_slot = 0;
  current_phase = 0;
  delay_count = 0;
  disconnect_count = 0;
  attempt_count = 0;
  chosen_slot = 0;
  explicit_choice = 0;
}

void tearDown(void) {
}

static void assert_attempts(const int *expected, int count) {
  TEST_ASSERT_EQUAL_INT(count, attempt_count);
  if (count) {
    TEST_ASSERT_EQUAL_INT_ARRAY(expected, attempts, count);
  }
}

static void test_moves_to_next_saved_network(void) {
  static const int expected[] = {2, 3};
  wifi_status status;
  TEST_ASSERT_EQUAL_INT(0, wifi_ensure());
  assert_attempts(expected, 2);
  TEST_ASSERT_LESS_THAN_INT(10, delay_count);
  wifi_get_status(&status);
  TEST_ASSERT_EQUAL_INT(3, status.slot);
}

static void test_stays_on_connected_network(void) {
  static const int expected[] = {2, 3};
  TEST_ASSERT_EQUAL_INT(0, wifi_ensure());
  TEST_ASSERT_EQUAL_INT(0, wifi_ensure());
  assert_attempts(expected, 2);
}

static void test_tries_preferred_network_first(void) {
  static const int expected[] = {5, 2, 3};
  wifi_prefer(5);
  TEST_ASSERT_EQUAL_INT(0, wifi_ensure());
  assert_attempts(expected, 3);
}

static void test_ignores_preference_for_empty_slot(void) {
  wifi_prefer(7);
  TEST_ASSERT_EQUAL_INT(0, chosen_slot);
}

static void test_explicit_choice_does_not_fall_back(void) {
  static const int expected[] = {2};
  TEST_ASSERT_EQUAL_INT(0, wifi_select(2));
  TEST_ASSERT_EQUAL_INT(-1, wifi_ensure());
  assert_attempts(expected, 1);
}

static void test_falls_back_after_failed_explicit_choice(void) {
  static const int expected[] = {2, 2, 3};
  TEST_ASSERT_EQUAL_INT(0, wifi_select(2));
  TEST_ASSERT_EQUAL_INT(-1, wifi_ensure());
  TEST_ASSERT_EQUAL_INT(0, wifi_ensure());
  assert_attempts(expected, 3);
}

static void test_explicit_choice_connects(void) {
  static const int expected[] = {3};
  TEST_ASSERT_EQUAL_INT(0, wifi_select(3));
  TEST_ASSERT_EQUAL_INT(0, wifi_ensure());
  assert_attempts(expected, 1);
}

static void test_leaves_hanging_network_after_deadline(void) {
  static const int expected[] = {2, 3};
  hanging_slot = 2;
  TEST_ASSERT_EQUAL_INT(0, wifi_ensure());
  assert_attempts(expected, 2);
  TEST_ASSERT_GREATER_OR_EQUAL_INT(CONNECT_POLLS, delay_count);
  TEST_ASSERT_EQUAL_INT(1, disconnect_count);
}

static void test_stops_trying_after_connection_budget(void) {
  static const int expected[] = {2, 3};
  every_slot_hangs = 1;
  TEST_ASSERT_EQUAL_INT(-1, wifi_ensure());
  assert_attempts(expected, 2);
  TEST_ASSERT_LESS_OR_EQUAL_INT(CONNECT_BUDGET_POLLS, delay_count);
}

static void test_fails_when_nothing_connects(void) {
  static const int expected[] = {2, 3, 5};
  reachable_slot = 0;
  TEST_ASSERT_EQUAL_INT(-1, wifi_ensure());
  assert_attempts(expected, 3);
  TEST_ASSERT_EQUAL_INT(0, chosen_slot);
}

static void test_does_not_connect_with_radio_off(void) {
  switch_position = 0;
  TEST_ASSERT_EQUAL_INT(-1, wifi_ensure());
  assert_attempts(NULL, 0);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_moves_to_next_saved_network);
  RUN_TEST(test_stays_on_connected_network);
  RUN_TEST(test_tries_preferred_network_first);
  RUN_TEST(test_ignores_preference_for_empty_slot);
  RUN_TEST(test_explicit_choice_does_not_fall_back);
  RUN_TEST(test_falls_back_after_failed_explicit_choice);
  RUN_TEST(test_explicit_choice_connects);
  RUN_TEST(test_leaves_hanging_network_after_deadline);
  RUN_TEST(test_stops_trying_after_connection_budget);
  RUN_TEST(test_fails_when_nothing_connects);
  RUN_TEST(test_does_not_connect_with_radio_off);
  return UNITY_END();
}
