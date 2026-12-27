// The C library's functions for wide text, again.
//
// A letter of a wchar_t text has four bytes for the compiler and for
// OpenOrbis's C++ library, but two for its C library: there, every text
// ends after its first letter. The linker takes these before the library's.
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

static_assert(sizeof(wchar_t) == 4, "then the C library's own functions may do");

// Or the compiler could make a call to the function out of its own loop.
#if defined(__clang__)
#define PLAIN __attribute__((no_builtin))
#else
#define PLAIN
#endif

extern "C" {

PLAIN size_t wcslen(const wchar_t* s)
{
    size_t n = 0;
    while (s[n])
        ++n;
    return n;
}

PLAIN size_t wcsnlen(const wchar_t* s, size_t most)
{
    size_t n = 0;
    while (n < most && s[n])
        ++n;
    return n;
}

PLAIN int wcscmp(const wchar_t* a, const wchar_t* b)
{
    for (; *a && *a == *b; ++a, ++b) {}
    return *a < *b ? -1 : *a > *b;
}

PLAIN int wcsncmp(const wchar_t* a, const wchar_t* b, size_t n)
{
    for (; n && *a && *a == *b; --n, ++a, ++b) {}
    return !n ? 0 : *a < *b ? -1 : *a > *b;
}

PLAIN wchar_t* wcscpy(wchar_t* to, const wchar_t* from)
{
    for (size_t i = 0; (to[i] = from[i]) != 0; ++i) {}
    return to;
}

PLAIN wchar_t* wcschr(const wchar_t* s, wchar_t c)
{
    for (; *s != c; ++s)
        if (!*s)
            return nullptr;
    return (wchar_t*)s;
}

PLAIN wchar_t* wmemchr(const wchar_t* s, wchar_t c, size_t n)
{
    for (; n; --n, ++s)
        if (*s == c)
            return (wchar_t*)s;
    return nullptr;
}

PLAIN wchar_t* wmemcpy(wchar_t* to, const wchar_t* from, size_t n) { return (wchar_t*)memcpy(to, from, n * sizeof(wchar_t)); }

PLAIN wchar_t* wmemmove(wchar_t* to, const wchar_t* from, size_t n) { return (wchar_t*)memmove(to, from, n * sizeof(wchar_t)); }

PLAIN wchar_t* wmemset(wchar_t* to, wchar_t c, size_t n)
{
    for (size_t i = 0; i < n; ++i)
        to[i] = c;
    return to;
}

PLAIN int wmemcmp(const wchar_t* a, const wchar_t* b, size_t n)
{
    for (; n && *a == *b; --n, ++a, ++b) {}
    return !n ? 0 : *a < *b ? -1 : 1;
}

// %ls, %s and %c by hand, numbers through snprintf. As the C library's:
// below 0 if it does not fit, with as much as did.
PLAIN int vswprintf(wchar_t* to, size_t size, const wchar_t* format, va_list args)
{
    if (!size)
        return -1;
    size_t at = 0;
    bool fits = true;
    const auto put = [&](wchar_t c) {
        if (at + 1 < size)
            to[at++] = c;
        else
            fits = false;
    };
    va_list list;
    va_copy(list, args);
    for (const wchar_t* f = format; *f;) {
        if (*f != L'%') {
            put(*f++);
            continue;
        }
        // The specification in plain letters.
        char spec[32] = "%";
        size_t n = 1;
        const wchar_t* p = f + 1;
        int longs = 0, width = 0, precision = -1;
        bool left = false;
        for (; *p && n < sizeof(spec) - 14; ++p) {
            if (*p == L'*') {
                n += (size_t)snprintf(spec + n, 13, "%d", va_arg(list, int));
                continue;
            }
            if (*p == L'l' || *p == L'z')
                longs += *p == L'z' ? 2 : 1;
            else if (*p != L'h' && !(*p >= L'0' && *p <= L'9') && *p != L'.' && *p != L'-' && *p != L'+' && *p != L' ' && *p != L'#')
                break;
            spec[n++] = (char)*p;
        }
        for (const char* s = spec + 1; *s; ++s) {
            if (*s == '-')
                left = true;
            else if (*s == '.')
                precision = 0;
            else if (*s >= '0' && *s <= '9')
                (precision >= 0 ? precision : width) = (precision >= 0 ? precision : width) * 10 + (*s - '0');
        }
        const wchar_t type = *p;
        spec[n] = (char)type;
        char number[400];
        number[0] = 0;
        const wchar_t* wide = nullptr;
        const char* narrow = number;
        wchar_t one[2] = {};
        size_t count = 0;
        switch (type) {
        case L'%':
            put(L'%');
            f = p + 1;
            continue;
        case L'd': case L'i':
            if (longs)
                snprintf(number, sizeof(number), spec, va_arg(list, long));
            else
                snprintf(number, sizeof(number), spec, va_arg(list, int));
            break;
        case L'u': case L'x': case L'X': case L'o':
            if (longs)
                snprintf(number, sizeof(number), spec, va_arg(list, unsigned long));
            else
                snprintf(number, sizeof(number), spec, va_arg(list, unsigned));
            break;
        case L'f': case L'F': case L'g': case L'G': case L'e': case L'E':
            snprintf(number, sizeof(number), spec, va_arg(list, double));
            break;
        case L'c':
            one[0] = (wchar_t)va_arg(list, int);
            wide = one;
            count = 1;
            break;
        case L's':
            if (longs) {
                wide = va_arg(list, const wchar_t*);
                if (!wide)
                    wide = L"(null)";
                count = precision >= 0 ? wcsnlen(wide, (size_t)precision) : wcslen(wide);
            } else {
                narrow = va_arg(list, const char*);
                if (!narrow)
                    narrow = "(null)";
                count = precision >= 0 ? strnlen(narrow, (size_t)precision) : strlen(narrow);
            }
            break;
        default:   // nothing known: as it stands
            put(*f++);
            continue;
        }
        if (type != L's' && type != L'c') {
            count = strlen(number);
            width = 0;   // snprintf has seen to it
        }
        const size_t gap = (size_t)width > count ? (size_t)width - count : 0;
        for (size_t i = 0; !left && i < gap; ++i)
            put(L' ');
        for (size_t i = 0; i < count; ++i)
            put(wide ? wide[i] : (wchar_t)(unsigned char)narrow[i]);
        for (size_t i = 0; left && i < gap; ++i)
            put(L' ');
        f = p + 1;
    }
    va_end(list);
    to[at] = 0;
    return fits ? (int)at : -1;
}

int swprintf(wchar_t* to, size_t size, const wchar_t* format, ...)
{
    va_list args;
    va_start(args, format);
    const int n = vswprintf(to, size, format, args);
    va_end(args);
    return n;
}

} // extern "C"
