// HTTP over sockets: Linux, the PS3 and the PS4. Plain http only, which is all Super Meat
// World's site speaks (see PlatformHttp.h).
#include "platform/PlatformHttp.h"
#include "engine/Log.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <algorithm>
#include <vector>
#if defined(SMB_PLATFORM_PS4)
#include "platform/PlatformThread.h"
#include <orbis/Net.h>
#include <orbis/Sysmodule.h>
#else
#include <netdb.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif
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

#if defined(SMB_PLATFORM_PS4)
// The system's own network library. Its functions return their errors, which
// go into errno here so that the rest needs no other way.
int Result(int32_t result)
{
    if (result < 0)
        errno = (int)result;
    return result < 0 ? -1 : (int)result;
}
void CloseSocket(int fd) { sceNetSocketClose(fd); }
int Send(int fd, const void* data, size_t size) { return Result(sceNetSend(fd, data, size, 0)); }
int Receive(int fd, void* data, size_t size) { return Result(sceNetRecv(fd, data, size, 0)); }
#else
void CloseSocket(int fd) { close(fd); }
ssize_t Send(int fd, const void* data, size_t size) { return send(fd, data, size, MSG_NOSIGNAL); }
ssize_t Receive(int fd, void* data, size_t size) { return recv(fd, data, size, 0); }
#endif

struct Socket
{
    int fd = -1;
    ~Socket() { if (fd >= 0) CloseSocket(fd); }
};

// For the log: why there is no answer.
bool Failed(const char* host, const char* what)
{
#if defined(SMB_PLATFORM_PS4)
    Log_Printf(g_engineLog, "No answer from %s: %s (error %08x)", host, what, (unsigned)errno);
#else
    Log_Printf(g_engineLog, "No answer from %s: %s (error %i)", host, what, errno);
#endif
    return false;
}

#if !defined(SMB_PLATFORM_PS4)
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
#endif

#if defined(SMB_PLATFORM_PS4)
CriticalSection g_netLock;

// Gets the network ready, from then on until the game ends. Below 0 if it
// can't be used.
int NetPool()
{
    static int s_pool = -1;
    ScopedLock lock(g_netLock);
    if (s_pool >= 0)
        return s_pool;
    const int32_t module = sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET);
    const int32_t init = sceNetInit();   // an error the second time, which does no harm
    s_pool = sceNetPoolCreate("smbnet", 16 * 1024, 0);
    if (s_pool < 0)
        Log_Printf(g_engineLog, "The network can't be used (errors %08x, %08x, %08x)", (unsigned)module, (unsigned)init,
                   (unsigned)s_pool);
    return s_pool;
}

bool Connect(const char* host, Socket* out)
{
    const int pool = NetPool();
    if (pool < 0)
        return false;
    OrbisNetInAddr found;
    memset(&found, 0, sizeof(found));
    const OrbisNetId resolver = sceNetResolverCreate("smbresolver", pool, 0);
    if (Result(resolver) < 0)
        return Failed(host, "its address can't be asked for");
    const int asked = Result(sceNetResolverStartNtoa(resolver, host, &found, 5 * 1000 * 1000, 3, 0));
    const int why = errno;
    sceNetResolverDestroy(resolver);
    errno = why;
    if (asked < 0)
        return Failed(host, "its address can't be found; is the console online?");

    const int fd = Result(sceNetSocket("smbhttp", ORBIS_NET_AF_INET, ORBIS_NET_SOCK_STREAM, 0));
    if (fd < 0)
        return Failed(host, "no socket");
    out->fd = fd;   // which closes it
    // The library has its own numbers for the time limits of a socket
    // (level 0xffff), which are in microseconds: sending, receiving and
    // connecting.
    static const struct { int32_t option, limit; } kLimits[] = {
        { 0x1105, 15 * 1000 * 1000 }, { 0x1106, 30 * 1000 * 1000 }, { 0x1109, 15 * 1000 * 1000 },
    };
    for (const auto& l : kLimits)
        if (sceNetSetsockopt(fd, 0xffff, l.option, &l.limit, sizeof(l.limit)) < 0)
            Log_Printf(g_engineLog, "No time limit %x for the network", (unsigned)l.option);
    OrbisNetSockaddr address;   // the port and the address, as they go out
    memset(&address, 0, sizeof(address));
    address.len = sizeof(address);
    address.sa_family = ORBIS_NET_AF_INET;
    address.sa_data[1] = 80;
    memcpy(address.sa_data + 2, &found.s_addr, 4);
    return Result(sceNetConnect(fd, &address, sizeof(address))) >= 0 || Failed(host, "can't connect");
}
#elif defined(SMB_PLATFORM_PS3)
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
        const auto n = Send(socket.fd, request.data() + sent, request.size() - sent);
        if (n <= 0)
            return Failed(host, "the request can't be sent");
        sent += (size_t)n;
    }
    std::string answer;
    size_t headersEnd = std::string::npos;
    char block[8192];
    for (;;) {
        const auto n = Receive(socket.fd, block, sizeof(block));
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
