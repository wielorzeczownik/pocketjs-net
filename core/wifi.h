#ifndef WIFI_H
#define WIFI_H

int wifi_init(void);

int wifi_ensure(void);

#define WIFI_MAX_SAVED 10

typedef struct {
  int slot;
  char name[64];
  char ssid[64];
} wifi_saved;

int wifi_list_saved(wifi_saved *out, int max);

int wifi_select(int slot);

void wifi_prefer(int slot);

typedef struct {
  const char *state;
  int slot;
  char ssid[64];
  char address[16];
  int strength;
} wifi_status;

void wifi_get_status(wifi_status *out);

#endif
