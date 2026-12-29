#include "Pch.h"

#include "Ui/Debugger/Panes/CommHexSource.h"
#include "Ui/Debugger/Panes/CommLogPane.h"
#include "Ui/Debugger/Panes/EventLogText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexSource::HasBytes
//
////////////////////////////////////////////////////////////////////////////////

bool CommHexSource::HasBytes (const IoLogRow & row)
{
    bool  isSerial = SerialLogRuns::IsByte (row.event);
    bool  isSocket = row.event.kind == IoEventKind::SocketSent || row.event.kind == IoEventKind::SocketReceived;



    return row.kind == DebugLogRowKind::Event && (isSerial || (isSocket && row.data != nullptr && !row.data->empty()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexSource::GetBytes
//
////////////////////////////////////////////////////////////////////////////////

std::span<const Byte> CommHexSource::GetBytes (const IoLogRow & row)
{
    bool  isSocket = row.event.kind == IoEventKind::SocketSent || row.event.kind == IoEventKind::SocketReceived;



    return isSocket ? std::span<const Byte> (*row.data) : std::span<const Byte> (&row.event.value, 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexSource::Clear
//
////////////////////////////////////////////////////////////////////////////////

void CommHexSource::Clear()
{
    m_segments.clear();
    m_count = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexSource::AddRow
//
////////////////////////////////////////////////////////////////////////////////

void CommHexSource::AddRow (size_t row)
{
    if (m_rows == nullptr || row >= m_rows->size() || !HasBytes ((*m_rows)[row]))
    {
        return;
    }

    m_segments.push_back ({ m_count, row });
    m_count += GetBytes ((*m_rows)[row]).size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexSource::FindSegment
//
//  The segment with the byte at `offset`, which is before the end.
//
////////////////////////////////////////////////////////////////////////////////

size_t CommHexSource::FindSegment (uint64_t offset) const
{
    auto  after = std::ranges::upper_bound (m_segments, offset, {}, &Segment::offset);



    return (size_t) std::distance (m_segments.begin(), after) - 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexSource::GetRowAt
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> CommHexSource::GetRowAt (uint64_t offset) const
{
    if (offset >= m_count)
    {
        return std::nullopt;
    }

    return m_segments[FindSegment (offset)].row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexSource::GetOffsetOf
//
////////////////////////////////////////////////////////////////////////////////

std::optional<uint64_t> CommHexSource::GetOffsetOf (size_t row) const
{
    auto  found = std::ranges::lower_bound (m_segments, row, {}, &Segment::row);



    return (found != m_segments.end()) ? std::optional<uint64_t> (found->offset) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexSource::ForEachByte
//
////////////////////////////////////////////////////////////////////////////////

template <typename Use>
void CommHexSource::ForEachByte (uint64_t offset, size_t count, Use use) const
{
    size_t  segment = 0;
    size_t  done    = 0;
    size_t  at      = 0;



    if (offset >= m_count)
    {
        return;
    }

    segment = FindSegment (offset);
    at      = (size_t) (offset - m_segments[segment].offset);

    for (; segment < m_segments.size() && done < count; segment++, at = 0)
    {
        const IoLogRow         & row   = (*m_rows)[m_segments[segment].row];
        std::span<const Byte>    bytes = GetBytes (row);

        for (; at < bytes.size() && done < count; at++, done++)
        {
            use (row, bytes[at], done);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexSource::ReadBytes
//
////////////////////////////////////////////////////////////////////////////////

void CommHexSource::ReadBytes (uint64_t offset, std::span<uint8_t> out) const
{
    std::ranges::fill (out, uint8_t (0));

    ForEachByte (offset, out.size(), [&out] (const IoLogRow &, Byte value, size_t i) { out[i] = value; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexSource::ReadMarks
//
////////////////////////////////////////////////////////////////////////////////

void CommHexSource::ReadMarks (uint64_t offset, std::span<uint8_t> out) const
{
    std::ranges::fill (out, uint8_t (kNoMark));

    ForEachByte (offset, out.size(), [&out] (const IoLogRow & row, Byte, size_t i)
    {
        bool  isSent = row.event.kind == IoEventKind::SerialSent || row.event.kind == IoEventKind::SocketSent;

        out[i] = isSent ? kSent : (row.event.kind == IoEventKind::SerialOverrun) ? kLost : kReceived;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexSource::ReadRegions
//
////////////////////////////////////////////////////////////////////////////////

void CommHexSource::ReadRegions (uint64_t offset, std::span<uint16_t> out) const
{
    std::ranges::fill (out, uint16_t (0));

    if (!m_region)
    {
        return;
    }

    ForEachByte (offset, out.size(), [this, &out] (const IoLogRow & row, Byte, size_t i) { out[i] = m_region ((size_t) (&row - m_rows->data())); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexSource::TryGetByteTip
//
////////////////////////////////////////////////////////////////////////////////

bool CommHexSource::TryGetByteTip (uint64_t offset, std::wstring & tip) const
{
    std::optional<size_t>  row = GetRowAt (offset);
    std::wstring           note;



    if (!row.has_value())
    {
        return false;
    }

    note = m_note ? m_note (*row) : std::wstring();

    tip = std::format (L"{} {}\nCycle {}", CommLogPane::GetEventName ((*m_rows)[*row].event), EventLogText::FormatTime ((*m_rows)[*row].wallTime), EventLogText::FormatCycle ((*m_rows)[*row].cycle));
    tip += note.empty() ? L"" : L"\n" + note;
    return true;
}
