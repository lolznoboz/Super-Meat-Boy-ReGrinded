// HTTP over sockets: Linux. Plain http only, which is all Super Meat
// World's site speaks (see PlatformHttp.h).
#include "platform/PlatformHttp.h"

#include <netdb.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

namespace Platform {

namespace {

struct Socket
{
    int fd = -1;
    ~Socket() { if (fd >= 0) close(fd); }
};

bool Connect(const char* host, Socket* out)
{
    addrinfo hints = {}, *found = nullptr;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, "80", &hints, &found) != 0)
        return false;
    for (addrinfo* a = found; a && out->fd < 0; a = a->ai_next) {
        const int fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (fd < 0)
            continue;
        const timeval send = { 15, 0 }, receive = { 30, 0 };
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &send, sizeof(send));   // connect's too
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &receive, sizeof(receive));
        if (connect(fd, a->ai_addr, a->ai_addrlen) == 0)
            out->fd = fd;
        else
            close(fd);
    }
    freeaddrinfo(found);
    return out->fd >= 0;
}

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
            return false;
        sent += (size_t)n;
    }
    std::string answer;
    size_t headersEnd = std::string::npos;
    char block[8192];
    for (;;) {
        const ssize_t n = recv(socket.fd, block, sizeof(block), 0);
        if (n < 0)
            return false;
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
    if (headersEnd == std::string::npos || answer.compare(0, 7, "HTTP/1.") != 0 || answer.compare(8, 4, " 200") != 0)
        return false;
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
