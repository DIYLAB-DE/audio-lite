#include "TcpSocket.h"

#include <lwip/netdb.h>
#include <lwip/sockets.h>

#include <esp_log.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>

namespace {
    const char *TAG = "audio-lite";

    constexpr int SOCKET_INVALID = -1;        ///< Sentinel for no open descriptor.
    constexpr size_t PORT_STR_LEN = 8;        ///< Text buffer for the port during name resolution.
    constexpr uint32_t MS_PER_SECOND = 1000;  ///< Milliseconds per second.
    constexpr uint32_t US_PER_MS = 1000;      ///< Microseconds per millisecond.
    constexpr uint32_t CONNECT_TIMEOUT_MS = 3000; ///< Connection timeout matching the Arduino default.
    constexpr size_t RECV_CHUNK_MAX = 1436;   ///< Maximum recv size, one Arduino-sized TCP segment.
}

// ===================================================================
// Connection setup and teardown.
// ===================================================================

/**
 * @brief Closes an open connection on destruction.
 */
TcpSocket::~TcpSocket()
{
    stop();
}

/**
 * @brief Applies timeouts and TCP_NODELAY to the open descriptor.
 */
bool TcpSocket::applySocketOptions()
{
    if (m_fd == SOCKET_INVALID)
        return false;

    struct timeval tv;
    tv.tv_sec = m_timeoutMs / MS_PER_SECOND;
    tv.tv_usec = (m_timeoutMs % MS_PER_SECOND) * US_PER_MS;

    if (lwip_setsockopt(m_fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) < 0)
    {
        ESP_LOGE(TAG, "SO_RCVTIMEO fehlgeschlagen, errno %d", errno);
        return false;
    }

    if (lwip_setsockopt(m_fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv)) < 0)
    {
        ESP_LOGE(TAG, "SO_SNDTIMEO fehlgeschlagen, errno %d", errno);
        return false;
    }

    // Without TCP_NODELAY, the stack may buffer short request headers for up to 200 ms.
    int flag = 1;
    if (lwip_setsockopt(m_fd, IPPROTO_TCP, TCP_NODELAY, &flag, sizeof(flag)) < 0)
        ESP_LOGW(TAG, "TCP_NODELAY fehlgeschlagen, errno %d", errno);

    return true;
}

/**
 * @brief Resolves a hostname and connects with a timeout.
 */
bool TcpSocket::connect(const char *host, uint16_t port, uint32_t timeoutMs)
{
    if (!host || host[0] == '\0')
    {
        ESP_LOGE(TAG, "connect ohne Hostnamen");
        return false;
    }

    stop();

    // Use a separate connection timeout, not m_timeoutMs. setTimeout() configures the
    // read/write timeout (330 ms), whereas Arduino connect() uses a separate 3000 ms window.
    // A TCP handshake to a redirect target often needs more than 330 ms.
    const uint32_t effectiveTimeout = (timeoutMs > 0) ? timeoutMs : CONNECT_TIMEOUT_MS;

    char portStr[PORT_STR_LEN];
    const int written = snprintf(portStr, sizeof(portStr), "%u", static_cast<unsigned>(port));
    if (written < 0 || static_cast<size_t>(written) >= sizeof(portStr))
    {
        ESP_LOGE(TAG, "Port %u nicht darstellbar", static_cast<unsigned>(port));
        return false;
    }

    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    struct addrinfo *res = nullptr;
    if (lwip_getaddrinfo(host, portStr, &hints, &res) != 0 || !res)
    {
        ESP_LOGE(TAG, "Namensauflösung fehlgeschlagen: %s", host);
        return false;
    }

    m_fd = lwip_socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (m_fd == SOCKET_INVALID)
    {
        ESP_LOGE(TAG, "socket() fehlgeschlagen, errno %d", errno);
        lwip_freeaddrinfo(res);
        return false;
    }

    // Connect nonblocking so select() can enforce the timeout.
    const int savedFlags = lwip_fcntl(m_fd, F_GETFL, 0);
    lwip_fcntl(m_fd, F_SETFL, savedFlags | O_NONBLOCK);

    int rc = lwip_connect(m_fd, res->ai_addr, res->ai_addrlen);
    lwip_freeaddrinfo(res);

    if (rc < 0 && errno != EINPROGRESS)
    {
        ESP_LOGE(TAG, "connect(%s:%u) fehlgeschlagen, errno %d", host, static_cast<unsigned>(port), errno);
        stop();
        return false;
    }

    if (rc < 0)
    {
        fd_set writeSet;
        FD_ZERO(&writeSet);
        FD_SET(m_fd, &writeSet);

        struct timeval tv;
        tv.tv_sec = effectiveTimeout / MS_PER_SECOND;
        tv.tv_usec = (effectiveTimeout % MS_PER_SECOND) * US_PER_MS;

        rc = lwip_select(m_fd + 1, nullptr, &writeSet, nullptr, &tv);
        if (rc <= 0)
        {
            ESP_LOGE(TAG, "Zeitgrenze beim Verbinden mit %s:%u nach %u ms", host, static_cast<unsigned>(port), static_cast<unsigned>(effectiveTimeout));
            stop();
            return false;
        }

        int soError = 0;
        socklen_t soErrorLen = sizeof(soError);
        if (lwip_getsockopt(m_fd, SOL_SOCKET, SO_ERROR, &soError, &soErrorLen) < 0 || soError != 0)
        {
            ESP_LOGE(TAG, "Verbindung zu %s:%u abgewiesen, SO_ERROR %d", host, static_cast<unsigned>(port), soError);
            stop();
            return false;
        }
    }

    // Restore blocking mode. SO_RCVTIMEO and SO_SNDTIMEO bound subsequent operations.
    lwip_fcntl(m_fd, F_SETFL, savedFlags);

    if (!applySocketOptions())
    {
        stop();
        return false;
    }

    ESP_LOGI(TAG, "Verbunden mit %s:%u", host, static_cast<unsigned>(port));
    return true;
}

/**
 * @brief Closes an open connection.
 */
void TcpSocket::stop()
{
    if (m_fd == SOCKET_INVALID)
        return;

    // Shut down both directions and drain unread data before closing. Closing a
    // half-closed connection with buffered input after peer shutdown previously
    // triggered a TCP-stack assertion later in the
    // TIME-WAIT timer.
    lwip_shutdown(m_fd, SHUT_RDWR);
    uint8_t drainBuf[64];
    int guard = 0;
    while (lwip_recv(m_fd, drainBuf, sizeof(drainBuf), MSG_DONTWAIT) > 0 && ++guard < 512)
    {
    }

    lwip_close(m_fd);
    m_fd = SOCKET_INVALID;
}

// ===================================================================
// State.
// ===================================================================

/**
 * @brief Checks whether the connection remains usable.
 */
bool TcpSocket::connected()
{
    if (m_fd == SOCKET_INVALID)
        return false;

    // Follow Arduino NetworkClient::connected(): peek one byte with MSG_PEEK
    // and inspect the error code. A cleanly closed peer can still be considered
    // connected while no error is reported, allowing buffered data to be read.
    uint8_t dummy = 0;
    const int rc = lwip_recv(m_fd, &dummy, 1, MSG_DONTWAIT | MSG_PEEK);
    if (rc > 0)
        return true;

    switch (errno) {
        case ENOTCONN:
        case EPIPE:
        case ECONNRESET:
        case ECONNREFUSED:
        case ECONNABORTED:
            return false;
        default:
            return true;
    }
}

/**
 * @brief Returns bytes immediately available to read.
 */
int TcpSocket::available()
{
    if (m_fd == SOCKET_INVALID)
        return 0;

    int count = 0;
    if (lwip_ioctl(m_fd, FIONREAD, &count) < 0)
        return 0;

    return count;
}

// ===================================================================
// Reading and writing.
// ===================================================================

/**
 * @brief Reads one byte.
 */
int TcpSocket::read()
{
    uint8_t b = 0;
    const int rc = read(&b, 1);
    if (rc != 1)
        return -1;

    return static_cast<int>(b);
}

/**
 * @brief Reads at most len bytes.
 */
int TcpSocket::read(uint8_t *buf, size_t len)
{
    if (m_fd == SOCKET_INVALID || !buf || len == 0)
        return 0;

    // Limit recv to one TCP segment, matching Arduino NetworkClient's 1436-byte buffer.
    // Large recv requests traverse multiple chained esp-lwIP pbufs, a path
    // not used by Arduino and associated with corrupted data in this integration.
    // Callers already account for partial reads correctly.
    if (len > RECV_CHUNK_MAX)
        len = RECV_CHUNK_MAX;

    // MSG_DONTWAIT matches Arduino NetworkClient: return immediately when no data is available.
    // The library implements its own retry handling for empty sockets.
    // A blocking recv during bytewise chunk-header parsing could instead stall
    // the caller for up to 330 ms, freezing visualization for chunked streams
    // after the server's initial burst was consumed.
    const int rc = lwip_recv(m_fd, buf, len, MSG_DONTWAIT);
    if (rc >= 0)
        return rc;

    if (errno == EAGAIN || errno == EWOULDBLOCK)
        return 0;

    ESP_LOGE(TAG, "recv fehlgeschlagen, errno %d", errno);
    return -1;
}

/**
 * @brief Sends a complete string.
 */
int TcpSocket::print(const char *str)
{
    if (m_fd == SOCKET_INVALID || !str)
        return -1;

    const size_t total = strlen(str);
    size_t sent = 0;

    while (sent < total)
    {
        const int rc = lwip_send(m_fd, str + sent, total - sent, 0);
        if (rc > 0)
        {
            sent += static_cast<size_t>(rc);
            continue;
        }

        if (rc < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
        {
            ESP_LOGE(TAG, "Zeitgrenze beim Senden nach %u von %u Bytes", static_cast<unsigned>(sent), static_cast<unsigned>(total));
            return -1;
        }

        ESP_LOGE(TAG, "send fehlgeschlagen, errno %d", errno);
        return -1;
    }

    return static_cast<int>(sent);
}

// ===================================================================
// Configuration.
// ===================================================================

/**
 * @brief Sets the read/write timeout.
 */
void TcpSocket::setTimeout(uint32_t ms)
{
    m_timeoutMs = ms;

    if (m_fd != SOCKET_INVALID)
        applySocketOptions();
}
