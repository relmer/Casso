#include "Pch.h"

#include "Ui/DiskInspector/BoxedHexStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BoxedHexStream::SetLayout
//
//  A new count or size of box empties the stream.
//
////////////////////////////////////////////////////////////////////////////////

void BoxedHexStream::SetLayout (uint32_t boxCount, uint32_t boxBytes)
{
    boxBytes = std::max (1u, boxBytes);

    if (boxCount == m_boxCount && boxBytes == m_boxBytes)
    {
        return;
    }

    m_boxCount   = boxCount;
    m_boxBytes   = boxBytes;
    m_slotBytes  = (boxBytes + m_rowBytes - 1) / m_rowBytes * m_rowBytes;
    m_labelChars = CountLabelChars (m_slotBytes);
    m_lastBox    = 0;
    m_foundEntry = nullptr;
    m_boxes.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BoxedHexStream::SetRowBytes
//
//  The boxes copied in aren't copied again; only where each one starts moves.
//
////////////////////////////////////////////////////////////////////////////////

void BoxedHexStream::SetRowBytes (uint32_t rowBytes)
{
    m_rowBytes   = std::max (1u, rowBytes);
    m_slotBytes  = (m_boxBytes + m_rowBytes - 1) / m_rowBytes * m_rowBytes;
    m_labelChars = CountLabelChars (m_slotBytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BoxedHexStream::TryGetBoxOffset
//
////////////////////////////////////////////////////////////////////////////////

bool BoxedHexStream::TryGetBoxOffset (uint64_t offset, uint32_t & outBox, uint32_t & outAt) const
{
    uint64_t  box = offset / m_slotBytes;
    uint64_t  at  = offset % m_slotBytes;



    if (box >= m_boxCount || at >= m_boxBytes)
    {
        return false;
    }

    outBox = (uint32_t) box;
    outAt  = (uint32_t) at;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BoxedHexStream::SetBox
//
////////////////////////////////////////////////////////////////////////////////

void BoxedHexStream::SetBox (uint32_t box, std::span<const Byte> bytes, std::span<const uint8_t> marks)
{
    Box  * entry = nullptr;



    if (box >= m_boxCount)
    {
        return;
    }

    entry = &m_boxes[box];

    entry->bytes.assign (m_boxBytes, 0);
    entry->marks.assign (m_boxBytes, 0);

    std::copy_n (bytes.begin(), std::min (bytes.size(), (size_t) m_boxBytes), entry->bytes.begin());
    std::copy_n (marks.begin(), std::min (marks.size(), (size_t) m_boxBytes), entry->marks.begin());
}





////////////////////////////////////////////////////////////////////////////////
//
//  BoxedHexStream::GetBoxAt
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BoxedHexStream::GetBoxAt (uint64_t offset) const
{
    uint64_t  box = offset / m_slotBytes;



    return (uint32_t) std::min (box, (uint64_t) (m_boxCount > 0 ? m_boxCount - 1 : 0));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BoxedHexStream::FindBox
//
//  The box with the region id nearest the box last read.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BoxedHexStream::FindBox (uint16_t region) const
{
    int64_t  base = (int64_t) m_lastBox - (int64_t) (m_lastBox % kRegionSpan) + (int64_t) region - 1;
    int64_t  best = base;



    for (int64_t candidate : { base - (int64_t) kRegionSpan, base + (int64_t) kRegionSpan })
    {
        if (candidate >= 0 && candidate < (int64_t) m_boxCount && std::llabs (candidate - (int64_t) m_lastBox) < std::llabs (best - (int64_t) m_lastBox))
        {
            best = candidate;
        }
    }

    return (uint32_t) std::max<int64_t> (0, best);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BoxedHexStream::FindEntry
//
//  The box's bytes and marks, or null for a box not copied in. The box last
//  found is checked first, as a row's bytes are all in one box. The pointer
//  stays valid when a box is inserted; clearing the boxes resets it.
//
////////////////////////////////////////////////////////////////////////////////

const BoxedHexStream::Box * BoxedHexStream::FindEntry (uint32_t box) const
{
    if (m_foundEntry == nullptr || m_foundBox != box)
    {
        auto  found = m_boxes.find (box);



        m_foundBox   = box;
        m_foundEntry = (found != m_boxes.end()) ? &found->second : nullptr;
    }

    return m_foundEntry;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BoxedHexStream::ReadBytes
//
//  A box not copied in reads as zeros, and its bytes are absent, as are the
//  bytes past a box's last one.
//
////////////////////////////////////////////////////////////////////////////////

void BoxedHexStream::ReadBytes (uint64_t offset, std::span<uint8_t> out) const
{
    for (size_t i = 0; i < out.size(); i++)
    {
        uint64_t     at    = offset + i;
        uint64_t     in    = at % m_slotBytes;
        const Box  * found = FindEntry ((uint32_t) (at / m_slotBytes));



        out[i] = (found != nullptr && in < m_boxBytes) ? found->bytes[in] : 0;
    }

    m_lastBox = (uint32_t) (offset / m_slotBytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BoxedHexStream::ReadMarks
//
////////////////////////////////////////////////////////////////////////////////

void BoxedHexStream::ReadMarks (uint64_t offset, std::span<uint8_t> out) const
{
    for (size_t i = 0; i < out.size(); i++)
    {
        uint64_t     at    = offset + i;
        uint64_t     in    = at % m_slotBytes;
        const Box  * found = FindEntry ((uint32_t) (at / m_slotBytes));



        out[i] = (found != nullptr && in < m_boxBytes) ? found->marks[in] : m_absentMark;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BoxedHexStream::ReadRegions
//
////////////////////////////////////////////////////////////////////////////////

void BoxedHexStream::ReadRegions (uint64_t offset, std::span<uint16_t> out) const
{
    for (size_t i = 0; i < out.size(); i++)
    {
        out[i] = ToRegion ((uint32_t) ((offset + i) / m_slotBytes));
    }

    m_lastBox = (uint32_t) (offset / m_slotBytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BoxedHexStream::TryGetRegionStyle
//
////////////////////////////////////////////////////////////////////////////////

bool BoxedHexStream::TryGetRegionStyle (uint16_t region, uint32_t & outArgb, std::wstring & outLabel) const
{
    uint32_t  box = FindBox (region);



    if (region == 0 || region == kRegionUnknown || box >= m_boxCount)
    {
        return false;
    }

    outArgb  = m_style ? m_style (box).argb : 0;
    outLabel = m_label ? m_label (box) : std::wstring();

    return outArgb != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BoxedHexStream::TryGetShortRegionLabel
//
////////////////////////////////////////////////////////////////////////////////

bool BoxedHexStream::TryGetShortRegionLabel (uint16_t region, std::wstring & outLabel) const
{
    uint32_t  box = FindBox (region);



    if (region == 0 || region == kRegionUnknown || box >= m_boxCount || !m_shortLabel)
    {
        return false;
    }

    outLabel = m_shortLabel (box);

    return !outLabel.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BoxedHexStream::IsRegionRaised
//
////////////////////////////////////////////////////////////////////////////////

bool BoxedHexStream::IsRegionRaised (uint16_t region) const
{
    return region != 0 && region != kRegionUnknown && m_style && m_style (FindBox (region)).isRaised;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BoxedHexStream::IsByteAbsent
//
////////////////////////////////////////////////////////////////////////////////

bool BoxedHexStream::IsByteAbsent (uint64_t offset) const
{
    const Box  * found = FindEntry ((uint32_t) (offset / m_slotBytes));
    uint64_t     in    = offset % m_slotBytes;



    if (found == nullptr || in >= m_boxBytes)
    {
        return true;
    }

    return m_absentMark != 0 && found->marks[in] == m_absentMark;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BoxedHexStream::TryGetRowLabel
//
//  A row's offset in its box, in hex, so every box's rows start at 000.
//
////////////////////////////////////////////////////////////////////////////////

bool BoxedHexStream::TryGetRowLabel (uint64_t offset, std::wstring & outLabel) const
{
    uint64_t  at     = offset % m_slotBytes;
    int       digits = GetRowLabelChars();



    outLabel.resize ((size_t) digits);

    for (int index = digits - 1; index >= 0; index--, at >>= 4)
    {
        outLabel[(size_t) index] = L"0123456789ABCDEF"[at & 0xF];
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BoxedHexStream::CountLabelChars
//
//  The hex digits of a box's last offset, and at least three, so the
//  offset column is no wider than its labels.
//
////////////////////////////////////////////////////////////////////////////////

int BoxedHexStream::CountLabelChars (uint32_t slotBytes)
{
    constexpr int  kLeastDigits = 3;



    int       digits = 0;
    uint32_t  last   = slotBytes > 0 ? slotBytes - 1 : 0;



    for ( ; last != 0; last >>= 4)
    {
        digits++;
    }

    return std::max (digits, kLeastDigits);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BoxedHexStream::GetRegionLabelArgb
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BoxedHexStream::GetRegionLabelArgb (uint16_t region, uint32_t outlineArgb) const
{
    uint32_t  argb = (m_style && region != 0 && region != kRegionUnknown) ? m_style (FindBox (region)).labelArgb : 0;



    return argb != 0 ? argb : outlineArgb;
}
