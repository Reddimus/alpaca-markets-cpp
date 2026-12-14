#pragma once

// Sets ALPACA_LWS_TLS_IS_OPENSSL to 1 when libwebsockets was compiled against
// OpenSSL and 0 otherwise. Include <libwebsockets.h> before this header.

#undef ALPACA_LWS_TLS_IS_OPENSSL
#if defined(LWS_WITH_TLS) && !defined(LWS_WITH_MBEDTLS) && !defined(LWS_WITH_POLARSSL) &&                              \
    !defined(LWS_WITH_BORINGSSL) && !defined(LWS_WITH_AWSLC) && !defined(LWS_WITH_WOLFSSL) && !defined(USE_WOLFSSL) && \
    !defined(USE_OLD_CYASSL) && !defined(LWS_WITH_BEARSSL) && !defined(LWS_WITH_SCHANNEL) &&                           \
    !defined(LWS_WITH_GNUTLS) && !defined(LWS_WITH_OPENHITLS)
#define ALPACA_LWS_TLS_IS_OPENSSL 1
#else
#define ALPACA_LWS_TLS_IS_OPENSSL 0
#endif
