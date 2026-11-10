#ifndef REQUEST_H
#define REQUEST_H
#include <stddef.h>

#define REQUEST_MAX_FILE_BYTES (16 * 1024)
#define REQUEST_MAX_HEADERS 32
#define REQUEST_MAX_HEADER_BYTES (8 * 1024)
#define REQUEST_MAX_BODY_BYTES (64 * 1024)

typedef struct {
  void *json;
  const char *method;
  const char *url;
  unsigned timeout_milliseconds;
  unsigned max_body_bytes;
  const char *product;
  const char *headers[REQUEST_MAX_HEADERS + 2];
  char header_text[REQUEST_MAX_HEADER_BYTES];
} parsed_request;

int request_parse(const char *text, size_t length, parsed_request *out);

void request_free(parsed_request *request);

const char *request_host(const char *url, int *length);

#endif
