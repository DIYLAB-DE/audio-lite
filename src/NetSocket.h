#ifndef AUDIO_LITE_NETSOCKET_H
#define AUDIO_LITE_NETSOCKET_H

/**
 * @file NetSocket.h
 * @brief Byte-stream interface beneath audio-lite's HTTP implementation.
 * Audio.cpp implements requests, response parsing, ICY, chunking, HLS and TS. TcpSocket supplies plain lwIP transport and TlsSocket supplies esp-tls transport through this interface.
 */

#include <cstddef>
#include <cstdint>

// ===================================================================
// NetSocket
// ===================================================================

/**
 * @brief Abstract byte socket with plain TCP and TLS implementations.
 * Each instance belongs to one task and does not provide caller synchronization.
 */
class NetSocket
{
public:
    virtual ~NetSocket() = default;

    /**
     * @brief Opens a connection, closing any previous one.
     * @param host Hostname or textual IP address.
     * @param port Remote port.
     * @param timeoutMs Connection timeout in milliseconds, zero uses setTimeout().
     * @return true when connected.
     */
    virtual bool connect(const char *host, uint16_t port, uint32_t timeoutMs = 0) = 0;

    /**
     * @brief Closes the connection. Safe when already closed.
     */
    virtual void stop() = 0;

    /**
     * @brief Reports whether the transport remains usable.
     * A peer close does not necessarily clear this state immediately. Implementations allow buffered input to drain and report hard transport errors as disconnected.
     */
    virtual bool connected() = 0;

    /**
     * @brief Returns bytes immediately available to read.
     * @return Byte count, zero if none.
     * The count is a lower bound that can be read without waiting for additional data.
     */
    virtual int available() = 0;

    /**
     * @brief Reads one byte.
     * @return Byte value 0 through 255, or -1 if unavailable.
     */
    virtual int read() = 0;

    /**
     * @brief Reads up to len bytes without waiting to fill the request.
     * @param buf Destination buffer.
     * @param len Maximum bytes.
     * @return Bytes read, zero if unavailable, or -1 on error.
     */
    virtual int read(uint8_t *buf, size_t len) = 0;

    /**
     * @brief Sends a complete zero-terminated string.
     * @param str Text to send.
     * @return Bytes sent, or -1 on error.
     * Retries partial writes until completion or failure.
     */
    virtual int print(const char *str) = 0;

    /**
     * @brief Sets read/write timeouts.
     * @param ms Timeout in milliseconds, not seconds.
     */
    virtual void setTimeout(uint32_t ms) = 0;
};

#endif // AUDIO_LITE_NETSOCKET_H
