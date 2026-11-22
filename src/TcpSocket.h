#ifndef AUDIO_LITE_TCPSOCKET_H
#define AUDIO_LITE_TCPSOCKET_H

/**
 * @file TcpSocket.h
 * @brief Plain lwIP byte socket.
 */

#include "NetSocket.h"

// ===================================================================
// TcpSocket
// ===================================================================

/**
 * @brief Plain TCP connection through lwIP sockets.
 * No additional user-space buffer. read() calls recv(), available() queries FIONREAD. Header parsing may therefore issue a system call per byte, while audio input is read in blocks. One owning task, no caller synchronization.
 */
class TcpSocket : public NetSocket
{
public:
    TcpSocket() = default;

    /**
     * @brief Closes any open connection on destruction.
     */
    ~TcpSocket() override;

    TcpSocket(const TcpSocket &) = delete;
    TcpSocket &operator=(const TcpSocket &) = delete;
    TcpSocket(TcpSocket &&) = delete;
    TcpSocket &operator=(TcpSocket &&) = delete;

    bool connect(const char *host, uint16_t port, uint32_t timeoutMs = 0) override;
    void stop() override;
    bool connected() override;
    int available() override;
    int read() override;
    int read(uint8_t *buf, size_t len) override;
    int print(const char *str) override;
    void setTimeout(uint32_t ms) override;

private:
    /**
     * @brief Applies send/receive timeouts and TCP_NODELAY to an open descriptor.
     * @return true if all options were set.
     * Call after every successful connection because options belong to the descriptor.
     */
    bool applySocketOptions();

    int m_fd = -1;              ///< Socket descriptor, -1 when disconnected.
    uint32_t m_timeoutMs = 250; ///< Read/write timeout in milliseconds.
};

#endif // AUDIO_LITE_TCPSOCKET_H
