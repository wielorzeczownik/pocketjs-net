// The PSP has no getrandom(), /dev/urandom or clock_gettime().
#define MBEDTLS_NO_PLATFORM_ENTROPY
#define MBEDTLS_ENTROPY_HARDWARE_ALT

#define MBEDTLS_PLATFORM_MS_TIME_ALT

#undef MBEDTLS_NET_C
#undef MBEDTLS_TIMING_C

// Keys are ephemeral, so the persistent PSA store is not needed.
#undef MBEDTLS_PSA_CRYPTO_STORAGE_C
#undef MBEDTLS_PSA_ITS_FILE_C
