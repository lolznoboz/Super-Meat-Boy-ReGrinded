#include "PortalRequests.h"
#include "engine/Engine.h"
#include "engine/Win32/File.h"
#include "platform/PlatformHttp.h"
#include "platform/PlatformThread.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace SMB_1 {

int g_portalSendStats = 0;

// ---------------------------------------------------------------------------
// The answers

const XmlElement* XmlElement::Child(const char* childName) const
{
    for (const XmlElement& child : children)
        if (child.name == childName)
            return &child;
    return nullptr;
}

std::string XmlElement::Value(const char* childName) const
{
    if (const XmlElement* child = Child(childName))
        for (const auto& a : child->attributes)
            if (a.first == "value")
                return a.second;
    return std::string();
}

int XmlElement::IntValue(const char* childName) const
{
    return atoi(Value(childName).c_str());
}

float XmlElement::FloatValue(const char* childName) const
{
    return (float)atof(Value(childName).c_str());
}

namespace {

// Just enough XML for the site: elements, attributes, text and the five
// named entities.
class XmlReader
{
public:
    explicit XmlReader(const std::string& text) : m_text(text) {}

    bool ReadRoot(XmlElement* root)
    {
        return SkipToTag() && ReadElement(root, 0);
    }

private:
    char At(size_t i) const { return i < m_text.size() ? m_text[i] : '\0'; }
    static bool IsSpace(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
    void SkipSpace() { while (IsSpace(At(m_at))) ++m_at; }

    // Past a <?...?> or <!...>, which start at m_at.
    bool SkipSpecial()
    {
        size_t end = m_text.compare(m_at, 4, "<!--") == 0 ? m_text.find("-->", m_at) : m_text.find('>', m_at);
        if (end == std::string::npos)
            return false;
        m_at = m_text.find('>', end) + 1;
        return true;
    }

    bool SkipToTag()
    {
        for (;;) {
            m_at = m_text.find('<', m_at);
            if (m_at == std::string::npos)
                return false;
            if (At(m_at + 1) != '?' && At(m_at + 1) != '!')
                return true;
            if (!SkipSpecial())
                return false;
        }
    }

    std::string ReadName()
    {
        size_t start = m_at;
        while (m_at < m_text.size() && !IsSpace(m_text[m_at]) && !strchr("=/><", m_text[m_at]))
            ++m_at;
        return m_text.substr(start, m_at - start);
    }

    static std::string Unescape(const std::string& in)
    {
        static const struct { const char* name; char c; } kEntities[] = {
            { "&lt;", '<' }, { "&gt;", '>' }, { "&quot;", '"' }, { "&apos;", '\'' }, { "&amp;", '&' },
        };
        if (in.find('&') == std::string::npos)
            return in;
        std::string out;
        for (size_t i = 0; i < in.size();) {
            bool found = false;
            for (const auto& e : kEntities) {
                size_t length = strlen(e.name);
                if (in.compare(i, length, e.name) == 0) {
                    out += e.c;
                    i += length;
                    found = true;
                    break;
                }
            }
            if (!found)
                out += in[i++];
        }
        return out;
    }

    // m_at is on the element's '<'.
    bool ReadElement(XmlElement* element, int depth)
    {
        if (depth > 16)
            return false;
        ++m_at;
        element->name = ReadName();
        if (element->name.empty())
            return false;
        for (;;) {
            SkipSpace();
            if (At(m_at) == '/' && At(m_at + 1) == '>') {
                m_at += 2;
                return true;
            }
            if (At(m_at) == '>') {
                ++m_at;
                break;
            }
            std::string name = ReadName();
            SkipSpace();
            if (name.empty() || At(m_at) != '=')
                return false;
            ++m_at;
            SkipSpace();
            char quote = At(m_at);
            if (quote != '"' && quote != '\'')
                return false;
            size_t end = m_text.find(quote, m_at + 1);
            if (end == std::string::npos)
                return false;
            element->attributes.emplace_back(name, Unescape(m_text.substr(m_at + 1, end - m_at - 1)));
            m_at = end + 1;
        }
        for (;;) {
            size_t tag = m_text.find('<', m_at);
            if (tag == std::string::npos)
                return false;
            element->text += Unescape(m_text.substr(m_at, tag - m_at));
            m_at = tag;
            if (At(m_at + 1) == '/') {
                size_t end = m_text.find('>', m_at);
                if (end == std::string::npos)
                    return false;
                m_at = end + 1;
                return true;
            }
            if (At(m_at + 1) == '!' || At(m_at + 1) == '?') {
                if (!SkipSpecial())
                    return false;
                continue;
            }
            element->children.emplace_back();
            if (!ReadElement(&element->children.back(), depth + 1))
                return false;
        }
    }

    const std::string& m_text;
    size_t             m_at = 0;
};

} // namespace

bool Xml_Parse(const std::string& text, XmlElement* root)
{
    *root = XmlElement();
    return XmlReader(text).ReadRoot(root);
}

// 0x0045dcc0
std::string Base64_Decode(const std::string& text)
{
    std::string out;
    out.reserve(text.size() * 3 / 4);
    uint32_t bits = 0;
    int count = 0;
    for (char c : text) {
        int v;
        if (c >= 'A' && c <= 'Z')
            v = c - 'A';
        else if (c >= 'a' && c <= 'z')
            v = c - 'a' + 26;
        else if (c >= '0' && c <= '9')
            v = c - '0' + 52;
        else if (c == '+')
            v = 62;
        else if (c == '/')
            v = 63;
        else if (c == '=')
            break;
        else
            continue;
        bits = bits << 6 | (uint32_t)v;
        if (++count == 4) {
            out += (char)(bits >> 16);
            out += (char)(bits >> 8);
            out += (char)bits;
            bits = 0;
            count = 0;
        }
    }
    if (count == 2) {
        out += (char)(bits >> 4);
    } else if (count == 3) {
        out += (char)(bits >> 10);
        out += (char)(bits >> 2);
    }
    return out;
}

// ---------------------------------------------------------------------------
// The questions

namespace {

const char kHost[] = "team-meat.com";
const char kPath[] = "/getLevel.php";
const char kUserAgent[] = "Tommunism";
const size_t kMaxReply = 16 * 1024 * 1024;

Platform::Mutex& g_tokenLock = *new Platform::Mutex;    // never destroyed: a question
std::string& g_token = *new std::string;      // may outlive main. DAT_007098a0

std::string Escape(const std::string& text)
{
    static const char kHex[] = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : text) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || strchr("-_.~", c)) {
            if (c)
                out += (char)c;
        } else {
            out += '%';
            out += kHex[c >> 4];
            out += kHex[c & 15];
        }
    }
    return out;
}

std::string Number(int value)
{
    char text[16];
    snprintf(text, sizeof(text), "%i", value);
    return text;
}

// 0x0045e010: the token, asked for once.
std::string Token(bool renew)
{
    std::lock_guard<Platform::Mutex> lock(g_tokenLock);
    if (g_token.empty() || renew) {
        g_token.clear();
        std::string reply;
        XmlElement root;
        if (Platform::Http_PostForm(kHost, kPath, kUserAgent, "action=auth", kMaxReply, &reply) &&
            Xml_Parse(reply, &root))
            g_token = root.Value("id");
    }
    return g_token;
}

} // namespace

PortalRequest::Ref PortalRequest::Send(const Form& form)
{
    Ref request = std::make_shared<PortalRequest>();
    // The list keeps it alive until it is answered. The thread has no Ref of
    // its own: on the PS3 counting them is not safe between threads.
    static std::vector<Ref>& running = *new std::vector<Ref>;
    for (size_t i = 0; i < running.size();) {
        if (running[i]->Finished())
            running.erase(running.begin() + i);
        else
            ++i;
    }
    running.push_back(request);
    PortalRequest* asked = request.get();
    Platform::Thread([asked, form] { asked->Run(form); }).detach();
    return request;
}

void PortalRequest::Run(Form form)
{
    std::string body;
    for (const auto& field : form)
        body += std::string(field.first) + "=" + Escape(field.second) + "&";
    // An old token is refused with success "false"; the second try has a
    // new one (the original keeps asking with the old).
    for (int attempt = 0; attempt < 2; ++attempt) {
        std::string token = Token(attempt == 1);
        if (token.empty())
            break;
        std::string reply;
        XmlElement root;
        if (!Platform::Http_PostForm(kHost, kPath, kUserAgent, body + "auth=" + Escape(token), kMaxReply, &reply) ||
            !Xml_Parse(reply, &root))
            break;
        if (root.Value("success") == "false")
            continue;
        m_reply = std::move(root);
        m_state = 1;
        return;
    }
    m_state = 2;
}

void PortalRequest::Wait() const
{
    while (!Finished())
        Platform::Thread_Sleep(5);
}

PortalRequest::Ref Portal_AskChapter(int chapterId)
{
    return PortalRequest::Send({ { "action", "chapter" }, { "chapterID", Number(chapterId) } });
}

PortalRequest::Ref Portal_AskChapterLevels(int chapterId)
{
    return PortalRequest::Send({ { "action", "chapterlevels" }, { "chapterID", Number(chapterId) } });
}

PortalRequest::Ref Portal_AskChapterList(int start, int order, int reversed)
{
    return PortalRequest::Send({ { "action", "chapterlist" },
                                 { "start", Number(start) },
                                 { "orderParam", Number(order) },
                                 { "orderMethod", Number(reversed) } });
}

PortalRequest::Ref Portal_AskChapterSearch(int start, const std::string& text)
{
    return PortalRequest::Send({ { "action", "chaptersearch" }, { "start", Number(start) }, { "searchString", text } });
}

PortalRequest::Ref Portal_AskRecommendedChapters(int start)
{
    return PortalRequest::Send({ { "action", "recchapters" }, { "start", Number(start) } });
}

PortalRequest::Ref Portal_AskFeaturedChapters()
{
    return PortalRequest::Send({ { "action", "fetchapters" } });
}

PortalRequest::Ref Portal_AskFeaturedLevels()
{
    return PortalRequest::Send({ { "action", "fetlevels" } });
}

PortalRequest::Ref Portal_AskLevel(int levelId)
{
    return PortalRequest::Send({ { "action", "level" }, { "levelID", Number(levelId) } });
}

PortalRequest::Ref Portal_AskLevelList(int start, int order, int reversed)
{
    return PortalRequest::Send({ { "action", "levellist" },
                                 { "start", Number(start) },
                                 { "orderParam", Number(order) },
                                 { "orderMethod", Number(reversed) } });
}

PortalRequest::Ref Portal_AskLevelSearch(int start, const std::string& text)
{
    return PortalRequest::Send({ { "action", "levelsearch" }, { "start", Number(start) }, { "searchString", text } });
}

PortalRequest::Ref Portal_AskUnknownChapter(float difficulty)
{
    char text[32];
    snprintf(text, sizeof(text), "%.08f", (double)difficulty);
    return PortalRequest::Send({ { "action", "unknown" }, { "difficulty", text } });
}

PortalRequest::Ref Portal_SendLevelStats(int levelId, int didRating, int funRating, int weightedDeaths)
{
    if (g_portalSendStats == 0)
        return nullptr;
    return PortalRequest::Send({ { "action", "levelstats" },
                                 { "levelID", Number(levelId) },
                                 { "didRating", Number(didRating) },
                                 { "funRating", Number(funRating) },
                                 { "weightedDeaths", Number(weightedDeaths) } });
}

// ---------------------------------------------------------------------------
// The levels

namespace {

// Reads through a level file, little-endian, never past its end.
class LevelWalk
{
public:
    explicit LevelWalk(const std::string& data) : m_data(data) {}
    bool Skip(uint64_t bytes)
    {
        if (bytes > m_data.size() - m_at)
            return m_ok = false;
        m_at += (size_t)bytes;
        return true;
    }
    uint8_t U8()
    {
        size_t at = m_at;
        return Skip(1) ? (uint8_t)m_data[at] : 0;
    }
    uint32_t U16()
    {
        uint32_t low = U8();
        return low | (uint32_t)U8() << 8;
    }
    uint32_t U32()
    {
        size_t at = m_at;
        if (!Skip(4))
            return 0;
        const uint8_t* b = (const uint8_t*)m_data.data() + at;
        return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
    }
    bool Ok() const { return m_ok; }
    size_t At() const { return m_at; }

private:
    const std::string& m_data;
    size_t             m_at = 0;
    bool               m_ok = true;
};

} // namespace

bool Portal_CheckLevel(const std::string& data)
{
    static const uint32_t kTL01 = 0x544c3031, kTL02 = 0x544c3032, kTEND = 0x54454e44;
    if (data.size() < 16)
        return false;
    LevelWalk walk(data);
    uint32_t magic = walk.U32();
    bool old = magic != kTL01 && magic != kTL02;
    uint32_t version = old ? magic : walk.U32();
    if (version > 7)
        return false;
    if (magic == kTL02) {
        LevelWalk end(data);
        end.Skip(data.size() - 4);
        if (end.U32() != kTEND)
            return false;
    }
    uint32_t nameSize = (uint32_t)walk.U8() + 1;
    size_t nameAt = walk.At();
    if (!walk.Skip(nameSize))
        return false;
    std::string palette(data.data() + nameAt, nameSize);
    palette = palette.c_str();
    if (palette.empty() || palette.find_first_of("/\\:") != std::string::npos ||
        !File::Exists(PlatformPath(("/LevelPalettes/" + palette).c_str()).c_str(), 0))
        return false;
    walk.Skip(8);   // the start
    uint32_t width = walk.U16(), height = walk.U16();
    if (!walk.Ok() || width == 0 || height == 0 || width > 2048 || height > 2048)
        return false;
    walk.Skip(8 * 20);   // the layers' colours
    uint32_t runs[3];
    for (uint32_t& r : runs)
        r = walk.U32();
    for (uint32_t r : runs)
        walk.Skip((uint64_t)r * 4);
    uint32_t objects[8];
    for (uint32_t& o : objects)
        o = walk.U32();
    uint32_t objectSize = old ? 26 : 50;
    for (uint32_t o : objects)
        walk.Skip((uint64_t)o * objectSize);
    walk.Skip(16);   // the bounds
    // What ReadLevelTrailer and LevelPaths read.
    if (version >= 2)
        walk.Skip((uint64_t)walk.U8() * (version == 2 ? 36 : 40));   // lights
    if (version >= 4)
        walk.Skip((uint64_t)walk.U8() * 16);   // camera points
    if (version >= 5)
        walk.Skip((uint64_t)walk.U32() * (version == 5 ? 12 : 28));   // animals
    if (version >= 7) {
        uint32_t paths = walk.U32();
        for (uint32_t i = 0; i < paths && walk.Ok(); ++i) {
            walk.Skip(4);
            walk.Skip((uint64_t)walk.U8() * 28);
        }
    }
    return walk.Ok();
}

} // namespace SMB_1
