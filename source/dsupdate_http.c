/* One HTTPS GET with DSWiFi sockets and Mbed TLS (BlocksDS), over Mbed TLS's own socket helpers the way
 * BlocksDS's get_website_ssl example does. The app has to have brought the Wi-Fi up. */
#include "dsupdate_internal.h"
#include "dsupdate_certs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>

#define TIMEOUT_MS 20000

/* Console clocks are often wrong, so a certificate that "expired" or "is not yet valid" is let through; the
 * chain, the signature and the host name are still checked. */
static int ignore_dates(void *p, mbedtls_x509_crt *crt, int depth, uint32_t *flags)
{
    (void)p;
    (void)crt;
    (void)depth;
    *flags &= ~(uint32_t)(MBEDTLS_X509_BADCERT_EXPIRED | MBEDTLS_X509_BADCERT_FUTURE);
    return 0;
}

int dsupdate_https_get(const char *host, const char *path, const char *agent, char *body, size_t body_len)
{
    int status = 0, ret;
    mbedtls_net_context net;
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config conf;
    mbedtls_x509_crt ca;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context drbg;
    char *buf = NULL;

    mbedtls_net_init(&net);
    mbedtls_ssl_init(&ssl);
    mbedtls_ssl_config_init(&conf);
    mbedtls_x509_crt_init(&ca);
    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&drbg);

    if (mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, (const unsigned char *)agent, strlen(agent))) goto out;
    if (mbedtls_x509_crt_parse(&ca, (const unsigned char *)DSUPDATE_ROOT_PEM, sizeof DSUPDATE_ROOT_PEM) < 0) goto out;
    if (mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                    MBEDTLS_SSL_PRESET_DEFAULT))
        goto out;
    mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&conf, &ca, NULL);
    mbedtls_ssl_conf_verify(&conf, ignore_dates, NULL);
    mbedtls_ssl_conf_rng(&conf, mbedtls_ctr_drbg_random, &drbg);
    mbedtls_ssl_conf_read_timeout(&conf, TIMEOUT_MS);

    if (mbedtls_net_connect(&net, host, "443", MBEDTLS_NET_PROTO_TCP)) goto out;
    if (mbedtls_ssl_setup(&ssl, &conf) || mbedtls_ssl_set_hostname(&ssl, host)) goto out;
    mbedtls_ssl_set_bio(&ssl, &net, mbedtls_net_send, NULL, mbedtls_net_recv_timeout);
    while ((ret = mbedtls_ssl_handshake(&ssl)) != 0)
        if (ret != MBEDTLS_ERR_SSL_WANT_READ && ret != MBEDTLS_ERR_SSL_WANT_WRITE) goto out;

    /* HTTP/1.0: no chunked answer, and the server closes when it is done */
    char req[320];
    int n = snprintf(req, sizeof req,
                     "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: %s\r\nAccept: application/vnd.github+json\r\n\r\n", path,
                     host, agent);
    if (n <= 0 || (size_t)n >= sizeof req) goto out;
    for (int sent = 0; sent < n;) {
        ret = mbedtls_ssl_write(&ssl, (const unsigned char *)req + sent, n - sent);
        if (ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
        if (ret <= 0) goto out;
        sent += ret;
    }

    /* The release's own fields come first, so the start of the answer is all that is needed. */
    size_t cap = 12 * 1024, len = 0;
    buf = malloc(cap + 1);
    if (!buf) goto out;
    while (len < cap) {
        ret = mbedtls_ssl_read(&ssl, (unsigned char *)buf + len, cap - len);
        if (ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
        if (ret <= 0) break; /* closed (or timed out): use what came */
        len += ret;
    }
    buf[len] = 0;
    status = dsupdate_http_status(buf);
    const char *b = dsupdate_http_body(buf);
    if (status && b) {
        snprintf(body, body_len, "%s", b);
    } else {
        status = 0;
    }
    mbedtls_ssl_close_notify(&ssl);

out:
    free(buf);
    mbedtls_ssl_free(&ssl);
    mbedtls_net_free(&net);
    mbedtls_ssl_config_free(&conf);
    mbedtls_x509_crt_free(&ca);
    mbedtls_ctr_drbg_free(&drbg);
    mbedtls_entropy_free(&entropy);
    return status;
}
