#include "Pch.h"

#include "Ui/Debugger/Panes/LogBlockFields.h"

#include "Core/TextEncoding.h"
#include "Debugger/DiskLogicalMap.h"
#include "Devices/Disk/Inspector/Blocks/Dos33SectorLayout.h"
#include "Devices/Disk/Inspector/Blocks/ProDosBlockLayout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LogBlockFields::LogBlockFields
//
////////////////////////////////////////////////////////////////////////////////

LogBlockFields::LogBlockFields (const LogBlock & block, std::span<const Byte> bytes) :
    m_shift ((block.half == 1) ? LogBlock::kSectorBytes : 0),
    m_size  ((uint32_t) bytes.size()),
    m_place (block.place)
{
    if (block.structure == BlockStructure::None)
    {
        return;
    }

    if (block.structure == BlockStructure::FileData)
    {
        m_boxes.push_back ({ 0, m_size, TextEncoding::NarrowToWide (block.path), kData });
        return;
    }

    ReadFields (block, bytes);
    AddBoxes   (block);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogBlockFields::ReadFields
//
//  The Disk Inspector's fields of the structure, from a map with this block
//  alone, so none of the fields is a link. The bytes of a half that wasn't
//  read are zero.
//
////////////////////////////////////////////////////////////////////////////////

void LogBlockFields::ReadFields (const LogBlock & block, std::span<const Byte> bytes)
{
    std::vector<Byte>  whole (block.IsDos33() ? LogBlock::kSectorBytes : LogBlock::kBlockBytes, 0);
    BlockMap           map;



    std::copy_n (bytes.begin(), std::min<size_t> (bytes.size(), whole.size() - m_shift), whole.begin() + (ptrdiff_t) m_shift);

    if (block.half != LogBlock::kWhole && block.other != nullptr)
    {
        std::copy_n (block.other->begin(), std::min<size_t> (block.other->size(), LogBlock::kSectorBytes), whole.begin() + (ptrdiff_t) (LogBlock::kSectorBytes - m_shift));
    }

    map.blocks.resize (1);
    map.blocks[0].structure = block.structure;
    map.blocks[0].node      = block.node;

    if (block.IsDos33())
    {
        Dos33SectorLayout::Annotate (map, 0, DiskLogicalMap::kSectorsPerTrack, whole, m_fields);
    }
    else
    {
        ProDosBlockLayout::Annotate (map, 0, whole, m_fields);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogBlockFields::MakeBox
//
//  A field's label begins with what it is a field of, "Entry 2 NET: file
//  type", and the box's is "Entry 2: NET". A pointer to the next block has two
//  bytes, so its box has a word that fits over them.
//
////////////////////////////////////////////////////////////////////////////////

LogBlockFields::Box LogBlockFields::MakeBox (const LogBlock & block, const BlockField & field)
{
    static constexpr uint32_t           kFirstPair = 0x0C;
    static constexpr std::wstring_view  kFinder    = L"Finder information";
    static constexpr std::wstring_view  kEntryWord = L"Entry ";
    size_t                              colon      = field.label.find (L": ");
    size_t                              name       = std::wstring::npos;
    bool                                isEntry    = field.label.starts_with (kEntryWord);
    Box                                 box        = { field.offset, field.offset + field.length, field.label.substr (0, colon), isEntry ? kEntry : kHead };



    if (block.structure == BlockStructure::ProDosIndex || block.structure == BlockStructure::ProDosMasterIndex)
    {
        box.label = L"Block numbers, low bytes";
        box.color = kEntry;
    }
    else if (block.structure == BlockStructure::Dos33TsList && field.offset >= kFirstPair)
    {
        box.label = L"Tracks and sectors";
        box.color = kEntry;
    }
    else if (field.label.starts_with (kFinder))
    {
        box.label = kFinder;
    }
    else if (field.label.starts_with (L"Previous "))
    {
        box.label = L"Prev";
        box.color = kLink;
    }
    else if (field.label.starts_with (L"Next "))
    {
        box.label = L"Next";
        box.color = kLink;
    }
    else if (block.structure == BlockStructure::Dos33TsList)
    {
        box.label = L"Offset";
    }
    else if (isEntry && !block.IsDos33())
    {
        name = box.label.find (L' ', kEntryWord.size());

        if (name != std::wstring::npos)
        {
            box.label.insert (name, L":");
        }
    }

    return box;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogBlockFields::AddBoxes
//
//  Fields one after another with the same label are in one box, from the
//  first to the last of them. The boxes are then cut to the half of the block
//  the bytes are.
//
////////////////////////////////////////////////////////////////////////////////

void LogBlockFields::AddBoxes (const LogBlock & block)
{
    bool  isIndex = block.structure == BlockStructure::ProDosIndex || block.structure == BlockStructure::ProDosMasterIndex;



    for (const BlockField & field : m_fields)
    {
        Box  box = MakeBox (block, field);

        if (m_boxes.empty() || m_boxes.back().label != box.label)
        {
            m_boxes.push_back (box);
        }

        m_boxes.back().end = box.end;
    }

    if (isIndex && !m_boxes.empty())
    {
        m_boxes.push_back ({ m_boxes.back().offset + LogBlock::kSectorBytes, m_boxes.back().end + LogBlock::kSectorBytes, L"Block numbers, high bytes", kLink });
    }

    if (block.structure == BlockStructure::Dos33Catalog)
    {
        AddFileNames();
    }

    for (Box & box : m_boxes)
    {
        box.offset = std::max (box.offset, m_shift) - m_shift;
        box.end    = std::min (std::max (box.end, m_shift) - m_shift, m_size);
    }

    std::erase_if (m_boxes, [] (const Box & box) { return box.offset >= box.end; });

    if (m_boxes.size() > kMaxBoxes)
    {
        m_boxes.resize (kMaxBoxes);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogBlockFields::AddFileNames
//
//  A DOS 3.3 catalog entry's box has the file's name too, as a ProDOS
//  entry's has from its fields' labels.
//
////////////////////////////////////////////////////////////////////////////////

void LogBlockFields::AddFileNames()
{
    static constexpr std::wstring_view  kName = L": name";
    std::wstring                        text;



    for (const BlockField & field : m_fields)
    {
        std::vector<Box>::iterator  box = std::ranges::find_if (m_boxes, [&] (const Box & each) { return field.offset >= each.offset && field.offset < each.end; });

        if (!field.label.ends_with (kName) || box == m_boxes.end())
        {
            continue;
        }

        text = field.value.substr (1, field.value.size() - 2);
        text.erase (text.find_last_not_of (L' ') + 1);

        box->label += L": " + text;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogBlockFields::FindBox
//
////////////////////////////////////////////////////////////////////////////////

size_t LogBlockFields::FindBox (uint32_t at) const
{
    std::vector<Box>::const_iterator  found = std::ranges::find_if (m_boxes, [at] (const Box & box) { return at >= box.offset && at < box.end; });



    return (found != m_boxes.end()) ? (size_t) std::distance (m_boxes.begin(), found) : kNoBox;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogBlockFields::GetTip
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LogBlockFields::GetTip (uint32_t at) const
{
    std::wstring                             tip   = m_place;
    std::vector<BlockField>::const_iterator  field = std::ranges::find_if (m_fields, [&] (const BlockField & each) { return each.Contains (at + m_shift); });



    if (field != m_fields.end())
    {
        tip += L"\n" + field->label + (field->value.empty() ? L"" : L": " + field->value);
    }
    else if (m_fields.empty() && !m_boxes.empty())
    {
        tip += (tip.empty() ? L"" : L"\n") + m_boxes.front().label;
    }

    return tip;
}
