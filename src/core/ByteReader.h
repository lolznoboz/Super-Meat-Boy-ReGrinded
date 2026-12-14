// Bounds-checked little-endian stream reader over a memory buffer.
// Mirrors the Tommunism engine stream used on Xbox 360:
//   Function_821E4588(stream, dst, size)        -> read<T>() / readBytes()
//   Function_821E4668(stream, dst, count, size) -> readArray()
//   Function_821E4390(stream, offset)           -> seek()
#pragma once

#include "Types.h"
#include <string>
#include <vector>
#include <string.h>

namespace smb {

class ByteReader
{
public:
    ByteReader() : m_data(NULL), m_size(0), m_pos(0), m_error(false) {}
    ByteReader(const void* data, size_t size)
        : m_data((const u8*)data), m_size(size), m_pos(0), m_error(false) {}
    explicit ByteReader(const std::vector<u8>& buf)
        : m_data(buf.empty() ? NULL : &buf[0]), m_size(buf.size()), m_pos(0), m_error(false) {}

    size_t size() const      { return m_size; }
    size_t pos() const       { return m_pos; }
    size_t remaining() const { return m_pos <= m_size ? m_size - m_pos : 0; }
    bool   eof() const       { return m_pos >= m_size; }
    // Sticky: once any read runs past the end, every later read returns 0
    // and ok() stays false. Loaders check ok() once at the end.
    bool   ok() const        { return !m_error; }
    const u8* data() const   { return m_data; }
    const u8* cur() const    { return m_data + m_pos; }

    bool seek(size_t p)
    {
        if (p > m_size) { m_error = true; return false; }
        m_pos = p;
        return true;
    }
    bool skip(size_t n) { return seek(m_pos + n); }

    bool readBytes(void* dst, size_t n)
    {
        if (m_error || n > remaining()) {
            m_error = true;
            memset(dst, 0, n);
            return false;
        }
        memcpy(dst, m_data + m_pos, n);
        m_pos += n;
        return true;
    }

    u8  u8_()  { u8 v = 0; readBytes(&v, 1); return v; }
    u16 u16_() { u16 v = 0; readBytes(&v, 2); return fromLE16(v); }
    u32 u32_() { u32 v = 0; readBytes(&v, 4); return fromLE32(v); }
    s32 s32_() { return (s32)u32_(); }
    f32 f32_()
    {
        u32 bits = u32_();
        f32 f;
        memcpy(&f, &bits, 4);
        return f;
    }

    void f32Array(f32* dst, size_t count) { for (size_t i = 0; i < count; ++i) dst[i] = f32_(); }
    void u32Array(u32* dst, size_t count) { for (size_t i = 0; i < count; ++i) dst[i] = u32_(); }

    // NUL-terminated string.
    std::string cstr()
    {
        std::string s;
        while (!m_error) {
            if (eof()) { m_error = true; break; }
            char c = (char)m_data[m_pos++];
            if (c == 0) break;
            s.push_back(c);
        }
        return s;
    }

    // Fixed-size char buffer (the bytes after the first NUL are leftover
    // garbage in the shipped files; we drop them).
    std::string fixedStr(size_t n)
    {
        std::string s;
        if (n > remaining()) { m_error = true; return s; }
        const char* p = (const char*)(m_data + m_pos);
        size_t len = 0;
        while (len < n && p[len]) ++len;
        s.assign(p, len);
        m_pos += n;
        return s;
    }

private:
    const u8* m_data;
    size_t    m_size;
    size_t    m_pos;
    bool      m_error;
};

} // namespace smb
