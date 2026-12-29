#include "Pch.h"

#include "Ui/Debugger/Panes/LogHexSource.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexSource::Unit::GetFields
//
////////////////////////////////////////////////////////////////////////////////

const LogBlockFields & LogHexSource::Unit::GetFields() const
{
    if (fields == nullptr)
    {
        fields = std::make_unique<LogBlockFields> (block, GetBytes());
    }

    return *fields;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexSource::SetParts
//
////////////////////////////////////////////////////////////////////////////////

bool LogHexSource::SetParts (const std::vector<Part> & parts)
{
    std::vector<Part>  next;



    std::ranges::copy_if (parts, std::back_inserter (next), [] (const Part & part) { return part.bytes != nullptr && !part.bytes->empty(); });

    if (next == m_parts)
    {
        return false;
    }

    m_parts = std::move (next);
    m_count = 0;
    m_units.clear();
    m_styles.clear();

    for (const Part & part : m_parts)
    {
        AddPart (part);
    }

    SetRegions();

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexSource::AddPart
//
////////////////////////////////////////////////////////////////////////////////

void LogHexSource::AddPart (const Part & part)
{
    size_t  from = 0;
    size_t  size = 0;



    for (size_t i = 0; i < std::max<size_t> (part.blocks.size(), 1) && from < part.bytes->size(); i++)
    {
        size = part.bytes->size() - from;
        size = (part.blocks.size() > 1) ? std::min<size_t> (size, part.blocks[i].GetSize()) : size;

        m_units.push_back ({ m_count, from, size, part.bytes, part.blocks.empty() ? LogBlock() : part.blocks[i] });

        m_count += size;
        from    += size;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexSource::SetRegions
//
//  Data of the same file one after another is one region. Every other block
//  has numbers for the most boxes one can have, and they start again past the
//  last number, far below what the view can have on screen.
//
////////////////////////////////////////////////////////////////////////////////

void LogHexSource::SetRegions()
{
    uint32_t      next     = 1;
    const Unit  * previous = nullptr;



    for (Unit & unit : m_units)
    {
        bool  isData = unit.block.structure == BlockStructure::FileData;
        bool  isSame = isData && previous != nullptr && previous->block.structure == BlockStructure::FileData && previous->block.path == unit.block.path;

        if (isSame)
        {
            unit.region = previous->region;
        }
        else if (unit.block.structure != BlockStructure::None)
        {
            next        = (next + LogBlockFields::kMaxBoxes >= kRegionUnknown) ? 1 : next;
            unit.region = (uint16_t) next;
            next       += (uint32_t) LogBlockFields::kMaxBoxes;
        }

        previous = &unit;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexSource::ForEachUnit
//
////////////////////////////////////////////////////////////////////////////////

template <typename Use>
void LogHexSource::ForEachUnit (uint64_t offset, size_t count, Use use) const
{
    std::vector<Unit>::const_iterator  unit = std::ranges::upper_bound (m_units, offset, {}, &Unit::offset);
    size_t                             done = 0;
    size_t                             from = 0;
    size_t                             take = 0;



    if (offset >= m_count)
    {
        return;
    }

    for (--unit; unit != m_units.end() && done < count; ++unit)
    {
        from = (size_t) (offset + done - unit->offset);
        take = std::min (count - done, unit->size - from);

        use (*unit, from, take, done);

        done += take;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexSource::ReadBytes
//
////////////////////////////////////////////////////////////////////////////////

void LogHexSource::ReadBytes (uint64_t offset, std::span<uint8_t> out) const
{
    std::ranges::fill (out, uint8_t (0));

    ForEachUnit (offset, out.size(), [&out] (const Unit & unit, size_t from, size_t take, size_t done)
    {
        std::ranges::copy (unit.GetBytes().subspan (from, take), out.begin() + (ptrdiff_t) done);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexSource::ReadRegions
//
////////////////////////////////////////////////////////////////////////////////

void LogHexSource::ReadRegions (uint64_t offset, std::span<uint16_t> out) const
{
    std::ranges::fill (out, uint16_t (0));

    ForEachUnit (offset, out.size(), [this, &out] (const Unit & unit, size_t from, size_t take, size_t done)
    {
        if (unit.region == 0)
        {
            return;
        }

        const std::vector<LogBlockFields::Box>  & boxes = unit.GetFields().GetBoxes();

        for (size_t i = 0; i < boxes.size(); i++)
        {
            size_t    first  = std::max<size_t> (boxes[i].offset, from);
            size_t    last   = std::min<size_t> (boxes[i].end, from + take);
            uint16_t  region = (uint16_t) (unit.region + i);

            if (first < last)
            {
                std::fill (out.begin() + (ptrdiff_t) (done + first - from), out.begin() + (ptrdiff_t) (done + last - from), region);
                m_styles[region] = { boxes[i].label, boxes[i].color };
            }
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexSource::TryGetRegionStyle
//
////////////////////////////////////////////////////////////////////////////////

bool LogHexSource::TryGetRegionStyle (uint16_t region, uint32_t & outArgb, std::wstring & outLabel) const
{
    std::unordered_map<uint16_t, Style>::const_iterator  found = m_styles.find (region);



    if (found == m_styles.end() || !m_color)
    {
        return false;
    }

    outArgb  = m_color (found->second.color);
    outLabel = found->second.label;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexSource::TryGetByteTip
//
////////////////////////////////////////////////////////////////////////////////

bool LogHexSource::TryGetByteTip (uint64_t offset, std::wstring & tip) const
{
    tip.clear();

    ForEachUnit (offset, 1, [&tip] (const Unit & unit, size_t from, size_t, size_t) { tip = unit.GetFields().GetTip ((uint32_t) from); });

    return !tip.empty();
}
