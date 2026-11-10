#include "request.h"

#include <cjson/cJSON.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

// Above every limit in the protocol and still safe to read through cJSON's int field.
#define MAX_NUMBER_FIELD 1e9
#define FIRST_PRINTABLE_BYTE 0x20

static const char *const METHODS[] = {
  "GET",
  "HEAD",
  "POST",
  "PUT",
  "PATCH",
  "DELETE",
  "OPTIONS",
};
static const char *const RESERVED[] = {
  "host",
  "connection",
  "content-length",
  "transfer-encoding",
  "accept-encoding",
};

static int in_list(const char *value, const char *const *list, size_t count, int ignore_case) {
  for (size_t index = 0; index < count; index++) {
    if ((ignore_case ? strcasecmp(value, list[index]) : strcmp(value, list[index])) == 0) {
      return 1;
    }
  }
  return 0;
}

static int is_token(const char *text) {
  if (!*text) {
    return 0;
  }
  for (; *text; text++) {
    if (!isalnum((unsigned char)*text) && !strchr("!#$%&'*+-.^_`|~", *text)) {
      return 0;
    }
  }
  return 1;
}

static int has_control_byte(const char *text) {
  for (; *text; text++) {
    if ((unsigned char)*text < FIRST_PRINTABLE_BYTE && *text != '\t') {
      return 1;
    }
  }
  return 0;
}

static int read_unsigned(const cJSON *root, const char *name, unsigned *out) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(root, name);
  *out = 0;
  if (!item) {
    return 0;
  }
  if (
    !cJSON_IsNumber(item) || item->valuedouble < 0 || item->valuedouble > MAX_NUMBER_FIELD ||
    item->valuedouble != (double)item->valueint
  ) {
    return -1;
  }
  *out = (unsigned)item->valueint;
  return 0;
}

static int read_headers(const cJSON *headers, parsed_request *out) {
  size_t used = 0;
  size_t count = 0;
  const cJSON *header;
  if (!headers) {
    return 0;
  }
  if (!cJSON_IsObject(headers)) {
    return -1;
  }
  cJSON_ArrayForEach(header, headers) {
    const char *name = header->string;
    const char *value = cJSON_GetStringValue(header);
    if (!value || count == REQUEST_MAX_HEADERS || !is_token(name) || has_control_byte(value)) {
      return -1;
    }
    if (in_list(name, RESERVED, sizeof RESERVED / sizeof RESERVED[0], 1)) {
      return -1;
    }
    int written =
      snprintf(out->header_text + used, sizeof out->header_text - used, "%s: %s", name, value);
    if (written < 0 || (size_t)written >= sizeof out->header_text - used) {
      return -1;
    }
    out->headers[count++] = out->header_text + used;
    used += (size_t)written + 1;
  }
  out->headers[count] = NULL;
  return 0;
}

static int read_image(const cJSON *image, parsed_request *out) {
  out->image_pixels = IMAGE_PIXELS_AUTOMATIC;
  if (!image) {
    return 0;
  }
  if (!cJSON_IsObject(image) || read_unsigned(image, "maxSide", &out->image_max_side)) {
    return -1;
  }
  const cJSON *pixels = cJSON_GetObjectItemCaseSensitive(image, "psm");
  if (pixels) {
    if (!cJSON_IsNumber(pixels) || pixels->valuedouble != (double)pixels->valueint) {
      return -1;
    }
    if (pixels->valueint != IMAGE_PIXELS_5650 && pixels->valueint != IMAGE_PIXELS_8888) {
      return -1;
    }
    out->image_pixels = (image_pixels)pixels->valueint;
  }
  out->is_image = 1;
  return 0;
}

static void limit_response(parsed_request *out) {
  unsigned limit = out->is_image ? REQUEST_MAX_IMAGE_BYTES : REQUEST_MAX_RESPONSE_BYTES;
  if (out->is_image && out->max_body_bytes == 0) {
    out->max_body_bytes = REQUEST_DEFAULT_IMAGE_BYTES;
  }
  if (out->max_body_bytes > limit) {
    out->max_body_bytes = limit;
  }
}

// An empty header stops curl from labelling every body as x-www-form-urlencoded.
static void disable_default_content_type(parsed_request *out) {
  static const char prefix[] = "content-type:";
  size_t count = 0;
  for (; out->headers[count]; count++) {
    if (strncasecmp(out->headers[count], prefix, sizeof prefix - 1) == 0) {
      return;
    }
  }
  out->headers[count] = "Content-Type:";
}

int request_parse(const char *text, size_t length, parsed_request *out) {
  memset(out, 0, sizeof *out);
  cJSON *root = cJSON_ParseWithLength(text, length);
  out->json = root;
  if (!cJSON_IsObject(root)) {
    return -1;
  }
  out->method = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "method"));
  out->url = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "url"));
  if (!out->method || !out->url || has_control_byte(out->url)) {
    return -1;
  }
  if (!in_list(out->method, METHODS, sizeof METHODS / sizeof METHODS[0], 0)) {
    return -1;
  }
  if (
    read_unsigned(root, "timeoutMs", &out->timeout_milliseconds) ||
    read_unsigned(root, "maxBytes", &out->max_body_bytes)
  ) {
    return -1;
  }
  const cJSON *product = cJSON_GetObjectItemCaseSensitive(root, "userAgentProduct");
  out->product = cJSON_GetStringValue(product);
  if (product && (!out->product || !*out->product || has_control_byte(out->product))) {
    return -1;
  }
  if (
    read_headers(cJSON_GetObjectItemCaseSensitive(root, "headers"), out) ||
    read_image(cJSON_GetObjectItemCaseSensitive(root, "image"), out)
  ) {
    return -1;
  }
  limit_response(out);
  disable_default_content_type(out);
  return 0;
}

void request_free(parsed_request *request) {
  cJSON_Delete(request->json);
  request->json = NULL;
}

const char *request_host(const char *url, int *length) {
  const char *scheme_end = strstr(url, "://");
  const char *host = scheme_end ? scheme_end + 3 : url;
  const char *end = host + strcspn(host, "/\\?#");
  for (const char *cursor = host; cursor < end; cursor++) {
    if (*cursor == '@') {
      host = cursor + 1;
    }
  }
  *length = (int)(end - host);
  return host;
}
