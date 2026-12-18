#ifndef MBEDTLS_CONFIG_DRYBOX_H
#define MBEDTLS_CONFIG_DRYBOX_H

/**
 * @file mbedtls_config.h
 * @brief Minimalni konfigurace mbedtls 3.6 pro TLS 1.2 klienta (MQTT pres TLS).
 *
 * Broker (Tailscale Funnel) ma ECDSA certifikat od Let's Encrypt:
 *   leaf (P-256) <- YE1 (P-384) <- Root YE (P-384) <- ISRG Root X2
 * Proto je zapnute hlavne ECDHE-ECDSA + AES-GCM a krivky P-256/P-384/X25519.
 * RSA je zapnute jen kvuli nacteni ISRG Root X1 a pro pripad RSA retezu.
 */

#include <limits.h>

/* Entropie z HW generatoru Pica (pico_mbedtls dodava mbedtls_hardware_poll) */
#define MBEDTLS_NO_PLATFORM_ENTROPY
#define MBEDTLS_ENTROPY_HARDWARE_ALT
#define MBEDTLS_ENTROPY_C
#define MBEDTLS_CTR_DRBG_C

#define MBEDTLS_ALLOW_PRIVATE_ACCESS
/* lwIP altcp_tls pracuje s casem session (time() z Pico SDK, cas od startu) */
#define MBEDTLS_HAVE_TIME
#define MBEDTLS_PLATFORM_MS_TIME_ALT   /* mbedtls_ms_time() je v main.c */
#define MBEDTLS_PLATFORM_C

/* TLS 1.2 klient */
#define MBEDTLS_SSL_TLS_C
#define MBEDTLS_SSL_CLI_C
#define MBEDTLS_SSL_PROTO_TLS1_2
#define MBEDTLS_SSL_SERVER_NAME_INDICATION   /* SNI - Funnel podle nej smeruje spojeni */
#define MBEDTLS_SSL_EXTENDED_MASTER_SECRET
#define MBEDTLS_SSL_OUT_CONTENT_LEN          2048  /* odchozi zpravy jsou male */
/* MBEDTLS_SSL_IN_CONTENT_LEN zustava 16384 - server muze poslat cely TLS zaznam */

/* Vymena klicu */
#define MBEDTLS_KEY_EXCHANGE_ECDHE_ECDSA_ENABLED
#define MBEDTLS_KEY_EXCHANGE_ECDHE_RSA_ENABLED

/* Sifry */
#define MBEDTLS_CIPHER_C
#define MBEDTLS_AES_C
#define MBEDTLS_AES_FEWER_TABLES
#define MBEDTLS_GCM_C

/* Hashe */
#define MBEDTLS_MD_C
#define MBEDTLS_SHA224_C
#define MBEDTLS_SHA256_C
#define MBEDTLS_SHA256_SMALLER
#define MBEDTLS_SHA384_C
#define MBEDTLS_SHA512_C

/* Asymetricka kryptografie */
#define MBEDTLS_BIGNUM_C
#define MBEDTLS_ECP_C
#define MBEDTLS_ECP_NIST_OPTIM
#define MBEDTLS_ECP_DP_SECP256R1_ENABLED
#define MBEDTLS_ECP_DP_SECP384R1_ENABLED
#define MBEDTLS_ECP_DP_CURVE25519_ENABLED
#define MBEDTLS_ECDH_C
#define MBEDTLS_ECDSA_C
#define MBEDTLS_RSA_C
#define MBEDTLS_PKCS1_V15
#define MBEDTLS_PKCS1_V21

/* Certifikaty (X.509, PEM) */
#define MBEDTLS_ASN1_PARSE_C
#define MBEDTLS_ASN1_WRITE_C
#define MBEDTLS_OID_C
#define MBEDTLS_PK_C
#define MBEDTLS_PK_PARSE_C
#define MBEDTLS_X509_USE_C
#define MBEDTLS_X509_CRT_PARSE_C
#define MBEDTLS_PEM_PARSE_C
#define MBEDTLS_BASE64_C

/* Pozn.: MBEDTLS_HAVE_TIME_DATE neni zapnute - Pico nema hodiny realneho casu,
 * takze se nekontroluje platnost certifikatu v case (podpis a jmeno ano). */

#endif /* MBEDTLS_CONFIG_DRYBOX_H */
