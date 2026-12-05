/* OpenBerry Maps additions to the default mbedTLS 3.6 configuration
 * (MBEDTLS_USER_CONFIG_FILE). TLS 1.3 needs PSA crypto, which is shared by the
 * tile fetcher threads and the TlsNetworkReply worker threads, so enable
 * mbedTLS' own pthread locking. */
#define MBEDTLS_THREADING_C
#define MBEDTLS_THREADING_PTHREAD
