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

static char last_error[80];
const char *DSUPDATE_LastError(void) { return last_error[0] ? last_error : NULL; }
#define FAIL(what, code)                                                        \
    do {                                                                        \
        snprintf(last_error, sizeof last_error, "%s (-0x%04X)", what, (unsigned)-(code)); \
        goto out;                                                               \
    } while (0)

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

int dsupdate_https_request(const char *host, const char *path, const char *agent, const char *ctype, const char *post,
                           size_t post_len, char *body, size_t body_len)
{
    int status = 0, ret;
    last_error[0] = 0;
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

    if ((ret = mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, (const unsigned char *)agent, strlen(agent))))
        FAIL("random number generator", ret);
    if ((ret = mbedtls_x509_crt_parse(&ca, (const unsigned char *)DSUPDATE_ROOT_PEM, sizeof DSUPDATE_ROOT_PEM)) < 0)
        FAIL("root certificate", ret);
    if ((ret = mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                           MBEDTLS_SSL_PRESET_DEFAULT)))
        FAIL("TLS settings", ret);
    mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&conf, &ca, NULL);
    mbedtls_ssl_conf_verify(&conf, ignore_dates, NULL);
    mbedtls_ssl_conf_rng(&conf, mbedtls_ctr_drbg_random, &drbg);
    mbedtls_ssl_conf_read_timeout(&conf, TIMEOUT_MS);

    if ((ret = mbedtls_net_connect(&net, host, "443", MBEDTLS_NET_PROTO_TCP))) FAIL("connect", ret);
    if ((ret = mbedtls_ssl_setup(&ssl, &conf)) || (ret = mbedtls_ssl_set_hostname(&ssl, host))) FAIL("TLS setup", ret);
    mbedtls_ssl_set_bio(&ssl, &net, mbedtls_net_send, NULL, mbedtls_net_recv_timeout);
    while ((ret = mbedtls_ssl_handshake(&ssl)) != 0)
        if (ret != MBEDTLS_ERR_SSL_WANT_READ && ret != MBEDTLS_ERR_SSL_WANT_WRITE) FAIL("TLS handshake", ret);

    /* HTTP/1.0: no chunked answer, and the server closes when it is done */
    char req[640];
    int n;
    if (post)
        n = snprintf(req, sizeof req,
                     "POST %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: %s\r\nContent-Type: %s\r\nContent-Length: %u\r\n\r\n", path,
                     host, agent, ctype, (unsigned)post_len);
    else
        n = snprintf(req, sizeof req,
                     "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: %s\r\nAccept: application/vnd.github+json\r\n\r\n", path,
                     host, agent);
    if (n <= 0 || (size_t)n >= sizeof req) goto out;
    for (int sent = 0; sent < n;) {
        ret = mbedtls_ssl_write(&ssl, (const unsigned char *)req + sent, n - sent);
        if (ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
        if (ret <= 0) FAIL("send", ret);
        sent += ret;
    }
    for (size_t sent = 0; post && sent < post_len;) {
        ret = mbedtls_ssl_write(&ssl, (const unsigned char *)post + sent, post_len - sent);
        if (ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
        if (ret <= 0) FAIL("send", ret);
        sent += (size_t)ret;
    }

    /* The release's own fields come first, so the start of the answer is all that is needed. */
    size_t cap = post ? 2048 : 12 * 1024, len = 0;
    buf = malloc(cap + 1);
    if (!buf) FAIL("memory", -1);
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
        snprintf(last_error, sizeof last_error, "no answer (read %u bytes)", (unsigned)len);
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

int dsupdate_https_get(const char *host, const char *path, const char *agent, char *body, size_t body_len)
{
    return dsupdate_https_request(host, path, agent, NULL, NULL, 0, body, body_len);
}
