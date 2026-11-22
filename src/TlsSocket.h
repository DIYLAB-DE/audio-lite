#ifndef AUDIO_LITE_TLSSOCKET_H
#define AUDIO_LITE_TLSSOCKET_H

/**
 * @file TlsSocket.h
 * @brief Encrypted esp-tls byte socket.
 */

#include "NetSocket.h"

struct esp_tls;

// ===================================================================
// TlsSocket
// ===================================================================

/**
 * @brief TLS connection through esp-tls.
 * Verifies the server certificate with the framework certificate bundle. No custom CA API or verification bypass is exposed. The handshake blocks within the connection timeout, then the socket becomes nonblocking. available() reports decrypted buffered data.
 * One owning task, no caller synchronization. Provide valid system time for certificate validation.
 */
class TlsSocket : public NetSocket
{
public:
    TlsSocket() = default;

    /**
     * @brief Closes any open connection on destruction.
     */
    ~TlsSocket() override;

    TlsSocket(const TlsSocket &) = delete;
    TlsSocket &operator=(const TlsSocket &) = delete;
    TlsSocket(TlsSocket &&) = delete;
    TlsSocket &operator=(TlsSocket &&) = delete;

    bool connect(const char *host, uint16_t port, uint32_t timeoutMs = 0) override;
    void stop() override;
    bool connected() override;
    int available() override;
    int read() override;
    int read(uint8_t *buf, size_t len) override;
    int print(const char *str) override;
    void setTimeout(uint32_t ms) override;

private:
    esp_tls *m_tls = nullptr;   ///< esp-tls handle, nullptr when disconnected.
    bool m_fatalError = false;  ///< Hard TLS error, causing connected() to return false.
    uint32_t m_timeoutMs = 250; ///< Write timeout in milliseconds.
};

#endif // AUDIO_LITE_TLSSOCKET_H
