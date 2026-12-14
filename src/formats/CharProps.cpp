#include "CharProps.h"
#include "../core/ByteReader.h"
#include <string.h>

namespace smb {

f32 CharProps::f(size_t i) const
{
    u32 v = u(i);
    f32 r;
    memcpy(&r, &v, 4);
    return r;
}

bool loadCharProps(const std::vector<u8>& data, CharProps& out, std::string* error)
{
    out = CharProps();
    ByteReader r(data);
    out.version = r.u32_();
    size_t expected = 0;
    if (out.version == 6) expected = 91;
    else if (out.version == 4) expected = 72;
    if (!r.ok() || expected == 0 || r.remaining() != expected * 4) {
        if (error) *error = "unknown props version/size";
        return false;
    }
    out.words.resize(expected);
    r.u32Array(&out.words[0], expected);
    return r.ok();
}

} // namespace smb
