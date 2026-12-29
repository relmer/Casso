#pragma once

#include "Pch.h"

#include "Debugger/Events/DebugLogDelta.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexSource
//
//  The bytes the serial or network log's hex view displays: those of some of
//  the log's rows, one after another. A serial row is one byte, and a
//  network row is what one send or receive had. The bytes are read from the
//  rows, not copied, so the pane builds the source again after its rows are
//  replaced.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class CommHexSource : public IDxuiHexSource
{
public:
    using Rows = std::vector<IoLogRow>;

    enum Mark : uint8_t
    {
        kNoMark,
        kSent,
        kReceived,
        kLost,
    };

    //  Whether a row has bytes: a byte a serial port sent, received or lost,
    //  or a send or a receive that had data.
    static bool  HasBytes (const IoLogRow & row);

    //  The function that returns a line for a byte's tip, by its row, or an
    //  empty string.
    using NoteFn = std::function<std::wstring (size_t row)>;
    void  SetNoteFn (NoteFn note) { m_note = std::move (note); }

    //  The region a row's bytes are in, 0 for none, and a region's color and
    //  label. Bytes next to each other in the same region are in one box.
    using RegionFn = std::function<uint16_t (size_t row)>;
    using StyleFn  = std::function<bool (uint16_t region, uint32_t & outArgb, std::wstring & outLabel)>;
    void  SetRegionFns (RegionFn region, StyleFn style) { m_region = std::move (region); m_style = std::move (style); }

    void  Clear   ();
    void  SetRows (const Rows * rows) { m_rows = rows; }
    void  AddRow  (size_t row);

    //  The row a byte is from, none past the end; and the offset of the first
    //  byte from a row at or after `row`, none with no such row, for a source
    //  whose rows were added in order.
    std::optional<size_t>    GetRowAt    (uint64_t offset) const;
    std::optional<uint64_t>  GetOffsetOf (size_t row) const;

    uint64_t  GetByteCount      () const override { return m_count; }
    void      ReadBytes         (uint64_t offset, std::span<uint8_t> out) const override;
    void      ReadMarks         (uint64_t offset, std::span<uint8_t> out) const override;
    bool      TryGetByteTip     (uint64_t offset, std::wstring & tip) const override;
    void      ReadRegions       (uint64_t offset, std::span<uint16_t> out) const override;
    bool      TryGetRegionStyle (uint16_t region, uint32_t & outArgb, std::wstring & outLabel) const override { return m_style && m_style (region, outArgb, outLabel); }

private:
    struct Segment
    {
        uint64_t  offset = 0;
        size_t    row    = 0;
    };

    //  Calls `use` for each byte at `offset` on, with the byte's row and value,
    //  and its place in the range.
    template <typename Use>
    void  ForEachByte (uint64_t offset, size_t count, Use use) const;

    static std::span<const Byte>  GetBytes (const IoLogRow & row);

    size_t  FindSegment (uint64_t offset) const;

    const Rows            * m_rows  = nullptr;
    std::vector<Segment>    m_segments;
    uint64_t                m_count = 0;
    NoteFn                  m_note;
    RegionFn                m_region;
    StyleFn                 m_style;
};
