// HTTP through WinHTTP.
#include "platform/PlatformHttp.h"

#include <windows.h>
#include <winhttp.h>

namespace Platform {
namespace {

struct Handle
{
    HINTERNET h;
    explicit Handle(HINTERNET handle) : h(handle) {}
    ~Handle() { if (h) WinHttpCloseHandle(h); }
    operator HINTERNET() const { return h; }
};

std::wstring Widen(const char* text)
{
    std::wstring out;
    for (; *text; ++text)
        out += (wchar_t)(unsigned char)*text;
    return out;
}

} // namespace

bool Http_PostForm(const char* host, const char* path, const char* userAgent, const std::string& body,
                   size_t maxReply, std::string* reply)
{
    reply->clear();
    Handle session(WinHttpOpen(Widen(userAgent).c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                               WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session)
        return false;
    WinHttpSetTimeouts(session, 10000, 10000, 15000, 30000);
    Handle connection(WinHttpConnect(session, Widen(host).c_str(), INTERNET_DEFAULT_HTTP_PORT, 0));
    if (!connection)
        return false;
    Handle request(WinHttpOpenRequest(connection, L"POST", Widen(path).c_str(), nullptr, WINHTTP_NO_REFERER,
                                      WINHTTP_DEFAULT_ACCEPT_TYPES, 0));
    if (!request)
        return false;
    static const wchar_t kHeaders[] = L"Content-Type: application/x-www-form-urlencoded\r\n";
    if (!WinHttpSendRequest(request, kHeaders, (DWORD)-1, (void*)body.data(), (DWORD)body.size(),
                            (DWORD)body.size(), 0) ||
        !WinHttpReceiveResponse(request, nullptr))
        return false;
    DWORD status = 0, size = sizeof(status);
    if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX) ||
        status != 200)
        return false;
    char block[8192];
    for (;;) {
        DWORD read = 0;
        if (!WinHttpReadData(request, block, sizeof(block), &read))
            return false;
        if (read == 0)
            return true;
        if (reply->size() + read > maxReply)
            return false;
        reply->append(block, read);
    }
}

} // namespace Platform
