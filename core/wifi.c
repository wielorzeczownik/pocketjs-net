#include "wifi.h"

#include "log.h"

#include <pspkernel.h>
#include <pspnet.h>
#include <pspnet_apctl.h>
#include <pspnet_inet.h>
#include <pspnet_resolver.h>
#include <psputility.h>
#include <pspwlan.h>
#include <string.h>

#define MAX_PROFILE 10
#define CONNECT_POLLS 400
#define POLL_MICROSECONDS 50000
#define THREE_BARS_MIN_STRENGTH 66
#define TWO_BARS_MIN_STRENGTH 33
#define NET_POOL_BYTES (128 * 1024)
#define NET_THREAD_PRIORITY 42
#define NET_THREAD_STACK_BYTES (4 * 1024)
#define ACCESS_POINT_THREAD_STACK_BYTES 0x8000
#define ACCESS_POINT_THREAD_PRIORITY 48
// About 45 s, so that joining a network fits inside the answer margin of the SDK.
#define CONNECT_BUDGET_POLLS 900

static void on_state(int previous_state, int next_state, int event, int error, void *argument) {
  (void)argument;
  log_line("apctl %d->%d event=%d error=%x\n", previous_state, next_state, event, error);
}

static int chosen_slot;
static int explicit_choice;
static int polls_used;

static void leave_network(void) {
  int state = PSP_NET_APCTL_STATE_GOT_IP;
  sceNetApctlDisconnect();
  for (int attempt = 0; state != PSP_NET_APCTL_STATE_DISCONNECTED && attempt < CONNECT_POLLS;
       attempt++) {
    sceKernelDelayThread(POLL_MICROSECONDS);
    polls_used++;
    sceNetApctlGetState(&state);
  }
}

static int wait_for_address(void) {
  int started = 0;
  for (int attempt = 0; attempt < CONNECT_POLLS; attempt++) {
    int state = PSP_NET_APCTL_STATE_DISCONNECTED;
    sceNetApctlGetState(&state);
    if (state == PSP_NET_APCTL_STATE_GOT_IP) {
      return 0;
    }
    if (state != PSP_NET_APCTL_STATE_DISCONNECTED) {
      started = 1;
    } else if (started) {
      return -1;
    }
    sceKernelDelayThread(POLL_MICROSECONDS);
    polls_used++;
  }
  leave_network();
  return -1;
}

static int try_profile(int profile) {
  if (polls_used + CONNECT_POLLS > CONNECT_BUDGET_POLLS) {
    log_line("connect budget used, skipping profile=%d\n", profile);
    return -1;
  }
  int result = sceNetApctlConnect(profile);
  log_line("connect profile=%d rc=%x\n", profile, result);
  if (result < 0 || wait_for_address()) {
    return -1;
  }
  chosen_slot = profile;
  return 0;
}

static void copy_text(char *out, size_t size, const char *text) {
  size_t length = strnlen(text, size - 1);
  memcpy(out, text, length);
  out[length] = 0;
}

int wifi_list_saved(wifi_saved *out, int max) {
  int count = 0;
  for (int slot = 1; slot <= MAX_PROFILE && count < max; slot++) {
    if (sceUtilityCheckNetParam(slot)) {
      continue;
    }
    netData data;
    wifi_saved *saved = &out[count++];
    saved->slot = slot;
    saved->name[0] = saved->ssid[0] = 0;
    if (sceUtilityGetNetParam(slot, PSP_NETPARAM_NAME, &data) == 0) {
      copy_text(saved->name, sizeof saved->name, data.asString);
    }
    if (sceUtilityGetNetParam(slot, PSP_NETPARAM_SSID, &data) == 0) {
      copy_text(saved->ssid, sizeof saved->ssid, data.asString);
    }
  }
  return count;
}

int wifi_select(int slot) {
  if (slot < 1 || slot > MAX_PROFILE || sceUtilityCheckNetParam(slot)) {
    return -1;
  }
  int state = 0;
  sceNetApctlGetState(&state);
  if (slot != chosen_slot && state != PSP_NET_APCTL_STATE_DISCONNECTED) {
    leave_network();
  }
  chosen_slot = slot;
  explicit_choice = 1;
  return 0;
}

void wifi_prefer(int slot) {
  if (slot >= 1 && slot <= MAX_PROFILE && sceUtilityCheckNetParam(slot) == 0) {
    chosen_slot = slot;
  }
}

static int signal_bars(unsigned strength) {
  if (strength >= THREE_BARS_MIN_STRENGTH) {
    return 3;
  }
  if (strength >= TWO_BARS_MIN_STRENGTH) {
    return 2;
  }
  return strength > 0 ? 1 : 0;
}

void wifi_get_status(wifi_status *out) {
  memset(out, 0, sizeof *out);
  out->slot = chosen_slot;
  int state = 0;
  sceNetApctlGetState(&state);
  if (state == PSP_NET_APCTL_STATE_GOT_IP) {
    union SceNetApctlInfo info;
    out->state = "connected";
    memset(&info, 0, sizeof info);
    if (sceNetApctlGetInfo(PSP_NET_APCTL_INFO_SSID, &info) == 0) {
      copy_text(out->ssid, sizeof out->ssid, (const char *)info.ssid);
    }
    memset(&info, 0, sizeof info);
    if (sceNetApctlGetInfo(PSP_NET_APCTL_INFO_IP, &info) == 0) {
      copy_text(out->address, sizeof out->address, info.ip);
    }
    memset(&info, 0, sizeof info);
    if (sceNetApctlGetInfo(PSP_NET_APCTL_INFO_STRENGTH, &info) == 0) {
      out->strength = signal_bars(info.strength);
    }
  } else if (state != PSP_NET_APCTL_STATE_DISCONNECTED) {
    out->state = "connecting";
  } else {
    out->state = sceWlanGetSwitchState() == 0 ? "off" : "idle";
  }
}

int wifi_init(void) {
  int common_module = sceUtilityLoadNetModule(PSP_NET_MODULE_COMMON);
  int internet_module = sceUtilityLoadNetModule(PSP_NET_MODULE_INET);
  log_line("load common=%x inet=%x\n", common_module, internet_module);
  int network_result = sceNetInit(
    NET_POOL_BYTES,
    NET_THREAD_PRIORITY,
    NET_THREAD_STACK_BYTES,
    NET_THREAD_PRIORITY,
    NET_THREAD_STACK_BYTES
  );
  int internet_result = sceNetInetInit();
  int resolver_result = sceNetResolverInit();
  int access_point_result =
    sceNetApctlInit(ACCESS_POINT_THREAD_STACK_BYTES, ACCESS_POINT_THREAD_PRIORITY);
  log_line(
    "init net=%x inet=%x resolver=%x apctl=%x\n",
    network_result,
    internet_result,
    resolver_result,
    access_point_result
  );
  if (
    common_module < 0 || internet_module < 0 || network_result < 0 || internet_result < 0 ||
    resolver_result < 0 || access_point_result < 0
  ) {
    return -1;
  }
  sceNetApctlAddHandler(on_state, NULL);
  return 0;
}

int wifi_ensure(void) {
  int state = 0;
  polls_used = 0;
  sceNetApctlGetState(&state);
  if (state == PSP_NET_APCTL_STATE_GOT_IP) {
    return 0;
  }
  if (state != PSP_NET_APCTL_STATE_DISCONNECTED && wait_for_address() == 0) {
    return 0;
  }
  if (sceWlanGetSwitchState() == 0) {
    log_line("wlan switch off\n");
    return -1;
  }
  int preferred = chosen_slot;
  if (preferred > 0 && sceUtilityCheckNetParam(preferred) == 0 && try_profile(preferred) == 0) {
    return 0;
  }
  if (explicit_choice) {
    explicit_choice = 0;
    return -1;
  }
  for (int profile = 1; profile <= MAX_PROFILE; profile++) {
    if (
      profile != preferred && sceUtilityCheckNetParam(profile) == 0 && try_profile(profile) == 0
    ) {
      return 0;
    }
  }
  log_line("no saved network connected\n");
  return -1;
}
