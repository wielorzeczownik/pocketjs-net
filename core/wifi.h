#ifndef WIFI_H
#define WIFI_H

int wifi_init(void);

int wifi_ensure(void);

#define WIFI_MAX_SAVED 10
#define WIFI_NAME_BYTES 64
#define WIFI_ADDRESS_BYTES 16

typedef struct {
  int slot;
  char name[WIFI_NAME_BYTES];
  char ssid[WIFI_NAME_BYTES];
} wifi_saved;

int wifi_list_saved(wifi_saved *out, int max);

int wifi_select(int slot);

void wifi_prefer(int slot);

typedef struct {
  const char *state;
  int slot;
  char ssid[WIFI_NAME_BYTES];
  char address[WIFI_ADDRESS_BYTES];
  int strength;
} wifi_status;

void wifi_get_status(wifi_status *out);

#endif
