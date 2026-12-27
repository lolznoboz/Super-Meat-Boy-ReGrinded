// Who has which part of the RSX's memory. PSL1GHT's own rsxMemalign keeps its
// notes in that memory itself: slow to read, and a lock does not see to it
// that another thread finds them as they were written (lwsync does not order
// accesses to memory that is not cached). Here they are in the main memory.
//
// Not safe for several threads by itself.
#pragma once

#include <stdint.h>
#include <map>

namespace Platform {

class VideoMemory
{
public:
    // All that is there: `size` bytes from offset 0.
    void Start(uint32_t size)
    {
        m_free.clear();
        m_used.clear();
        m_free[0] = size;
    }

    // `align` is a power of two. The smallest gap that will do is taken, so
    // that the large ones last.
    bool Take(uint32_t size, uint32_t align, uint32_t* offset)
    {
        if (!size)
            return false;
        auto best = m_free.end();
        uint32_t bestAt = 0;
        for (auto gap = m_free.begin(); gap != m_free.end(); ++gap) {
            const uint32_t at = (gap->first + align - 1) & ~(align - 1);
            const uint32_t lost = at - gap->first;
            if (gap->second < lost || gap->second - lost < size)
                continue;
            if (best == m_free.end() || gap->second < best->second) {
                best = gap;
                bestAt = at;
            }
        }
        if (best == m_free.end())
            return false;
        const uint32_t from = best->first, to = from + best->second;
        m_free.erase(best);
        if (bestAt > from)
            m_free[from] = bestAt - from;
        if (bestAt + size < to)
            m_free[bestAt + size] = to - bestAt - size;
        m_used[bestAt] = size;
        *offset = bestAt;
        return true;
    }

    // False if nothing was taken there.
    bool Give(uint32_t offset)
    {
        const auto taken = m_used.find(offset);
        if (taken == m_used.end())
            return false;
        uint32_t from = offset, size = taken->second;
        m_used.erase(taken);
        auto next = m_free.lower_bound(from);
        if (next != m_free.end() && next->first == from + size) {
            size += next->second;
            next = m_free.erase(next);
        }
        if (next != m_free.begin()) {
            auto before = next;
            --before;
            if (before->first + before->second == from) {
                before->second += size;
                return true;
            }
        }
        m_free[from] = size;
        return true;
    }

private:
    std::map<uint32_t, uint32_t> m_free, m_used;   // offset, size
};

} // namespace Platform
