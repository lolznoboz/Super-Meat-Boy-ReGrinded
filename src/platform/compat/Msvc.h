// What the game uses of Microsoft's C library, for other compilers. The
// build puts it in front of every file (-include); on Windows nothing of it
// is used.
#pragma once

#if defined(__cplusplus) && !defined(_MSC_VER)

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <wchar.h>
#include <algorithm>   // uses std::rand
#include <cstdlib>

#define _TRUNCATE ((size_t)-1)

inline int _stricmp(const char* a, const char* b) { return strcasecmp(a, b); }
inline int _strnicmp(const char* a, const char* b, size_t n) { return strncasecmp(a, b, n); }

template <size_t N> __attribute__((format(printf, 2, 3))) int sprintf_s(char (&dst)[N], const char* format, ...)
{
    va_list args;
    va_start(args, format);
    int n = vsnprintf(dst, N, format, args);
    va_end(args);
    return n;
}

template <size_t N> int swprintf_s(wchar_t (&dst)[N], const wchar_t* format, ...)
{
    va_list args;
    va_start(args, format);
    int n = vswprintf(dst, N, format, args);
    va_end(args);
    if (n < 0)
        dst[N - 1] = 0;
    return n;
}

template <size_t N> void strcpy_s(char (&dst)[N], const char* src)
{
    snprintf(dst, N, "%s", src);
}

template <size_t N> void strncpy_s(char (&dst)[N], const char* src, size_t count)
{
    size_t n = strnlen(src, count < N - 1 ? count : N - 1);
    memcpy(dst, src, n);
    dst[n] = 0;
}

inline void strncpy_s(char* dst, size_t size, const char* src, size_t count)
{
    size_t n = strnlen(src, count < size - 1 ? count : size - 1);
    memcpy(dst, src, n);
    dst[n] = 0;
}

inline int _vsnprintf(char* dst, size_t size, const char* format, va_list args)
{
    return vsnprintf(dst, size, format, args);
}

inline int _vsnwprintf(wchar_t* dst, size_t size, const wchar_t* format, va_list args)
{
    int n = vswprintf(dst, size, format, args);
    if (n < 0 && size)
        dst[size - 1] = 0;
    return n;
}

// rand() of Microsoft's library: the game counts on its range (0..32767),
// and replays on nothing but that.
void     Compat_Srand(unsigned seed);
int      Compat_Rand();
#define srand Compat_Srand
#define rand  Compat_Rand

#endif

#if defined(SMB_PLATFORM_PS3)
// Its C++ library is built without this one.
#include <string>
namespace std {
inline wstring to_wstring(int value)
{
    const string digits = to_string(value);
    return wstring(digits.begin(), digits.end());
}
}
#endif
