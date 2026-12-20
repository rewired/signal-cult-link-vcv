#pragma once
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
using SocketLength = int;
constexpr int sendFlags = 0;
#else
#include <arpa/inet.h>
#include <cerrno>
#include <netinet/tcp.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>
using SOCKET = int;
using SocketLength = socklen_t;
constexpr SOCKET INVALID_SOCKET = -1;
constexpr int sendFlags = MSG_NOSIGNAL;
constexpr int WSAEWOULDBLOCK = EWOULDBLOCK;
constexpr int WSAEINPROGRESS = EINPROGRESS;
inline int WSAGetLastError() { return errno; }
inline void closesocket(SOCKET fd) { ::close(fd); }
inline int ioctlsocket(SOCKET fd, unsigned long op, const unsigned long* value) {
    int flag = int(*value);
    return ioctl(fd, op, &flag);
}
#endif
