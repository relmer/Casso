#include "Pch.h"

#include "Ui/Debugger/Panes/LogHexSource.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexSource::SetParts
//
////////////////////////////////////////////////////////////////////////////////

bool LogHexSource::SetParts (const std::vector<Bytes> & parts)
{
    std::vector<Part>  next;
    uint64_t           count  = 0;
    bool               isSame = false;



    for (const Bytes & bytes : parts)
    {
        if (bytes != nullptr && !bytes->empty())
        {
            next.push_back ({ count, bytes });
            count += bytes->size();
        }
    }

    isSame  = std::ranges::equal (next, m_parts, {}, &Part::bytes, &Part::bytes);
    m_parts = std::move (next);
    m_count = count;

    return !isSame;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexSource::ReadBytes
//
////////////////////////////////////////////////////////////////////////////////

void LogHexSource::ReadBytes (uint64_t offset, std::span<uint8_t> out) const
{
    std::vector<Part>::const_iterator  part = std::ranges::upper_bound (m_parts, offset, {}, &Part::offset);
    size_t                             done = 0;
    size_t                             from = 0;
    size_t                             take = 0;



    if (part != m_parts.begin())
    {
        --part;
    }

    for (; part != m_parts.end() && done < out.size(); ++part)
    {
        from = (size_t) (offset + done - part->offset);

        if (from >= part->bytes->size())
        {
            break;
        }

        take = std::min (out.size() - done, part->bytes->size() - from);

        std::copy_n (part->bytes->begin() + (ptrdiff_t) from, take, out.begin() + (ptrdiff_t) done);
        done += take;
    }

    std::fill (out.begin() + (ptrdiff_t) done, out.end(), (uint8_t) 0);
}
