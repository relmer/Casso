#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/ILogHexRows.h"
#include "Ui/Debugger/Panes/LogBlockFields.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexSource
//
//  The bytes of some of a log's rows, one row's after another's, for a hex
//  view. The rows' bytes are shared, not copied. The fields of a block or a
//  sector whose place on its disk is known are in labeled boxes, found once
//  the view draws them, and a file's data in one box with its path.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class LogHexSource : public IDxuiHexSource
{
public:
    using Bytes = ILogHexRows::Bytes;
    using Part  = ILogHexRows::Part;

    //  The function that returns a box's color, by its index.
    using ColorFn = std::function<uint32_t (size_t color)>;
    void  SetColorFn (ColorFn color) { m_color = std::move (color); }

    //  Replaces the bytes; false when they are the ones it already had. Parts
    //  with no bytes are omitted.
    bool      SetParts          (const std::vector<Part> & parts);

    uint64_t  GetByteCount      () const override { return m_count; }
    void      ReadBytes         (uint64_t offset, std::span<uint8_t> out) const override;
    void      ReadRegions       (uint64_t offset, std::span<uint16_t> out) const override;
    bool      TryGetRegionStyle (uint16_t region, uint32_t & outArgb, std::wstring & outLabel) const override;
    bool      TryGetByteTip     (uint64_t offset, std::wstring & tip) const override;

private:
    //  One block's bytes, or all of a row's when its blocks aren't known.
    struct Unit
    {
        uint64_t  offset = 0;
        size_t    from   = 0;     // in the row's bytes
        size_t    size   = 0;
        Bytes     bytes;
        LogBlock  block;
        uint16_t  region = 0;     // the first of its boxes', or 0 for none

        mutable std::unique_ptr<LogBlockFields>  fields;

        std::span<const Byte>   GetBytes  () const { return std::span<const Byte> (*bytes).subspan (from, size); }
        const LogBlockFields  & GetFields () const;
    };

    struct Style
    {
        std::wstring  label;
        size_t        color = 0;
    };

    void  AddPart    (const Part & part);
    void  SetRegions ();

    //  Calls `use` with each unit that has bytes in the range, the first of
    //  them in the unit, how many, and their place in the range.
    template <typename Use>
    void  ForEachUnit (uint64_t offset, size_t count, Use use) const;

    std::vector<Part>  m_parts;
    std::vector<Unit>  m_units;
    uint64_t           m_count = 0;
    ColorFn            m_color;

    //  The boxes the view has read, by region.
    mutable std::unordered_map<uint16_t, Style>  m_styles;
};
