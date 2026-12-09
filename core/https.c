#include "https.h"

#include "device.h"
#include "device_info.h"
#include "hardware_random.h"
#include "log.h"

#include <curl/curl.h>
#include <mbedtls/ssl.h>
#include <mbedtls/version.h>
#include <psa/crypto.h>
#include <pspkernel.h>
#include <pspnet_inet.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>

#define DEFAULT_RESPONSE_BYTES (128 * 1024)
#define MAX_RESPONSE_BYTES (1024 * 1024)
#define DEFAULT_TIMEOUT_MILLISECONDS 30000
#define MAX_TIMEOUT_MILLISECONDS 120000
#define MAX_REDIRECTS 3L
#define HTTPS_SCHEME "https://"
#define MICROSECONDS_PER_MILLISECOND 1000
#define USER_AGENT_BYTES 256
#define STATUS_LINE_PREFIX "HTTP/"
// Above the 8 KiB of the PocketJS contract because Google sends more than that.
#define MAX_RESPONSE_HEAD_BYTES (16 * 1024)

extern const unsigned char root_certificates_pem[];
extern const unsigned int root_certificates_size;

static CURL *curl;
static char user_agent[USER_AGENT_BYTES];
static int model;
static unsigned firmware;
static char head_buffer[MAX_RESPONSE_HEAD_BYTES];
static char error_text[CURL_ERROR_SIZE];

typedef struct {
  const https_request *request;
  https_response *response;
  unsigned max_body;
  int over_limit;
} transfer;

int https_init(void) {
  log_line("rng=%s\n", hardware_random_source());
  psa_status_t status = psa_crypto_init();
  log_line("psa_crypto_init=%d\n", (int)status);
  if (status != PSA_SUCCESS) {
    return -1;
  }

  CURLcode result = curl_global_init(CURL_GLOBAL_DEFAULT);
  log_line("curl %s global_init=%d\n", curl_version(), result);
  if (result != CURLE_OK) {
    return -1;
  }
  curl = curl_easy_init();
  if (!curl) {
    return -1;
  }

  firmware = (unsigned)sceKernelDevkitVersion();
  model = device_model();
  device_user_agent(NULL, model, firmware, MBEDTLS_VERSION_STRING, user_agent, sizeof user_agent);
  log_line("model=%d firmware=%08x user-agent: %s\n", model, firmware, user_agent);

  // PPSSPP rejects socket number 0, so use it up here to keep it away from curl.
  sceNetInetSocket(AF_INET, SOCK_STREAM, 0);
  return 0;
}

void https_shutdown(void) {
  curl_easy_cleanup(curl);
  curl = NULL;
  curl_global_cleanup();
}

const char *https_error_name(https_error error) {
  static const char *const names[] = {
    "ok",
    "unavailable",
    "invalid_request",
    "dns",
    "connect",
    "tls",
    "timeout",
    "redirect",
    "response_too_large",
    "protocol",
    "other",
  };
  return (unsigned)error < sizeof names / sizeof names[0] ? names[error] : "other";
}

static size_t on_body(char *bytes, size_t size, size_t count, void *context) {
  transfer *exchange = context;
  size_t length = size * count;
  if (length > exchange->max_body - exchange->response->body_bytes) {
    exchange->over_limit = 1;
    return 0;
  }
  if (
    exchange->request->on_body &&
    exchange->request->on_body(exchange->request->context, (const unsigned char *)bytes, length)
  ) {
    return 0;
  }
  exchange->response->body_bytes += (unsigned)length;
  return length;
}

// The version cannot be read after the connection closes, so take it at the first header.
static void remember_tls_version(https_response *response) {
  struct curl_tlssessioninfo *tls = NULL;
  if (
    response->tls_version || curl_easy_getinfo(curl, CURLINFO_TLS_SSL_PTR, &tls) != CURLE_OK || !tls
  ) {
    return;
  }
  if (tls->backend == CURLSSLBACKEND_MBEDTLS && tls->internals) {
    response->tls_version = mbedtls_ssl_get_version(tls->internals);
  }
}

static size_t on_header(char *bytes, size_t size, size_t count, void *context) {
  transfer *exchange = context;
  size_t length = size * count;
  remember_tls_version(exchange->response);
  if (
    length >= sizeof STATUS_LINE_PREFIX - 1 &&
    memcmp(bytes, STATUS_LINE_PREFIX, sizeof STATUS_LINE_PREFIX - 1) == 0
  ) {
    exchange->response->head_length = 0;
  }
  if (length > sizeof head_buffer - exchange->response->head_length) {
    return 0;
  }
  memcpy(head_buffer + exchange->response->head_length, bytes, length);
  exchange->response->head_length += length;
  return length;
}

static https_error map_error(CURLcode result, const transfer *exchange) {
  switch (result) {
  case CURLE_OK:
    return HTTPS_OK;
  case CURLE_WRITE_ERROR:
    return exchange->over_limit ? HTTPS_ERROR_RESPONSE_TOO_LARGE : HTTPS_ERROR_OTHER;
  case CURLE_FILESIZE_EXCEEDED:
    return HTTPS_ERROR_RESPONSE_TOO_LARGE;
  case CURLE_UNSUPPORTED_PROTOCOL:
    return exchange->response->status >= HTTP_FIRST_REDIRECT_STATUS &&
               exchange->response->status < HTTP_FIRST_CLIENT_ERROR_STATUS
             ? HTTPS_ERROR_REDIRECT
             : HTTPS_ERROR_INVALID_REQUEST;
  case CURLE_URL_MALFORMAT:
    return HTTPS_ERROR_INVALID_REQUEST;
  case CURLE_COULDNT_RESOLVE_HOST:
    return HTTPS_ERROR_DNS;
  case CURLE_COULDNT_CONNECT:
    return HTTPS_ERROR_CONNECT;
  case CURLE_OPERATION_TIMEDOUT:
    return HTTPS_ERROR_TIMEOUT;
  case CURLE_TOO_MANY_REDIRECTS:
    return HTTPS_ERROR_REDIRECT;
  case CURLE_PEER_FAILED_VERIFICATION:
  case CURLE_SSL_CONNECT_ERROR:
  case CURLE_SSL_CERTPROBLEM:
  case CURLE_SSL_CIPHER:
  case CURLE_SSL_CACERT_BADFILE:
    return HTTPS_ERROR_TLS;
  case CURLE_PARTIAL_FILE:
  case CURLE_RECV_ERROR:
  case CURLE_GOT_NOTHING:
  case CURLE_WEIRD_SERVER_REPLY:
  case CURLE_BAD_CONTENT_ENCODING:
    return HTTPS_ERROR_PROTOCOL;
  default:
    return HTTPS_ERROR_OTHER;
  }
}

static struct curl_slist *configure(
  const https_request *request,
  const char *method,
  transfer *exchange,
  unsigned timeout_milliseconds,
  int *is_configured
) {
  struct curl_blob roots = {
    .data = (void *)root_certificates_pem,
    .len = root_certificates_size,
    .flags = CURL_BLOB_NOCOPY,
  };
  struct curl_slist *headers = NULL;
  // A page fetched over HTTPS must not be able to send the client back to plain HTTP.
  const char *redirect_protocols =
    strncasecmp(request->url, HTTPS_SCHEME, sizeof HTTPS_SCHEME - 1) == 0 ? "https" : "http,https";
  *is_configured = 0;
  for (const char *const *line = request->headers; line && *line; line++) {
    struct curl_slist *next = curl_slist_append(headers, *line);
    if (!next) {
      curl_slist_free_all(headers);
      return NULL;
    }
    headers = next;
  }
  device_user_agent(
    request->product,
    model,
    firmware,
    MBEDTLS_VERSION_STRING,
    user_agent,
    sizeof user_agent
  );
  curl_easy_reset(curl);
  int failed = curl_easy_setopt(curl, CURLOPT_URL, request->url) ||
               curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "http,https") ||
               curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, redirect_protocols) ||
               // Like fetch: 301, 302 and 303 continue as GET, 307 and 308 repeat the method.
               curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, CURLFOLLOW_OBEYCODE) ||
               curl_easy_setopt(curl, CURLOPT_MAXREDIRS, MAX_REDIRECTS) ||
               curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, (long)timeout_milliseconds) ||
               curl_easy_setopt(curl, CURLOPT_SSLVERSION, (long)CURL_SSLVERSION_TLSv1_2) ||
               curl_easy_setopt(curl, CURLOPT_CAINFO_BLOB, &roots) ||
               curl_easy_setopt(curl, CURLOPT_USERAGENT, user_agent) ||
               curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "") ||
               curl_easy_setopt(curl, CURLOPT_MAXFILESIZE_LARGE, (curl_off_t)exchange->max_body) ||
               curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers) ||
               curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, on_body) ||
               curl_easy_setopt(curl, CURLOPT_WRITEDATA, exchange) ||
               curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, on_header) ||
               curl_easy_setopt(curl, CURLOPT_HEADERDATA, exchange) ||
               curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, error_text) ||
               curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
  if (!failed && strcmp(method, "HEAD") == 0) {
    failed = curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
  } else if (!failed && strcmp(method, "GET") != 0) {
    failed = curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method);
  }
  if (
    !failed && (request->body_length || strcmp(method, "POST") == 0 || strcmp(method, "PUT") == 0 ||
                strcmp(method, "PATCH") == 0)
  ) {
    failed =
      curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)request->body_length) ||
      curl_easy_setopt(
        curl,
        CURLOPT_POSTFIELDS,
        request->body_length ? (const char *)request->body : ""
      ) ||
      curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method);
  }
  *is_configured = !failed;
  return headers;
}

static void read_info(https_response *response) {
  long status = 0;
  long redirects = 0;
  curl_off_t handshake_microseconds = 0;
  curl_off_t total_microseconds = 0;
  curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
  curl_easy_getinfo(curl, CURLINFO_REDIRECT_COUNT, &redirects);
  curl_easy_getinfo(curl, CURLINFO_APPCONNECT_TIME_T, &handshake_microseconds);
  curl_easy_getinfo(curl, CURLINFO_TOTAL_TIME_T, &total_microseconds);
  response->status = (int)status;
  response->redirects = (unsigned)redirects;
  response->handshake_milliseconds =
    (unsigned)(handshake_microseconds / MICROSECONDS_PER_MILLISECOND);
  response->total_milliseconds = (unsigned)(total_microseconds / MICROSECONDS_PER_MILLISECOND);
}

https_error https_fetch(const https_request *request, https_response *response) {
  memset(response, 0, sizeof *response);
  response->head = head_buffer;
  unsigned timeout_milliseconds =
    request->timeout_milliseconds ? request->timeout_milliseconds : DEFAULT_TIMEOUT_MILLISECONDS;
  if (timeout_milliseconds > MAX_TIMEOUT_MILLISECONDS) {
    timeout_milliseconds = MAX_TIMEOUT_MILLISECONDS;
  }
  unsigned max_body = request->max_body_bytes ? request->max_body_bytes : DEFAULT_RESPONSE_BYTES;
  if (max_body > MAX_RESPONSE_BYTES) {
    max_body = MAX_RESPONSE_BYTES;
  }
  transfer exchange = {request, response, max_body, 0};
  const char *method = request->method ? request->method : "GET";

  int is_configured;
  struct curl_slist *headers =
    configure(request, method, &exchange, timeout_milliseconds, &is_configured);
  if (!is_configured) {
    curl_slist_free_all(headers);
    response->error = HTTPS_ERROR_INVALID_REQUEST;
    return response->error;
  }
  error_text[0] = 0;
  CURLcode result = curl_easy_perform(curl);
  curl_slist_free_all(headers);
  read_info(response);
  response->curl_code = result;
  response->error = map_error(result, &exchange);
  if (result != CURLE_OK) {
    log_line("curl: %s\n", error_text[0] ? error_text : curl_easy_strerror(result));
  }
  return response->error;
}
