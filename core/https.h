#ifndef HTTPS_H
#define HTTPS_H
#include <stddef.h>

#define HTTP_FIRST_SUCCESS_STATUS 200
#define HTTP_FIRST_REDIRECT_STATUS 300
#define HTTP_FIRST_CLIENT_ERROR_STATUS 400

typedef enum {
  HTTPS_OK = 0,
  HTTPS_ERROR_UNAVAILABLE,
  HTTPS_ERROR_INVALID_REQUEST,
  HTTPS_ERROR_DNS,
  HTTPS_ERROR_CONNECT,
  HTTPS_ERROR_TLS,
  HTTPS_ERROR_TIMEOUT,
  HTTPS_ERROR_REDIRECT,
  HTTPS_ERROR_RESPONSE_TOO_LARGE,
  HTTPS_ERROR_PROTOCOL,
  HTTPS_ERROR_OTHER,
} https_error;

typedef int (*https_sink)(void *context, const unsigned char *bytes, size_t length);

typedef struct {
  const char *method;
  const char *url;
  const char *const *headers;
  const unsigned char *body;
  size_t body_length;
  unsigned max_body_bytes;
  unsigned timeout_milliseconds;
  const char *product;
  https_sink on_body;
  void *context;
} https_request;

typedef struct {
  https_error error;
  int curl_code;
  const char *tls_version;
  unsigned handshake_milliseconds;
  unsigned total_milliseconds;
  unsigned redirects;
  int status;
  unsigned body_bytes;
  const char *head;
  size_t head_length;
} https_response;

int https_init(void);

void https_shutdown(void);

https_error https_fetch(const https_request *request, https_response *response);

const char *https_error_name(https_error error);

#endif
