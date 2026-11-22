#include "TlsSocket.h"

#include <esp_crt_bundle.h>
#include <esp_tls.h>
#include <mbedtls/ssl.h>

#include <lwip/sockets.h>

#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <cstring>
#include <fcntl.h>

#if AUDIO_LITE_TIMING
#include <esp_heap_caps.h>
#include <esp_memory_utils.h>
#include <cstdio>
#endif

namespace {
    const char *TAG = "audio-lite";

    constexpr uint32_t CONNECT_TIMEOUT_MS = 8000; ///< Combined timeout for name resolution, TCP setup and TLS handshake.
    constexpr uint32_t US_PER_MS = 1000;          ///< Microseconds per millisecond.
    constexpr TickType_t SEND_RETRY_DELAY = 1;    ///< Delay in ticks between send retries when the buffer is full.
}

// ===================================================================
// Connection setup and teardown.
// ===================================================================

/**
 * @brief Closes an open connection on destruction.
 */
TlsSocket::~TlsSocket()
{
    stop();
}

/**
 * @brief Establishes TLS and verifies the server certificate against the built-in bundle.
 */
bool TlsSocket::connect(const char *host, uint16_t port, uint32_t timeoutMs)
{
    if (!host || host[0] == '\0')
    {
        ESP_LOGE(TAG, "connect ohne Hostnamen");
        return false;
    }

    stop();

    // Use a separate connection timeout, not m_timeoutMs. setTimeout() configures the
    // read/write timeout. A complete handshake may take more than a second
    // depending on the server, so it needs its own timeout.
    const uint32_t effectiveTimeout = (timeoutMs > 0) ? timeoutMs : CONNECT_TIMEOUT_MS;

    m_tls = esp_tls_init();
    if (!m_tls)
    {
        ESP_LOGE(TAG, "esp_tls_init fehlgeschlagen, kein Speicher");
        return false;
    }

    esp_tls_cfg_t cfg = {};
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.timeout_ms = static_cast<int>(effectiveTimeout);

    const int rc = esp_tls_conn_new_sync(host, static_cast<int>(strlen(host)), port, &cfg, m_tls);
    if (rc != 1)
    {
        int tlsCode = 0;
        int certFlags = 0;
        esp_tls_error_handle_t errHandle = nullptr;
        if (esp_tls_get_error_handle(m_tls, &errHandle) == ESP_OK && errHandle)
            esp_tls_get_and_clear_last_error(errHandle, &tlsCode, &certFlags);
        ESP_LOGE(TAG, "TLS-Aufbau zu %s:%u fehlgeschlagen, mbedtls -0x%04x, Zertifikatsflags 0x%x", host, static_cast<unsigned>(port), static_cast<unsigned>(-tlsCode), static_cast<unsigned>(certFlags));
        stop();
        return false;
    }

#if AUDIO_LITE_TIMING
    // Once per handshake. SDK record buffers retain their original heap blocks.
    // Reported allocation sizes include allocator rounding.
    // ESP_LOGI is disabled in the framework, so print directly as elsewhere in the library.
    if (auto *ssl = static_cast<mbedtls_ssl_context *>(esp_tls_get_ssl_context(m_tls)))
    {
        const auto memoryClass = [](const void *buffer)
        {
            return !buffer ? "NULL" : esp_ptr_internal(buffer) ? "intern" : esp_ptr_external_ram(buffer) ? "PSRAM" : "unbekannt";
        };
        auto *in = ssl->MBEDTLS_PRIVATE(in_buf);
        auto *out = ssl->MBEDTLS_PRIVATE(out_buf);
        const char *version = mbedtls_ssl_get_version(ssl);
        const char *cipher = mbedtls_ssl_get_ciphersuite(ssl);
        constexpr uint32_t InternalCaps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
        const size_t internalFree = heap_caps_get_free_size(InternalCaps);
        const size_t internalLargest = heap_caps_get_largest_free_block(InternalCaps);
        std::printf("TLS-Puffer IN=%s/%u OUT=%s/%u Version=%s Cipher=%s InternFrei=%u InternBlock=%u\n",
                    memoryClass(in), static_cast<unsigned>(in ? heap_caps_get_allocated_size(in) : 0),
                    memoryClass(out), static_cast<unsigned>(out ? heap_caps_get_allocated_size(out) : 0),
                    version ? version : "unbekannt", cipher ? cipher : "unbekannt",
                    static_cast<unsigned>(internalFree), static_cast<unsigned>(internalLargest));
    }
#endif

    // Switch the descriptor to nonblocking mode. read() and available() return
    // immediately when no data is present, allowing callers to use their own
    // retry handling.
    int fd = -1;
    if (esp_tls_get_conn_sockfd(m_tls, &fd) != ESP_OK || fd < 0)
    {
        ESP_LOGE(TAG, "TLS-Socket-Deskriptor nicht abfragbar");
        stop();
        return false;
    }
    const int flags = lwip_fcntl(fd, F_GETFL, 0);
    lwip_fcntl(fd, F_SETFL, flags | O_NONBLOCK);

    ESP_LOGI(TAG, "TLS-Verbindung mit %s:%u steht", host, static_cast<unsigned>(port));
    return true;
}

/**
 * @brief Closes the connection and releases its TLS context.
 */
void TlsSocket::stop()
{
    if (!m_tls)
        return;

    esp_tls_conn_destroy(m_tls);
    m_tls = nullptr;
    m_fatalError = false;
}

// ===================================================================
// State.
// ===================================================================

/**
 * @brief Checks whether the TLS connection remains usable.
 */
bool TlsSocket::connected()
{
    // Consider the connection open until a hard error occurs. After a peer
    // close_notify, retain the connected state so remaining buffered data
    // can still be obtained through available() and read().
    return m_tls != nullptr && !m_fatalError;
}

/**
 * @brief Returns decrypted bytes immediately available to read.
 */
int TlsSocket::available()
{
    if (!m_tls)
        return 0;

    auto *ssl = static_cast<mbedtls_ssl_context *>(esp_tls_get_ssl_context(m_tls));
    if (!ssl)
        return 0;

    // mbedtls_ssl_get_bytes_avail() counts only already decrypted buffered bytes.
    // The preceding zero-length read fetches a pending record from the kernel
    // and decrypts it without consuming application data. Otherwise available()
    // could stay zero indefinitely and prevent callers from reading pending input.
    unsigned char dummy = 0;
    const int rc = mbedtls_ssl_read(ssl, &dummy, 0);
    if (rc < 0 && rc != MBEDTLS_ERR_SSL_WANT_READ && rc != MBEDTLS_ERR_SSL_WANT_WRITE && rc != MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY)
    {
        if (!m_fatalError)
            ESP_LOGE(TAG, "TLS-Lesefehler, mbedtls -0x%04x", static_cast<unsigned>(-rc));
        m_fatalError = true;
        return 0;
    }

    return static_cast<int>(mbedtls_ssl_get_bytes_avail(ssl));
}

// ===================================================================
// Reading and writing.
// ===================================================================

/**
 * @brief Reads one byte.
 */
int TlsSocket::read()
{
    uint8_t b = 0;
    const int rc = read(&b, 1);
    if (rc != 1)
        return -1;

    return static_cast<int>(b);
}

/**
 * @brief Reads at most len bytes from the decrypted stream.
 */
int TlsSocket::read(uint8_t *buf, size_t len)
{
    if (!m_tls || !buf || len == 0)
        return 0;

    const ssize_t rc = esp_tls_conn_read(m_tls, buf, len);
    if (rc > 0)
        return static_cast<int>(rc);

    // Zero means the peer closed cleanly, and close_notify conveys the TLS equivalent.
    // All application data has been delivered at that point.
    // WANT_READ/WANT_WRITE means no complete record is ready to decrypt yet.
    // Report each of these as no data without waiting.
    if (rc == 0 || rc == ESP_TLS_ERR_SSL_WANT_READ || rc == ESP_TLS_ERR_SSL_WANT_WRITE || rc == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY)
        return 0;

    if (!m_fatalError)
        ESP_LOGE(TAG, "TLS-Lesefehler, mbedtls -0x%04x", static_cast<unsigned>(-rc));
    m_fatalError = true;
    return -1;
}

/**
 * @brief Sends a complete string through TLS.
 */
int TlsSocket::print(const char *str)
{
    if (!m_tls || !str)
        return -1;

    const size_t total = strlen(str);
    size_t sent = 0;
    const int64_t deadline = esp_timer_get_time() + static_cast<int64_t>(m_timeoutMs) * US_PER_MS;

    while (sent < total)
    {
        const ssize_t rc = esp_tls_conn_write(m_tls, str + sent, total - sent);
        if (rc > 0)
        {
            sent += static_cast<size_t>(rc);
            continue;
        }

        // A full send buffer returns WANT_WRITE on the nonblocking socket.
        // Retry the remaining bytes within the timeout.
        if (rc == 0 || rc == ESP_TLS_ERR_SSL_WANT_READ || rc == ESP_TLS_ERR_SSL_WANT_WRITE)
        {
            if (esp_timer_get_time() >= deadline)
            {
                ESP_LOGE(TAG, "Zeitgrenze beim Senden nach %u von %u Bytes", static_cast<unsigned>(sent), static_cast<unsigned>(total));
                return -1;
            }
            vTaskDelay(SEND_RETRY_DELAY);
            continue;
        }

        if (!m_fatalError)
            ESP_LOGE(TAG, "TLS-Sendefehler, mbedtls -0x%04x", static_cast<unsigned>(-rc));
        m_fatalError = true;
        return -1;
    }

    return static_cast<int>(sent);
}

// ===================================================================
// Configuration.
// ===================================================================

/**
 * @brief Sets the write timeout.
 */
void TlsSocket::setTimeout(uint32_t ms)
{
    m_timeoutMs = ms;
}
