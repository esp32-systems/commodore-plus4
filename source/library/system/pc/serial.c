// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      serial.c
//      Purpose :   The serial link on the PC : standard input and output, or a TCP port
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      With -control (or -port), the link is a TCP port on 127.0.0.1, one connection at a
//      time, so a program on the PC can use it as it would the board's USB-C port. Without,
//      there is no link : nothing is received, and what is sent is lost.
//
// *******************************************************************************************
// *******************************************************************************************

#include "platform.h"
#include "platform_pc.h"

#ifdef _WIN32
// Windows' sockets and everyone else's are nearly the same : these are the differences.
#include <winsock2.h>
#include <conio.h>
typedef SOCKET SOCKETHANDLE;
#define NO_SOCKET       INVALID_SOCKET
#define CLOSE_SOCKET    closesocket
#define WOULD_BLOCK()   (WSAGetLastError() == WSAEWOULDBLOCK)
#define SEND_FLAGS      (0)
#else
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
typedef int SOCKETHANDLE;
#define NO_SOCKET       (-1)
#define CLOSE_SOCKET    close
#define WOULD_BLOCK()   (errno == EAGAIN || errno == EWOULDBLOCK)
#ifdef MSG_NOSIGNAL
#define SEND_FLAGS      MSG_NOSIGNAL                                                // Not SIGPIPE when it has gone.
#else
#define SEND_FLAGS      (0)
#endif
#endif

static SOCKETHANDLE listener = NO_SOCKET;                                           // -control's port
static SOCKETHANDLE client = NO_SOCKET;                                             // and who is connected to it

/**
 * @brief      Have a socket give up at once if it would have to wait, so the machine is never
 *             held up.
 *
 * @param[in]  s  The socket
 */
static void _NonBlocking(SOCKETHANDLE s) {
    #ifdef _WIN32
    u_long on = 1;ioctlsocket(s,FIONBIO,&on);
    #else
    fcntl(s,F_SETFL,fcntl(s,F_GETFL,0) | O_NONBLOCK);
    #endif
}

/**
 * @brief      Listen on a TCP port of this computer for the serial link (-control).
 *
 * @param[in]  port  The port
 *
 * @return     true if it is listening.
 */
bool _PCListen(int port) {
    #ifdef _WIN32
    WSADATA wsa;
    // (Windows has to be asked for sockets first.)
    if (WSAStartup(MAKEWORD(2,2),&wsa) != 0) return false;
    #endif
    listener = socket(AF_INET,SOCK_STREAM,0);
    if (listener == NO_SOCKET) return false;
    // The port can be used again at once after the program ends.
    int on = 1;
    setsockopt(listener,SOL_SOCKET,SO_REUSEADDR,(const char *)&on,sizeof(on));
    struct sockaddr_in address = { 0 };
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    // Only this computer can connect.
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(listener,(struct sockaddr *)&address,sizeof(address)) != 0 || listen(listener,1) != 0) {
        CLOSE_SOCKET(listener);listener = NO_SOCKET;
        return false;
    }
    _NonBlocking(listener);
    printf("Serial link on 127.0.0.1:%d\n",port);
    return true;
}

/**
 * @brief      Take a connection that is waiting, if there is none now.
 */
static void _Accept(void) {
    if (listener == NO_SOCKET || client != NO_SOCKET) return;
    SOCKETHANDLE s = accept(listener,NULL,NULL);
    if (s == NO_SOCKET) return;
    _NonBlocking(s);
    // Send small pieces at once, not saved up, as the link is questions and answers.
    int on = 1;
    setsockopt(s,IPPROTO_TCP,TCP_NODELAY,(const char *)&on,sizeof(on));
    client = s;
}

/**
 * @brief      Close the connection. Another can then be made.
 */
static void _Drop(void) {
    CLOSE_SOCKET(client);client = NO_SOCKET;
}

/**
 * @brief      Send bytes, waiting for room, but not more than a second.
 *
 * @param[in]  data   The bytes
 * @param[in]  count  How many
 */
void SYSSerialWrite(const uint8_t *data,int count) {
    if (listener == NO_SOCKET) return;
    // Someone may just have connected.
    _Accept();
    uint32_t start = SYSClock();
    while (count > 0 && client != NO_SOCKET && SYSClock() - start < 1000) {
        // As much as it takes. If it's full, wait a little and try again.
        int sent = send(client,(const char *)data,count,SEND_FLAGS);
        if (sent > 0) {
            data += sent;count -= sent;
        } else if (sent == 0 || !WOULD_BLOCK()) {
            _Drop();
        } else {
            SDL_Delay(1);
        }
    }
}

/**
 * @return     The next byte received, or -1 if there isn't one.
 */
int SYSSerialRead(void) {
    if (listener == NO_SOCKET) return -1;
    _Accept();
    if (client == NO_SOCKET) return -1;
    uint8_t byte;
    int n = recv(client,(char *)&byte,1,0);
    if (n == 1) return byte;
    // 0 is the other end closing, and less than 0 an error, or just nothing there yet.
    if (n == 0 || !WOULD_BLOCK()) _Drop();
    return -1;
}
