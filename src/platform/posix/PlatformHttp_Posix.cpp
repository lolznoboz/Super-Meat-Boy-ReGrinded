// HTTP over sockets: Linux and the PS3. Plain http only, which is all Super Meat
// World's site speaks (see PlatformHttp.h).
#include "platform/PlatformHttp.h"
#include "engine/Log.h"

#include <errno.h>
#include <netdb.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <algorithm>
#include <vector>
#if defined(SMB_PLATFORM_PS3)
#include "platform/PlatformThread.h"
#include <net/net.h>
#include <netinet/in.h>
#endif

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

namespace Platform {

namespace {

struct Socket
{
    int fd = -1;
    ~Socket() { if (fd >= 0) close(fd); }
};

// For the log: why there is no answer.
bool Failed(const char* host, const char* what)
{
    Log_Printf(g_engineLog, "No answer from %s: %s (error %i)", host, what, errno);
    return false;
}

bool ConnectTo(int family, int type, int protocol, const sockaddr* address, socklen_t size, Socket* out)
{
    const int fd = socket(family, type, protocol);
    if (fd < 0)
        return false;
    const timeval send = { 15, 0 }, receive = { 30, 0 };
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &send, sizeof(send));   // connect's too, on Linux
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &receive, sizeof(receive));
    if (connect(fd, address, size) != 0) {
        const int error = errno;
        close(fd);
        errno = error;
        return false;
    }
    out->fd = fd;
    return true;
}

#if defined(SMB_PLATFORM_PS3)
CriticalSection g_netLock;   // the library has one place for a host's addresses

bool Connect(const char* host, Socket* out)
{
    std::vector<sockaddr_in> addresses;
    {
        ScopedLock lock(g_netLock);
        static bool ready = false;   // from then on until the game ends
        if (!ready) {
            errno = 0;
            const int result = netInitialize();
            if (result != 0) {
                Log_Printf(g_engineLog, "The network can't be used (error %08x)", (unsigned)result);
                return false;
            }
            ready = true;
        }
        const hostent* found = gethostbyname(host);
        if (!found) {
            errno = h_errno;
            return Failed(host, "its address can't be found; is the console online?");
        }
        for (int i = 0; found->h_addrtype == AF_INET && found->h_addr_list[i]; ++i) {
            sockaddr_in a;
            memset(&a, 0, sizeof(a));
            a.sin_len = sizeof(a);
            a.sin_family = AF_INET;
            a.sin_port = htons(80);
            memcpy(&a.sin_addr, found->h_addr_list[i], sizeof(a.sin_addr));
            addresses.push_back(a);
        }
    }
    for (const sockaddr_in& a : addresses)
        if (ConnectTo(AF_INET, SOCK_STREAM, IPPROTO_TCP, (const sockaddr*)&a, sizeof(a), out))
            return true;
    return Failed(host, "can't connect");
}
#else
bool Connect(const char* host, Socket* out)
{
    addrinfo hints = {}, *found = nullptr;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, "80", &hints, &found) != 0)
        return Failed(host, "its address can't be found");
    for (addrinfo* a = found; a && out->fd < 0; a = a->ai_next)
        ConnectTo(a->ai_family, a->ai_socktype, a->ai_protocol, a->ai_addr, a->ai_addrlen, out);
    const int error = errno;
    freeaddrinfo(found);
    errno = error;
    return out->fd >= 0 || Failed(host, "can't connect");
}
#endif

// The value of a header, or "".
std::string Header(const std::string& headers, const char* name)
{
    const size_t length = strlen(name);
    for (size_t at = headers.find("\r\n"); at != std::string::npos; at = headers.find("\r\n", at + 2)) {
        const char* line = headers.c_str() + at + 2;
        if (strncasecmp(line, name, length) == 0 && line[length] == ':') {
            line += length + 1;
            line += strspn(line, " \t");
            return std::string(line, strcspn(line, "\r"));
        }
    }
    return "";
}

// Takes the chunks of a chunked body apart.
bool Unchunk(const std::string& body, std::string* out)
{
    size_t at = 0;
    for (;;) {
        const size_t line = body.find("\r\n", at);
        if (line == std::string::npos)
            return false;
        const size_t size = strtoul(body.c_str() + at, nullptr, 16);
        if (size == 0)
            return true;
        at = line + 2;
        if (size > body.size() - at)
            return false;
        out->append(body, at, size);
        at += size + 2;
        if (at > body.size())
            return false;
    }
}

} // namespace

bool Http_PostForm(const char* host, const char* path, const char* userAgent, const std::string& body,
                   size_t maxReply, std::string* reply)
{
    reply->clear();
    Socket socket;
    if (!Connect(host, &socket))
        return false;
    const std::string request = std::string("POST ") + path + " HTTP/1.1\r\nHost: " + host + "\r\nUser-Agent: " +
        userAgent + "\r\nAccept: */*\r\nConnection: close\r\nContent-Type: application/x-www-form-urlencoded\r\n" +
        "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
    for (size_t sent = 0; sent < request.size();) {
        const ssize_t n = send(socket.fd, request.data() + sent, request.size() - sent, MSG_NOSIGNAL);
        if (n <= 0)
            return Failed(host, "the request can't be sent");
        sent += (size_t)n;
    }
    std::string answer;
    size_t headersEnd = std::string::npos;
    char block[8192];
    for (;;) {
        const ssize_t n = recv(socket.fd, block, sizeof(block), 0);
        if (n < 0)
            return Failed(host, "the answer broke off");
        if (n == 0)
            break;
        answer.append(block, (size_t)n);
        // Chunks need a little more than what is in them.
        if (answer.size() > maxReply + maxReply / 8 + 65536)
            return false;
        if (headersEnd == std::string::npos)
            headersEnd = answer.find("\r\n\r\n");
        if (headersEnd != std::string::npos) {
            const std::string length = Header(answer.substr(0, headersEnd + 2), "Content-Length");
            if (!length.empty() && answer.size() - headersEnd - 4 >= strtoul(length.c_str(), nullptr, 10))
                break;
        }
    }
    if (headersEnd == std::string::npos || answer.compare(0, 7, "HTTP/1.") != 0 || answer.compare(8, 4, " 200") != 0) {
        Log_Printf(g_engineLog, "%s answered: %s", host, answer.substr(0, std::min(answer.find('\r'), (size_t)60)).c_str());
        return false;
    }
    const std::string headers = answer.substr(0, headersEnd + 2), content = answer.substr(headersEnd + 4);
    const std::string length = Header(headers, "Content-Length");
    if (strcasecmp(Header(headers, "Transfer-Encoding").c_str(), "chunked") == 0) {
        if (!Unchunk(content, reply))
            return false;
    } else {
        if (!length.empty() && content.size() < strtoul(length.c_str(), nullptr, 10))
            return false;   // cut off
        *reply = content;
    }
    return reply->size() <= maxReply;
}

} // namespace Platform
