#include "Pch.h"

#include "Ui/Debugger/Panes/MemoryEditModel.h"
#include "Ui/Debugger/UndoText.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryEditModel::SetContents
//
////////////////////////////////////////////////////////////////////////////////

void MemoryEditModel::SetContents (Word first, std::vector<std::optional<Byte>> bytes, std::vector<MemoryRegion> regions)
{
    ByteChanges::Seen  seen;



    //  Compared with what the snapshots read, not with what an edit put on
    //  screen at once, so an edit shows in the changed color as a step does.
    for (size_t i = 0; i < bytes.size(); i++)
    {
        if (bytes[i].has_value())
        {
            seen.push_back ({ (Word) ((first + i) & 0xFFFF), *bytes[i] });
        }
    }

    m_changes.Update (m_isPaused, m_cycles, seen);

    if (m_keptBytes.empty())
    {
        m_keptBytes.resize   ((size_t) kAddressSpace);
        m_keptRegions.resize ((size_t) kAddressSpace, 0);
    }

    for (size_t i = 0; i < bytes.size() && i < regions.size(); i++)
    {
        size_t  address = (size_t) ((first + i) & 0xFFFF);

        m_keptBytes[address]   = bytes[i];
        m_keptRegions[address] = (uint8_t) ((uint8_t) regions[i] + 1);
    }

    m_first   = first;
    m_bytes   = std::move (bytes);
    m_regions = std::move (regions);

    ConfirmStep();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryEditModel::Clear
//
////////////////////////////////////////////////////////////////////////////////

void MemoryEditModel::Clear()
{
    m_bytes.clear();
    m_regions.clear();
    m_keptBytes.clear();
    m_keptRegions.clear();
    m_changes.Clear();
    m_unconfirmed.reset();

    ClearComparison();
    ClearHistory();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryEditModel::TryGetKnown
//
//  The current read first, since an edit shows there at once; then whatever
//  an earlier read left.
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryEditModel::TryGetKnown (Word address, std::optional<Byte> & outByte, MemoryRegion & outRegion) const
{
    size_t  index = 0;



    if (TryGetShown (address, index) && index < m_regions.size())
    {
        outByte   = m_bytes[index];
        outRegion = m_regions[index];
        return true;
    }

    if (address >= m_keptRegions.size() || m_keptRegions[address] == 0)
    {
        return false;
    }

    outByte   = m_keptBytes[address];
    outRegion = (MemoryRegion) (m_keptRegions[address] - 1);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryEditModel::TryGetShown
//
//  Where address sits among the bytes this window was shown, if it does.
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryEditModel::TryGetShown (uint64_t address, size_t & outIndex) const
{
    bool  shown = address >= m_first && address - m_first < m_bytes.size();



    outIndex = shown ? (size_t) (address - m_first) : 0;
    return shown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryEditModel::IsShownWhole
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryEditModel::IsShownWhole (Word address, size_t count) const
{
    size_t  index = 0;



    for (size_t i = 0; i < count; i++)
    {
        if (!TryGetShown ((Word) (address + i), index) || !m_bytes[index].has_value())
        {
            return false;
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryEditModel::ConfirmStep
//
//  Once a read has every byte of the unconfirmed step: memory equal to the
//  bytes the step sent confirms it; memory equal to the bytes from before
//  the step is a read taken before the patch ran, so the next read is
//  checked instead; anything else is memory that changed after the read the
//  step was checked against, which the session does not write over, so the
//  step goes back to the list it came from.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryEditModel::ConfirmStep()
{
    size_t                     index    = 0;
    bool                       isSent   = true;
    bool                       isBefore = true;
    std::vector<Edit>        * from     = nullptr;
    std::vector<Edit>        * to       = nullptr;



    if (!m_unconfirmed.has_value() || !IsShownWhole (m_unconfirmed->address, m_unconfirmed->sent.size()))
    {
        return;
    }

    for (size_t i = 0; i < m_unconfirmed->sent.size(); i++)
    {
        (void) TryGetShown ((Word) (m_unconfirmed->address + i), index);

        isSent   = isSent   && *m_bytes[index] == m_unconfirmed->sent[i];
        isBefore = isBefore && *m_bytes[index] == m_unconfirmed->before[i];
    }

    if (isBefore && !isSent)
    {
        return;
    }

    from = m_unconfirmed->isUndo ? &m_history : &m_redo;
    to   = m_unconfirmed->isUndo ? &m_redo    : &m_history;

    if (!isSent && !to->empty() && to->back().address == m_unconfirmed->address)
    {
        from->push_back (std::move (to->back()));
        to->pop_back();
    }

    m_unconfirmed.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryEditModel::TryGetRegion
//
////////////////////////////////////////////////////////////////////////////////

std::optional<MemoryRegion> MemoryEditModel::TryGetRegion (Word address) const
{
    std::optional<MemoryRegion>  region;
    size_t                       index = 0;



    if (TryGetShown (address, index) && index < m_regions.size())
    {
        region = m_regions[index];
    }

    return region;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryEditModel::GetHistoryText
//
////////////////////////////////////////////////////////////////////////////////

std::string MemoryEditModel::GetHistoryText() const
{
    std::string  text;



    for (const std::vector<Edit> * edits : { &m_history, &m_redo })
    {
        text += (edits == &m_redo) ? "|" : "";

        for (size_t i = 0; i < edits->size(); i++)
        {
            const Edit  & edit = (*edits)[i];

            text += std::format ("{}{:04X}:{}:{}", (i == 0) ? "" : ",", edit.address, UndoText::FormatBytes (edit.replaced), UndoText::FormatBytes (edit.written));
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryEditModel::SetHistoryText
//
////////////////////////////////////////////////////////////////////////////////

void MemoryEditModel::SetHistoryText (const std::string & text)
{
    std::vector<std::string>  lists = UndoText::Split (text, '|');



    ClearHistory();

    if (lists.size() != 2)
    {
        return;
    }

    for (size_t list = 0; list < 2; list++)
    {
        for (const std::string & field : UndoText::Split (lists[list], ','))
        {
            std::vector<std::string>  values  = UndoText::Split (field, ':');
            uint32_t                  address = 0;
            Edit                      edit;

            if (values.size() != 3 || !UndoText::TryParseHex (values[0], address) || !UndoText::TryParseBytes (values[1], edit.replaced) ||
                !UndoText::TryParseBytes (values[2], edit.written) || edit.replaced.size() != edit.written.size() || edit.written.empty())
            {
                ClearHistory();
                return;
            }

            edit.address = (Word) address;
            ((list == 0) ? m_history : m_redo).push_back (std::move (edit));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryEditModel::ReadBytes
//
////////////////////////////////////////////////////////////////////////////////

void MemoryEditModel::ReadBytes (uint64_t offset, std::span<uint8_t> out) const
{
    std::optional<Byte>  value;
    MemoryRegion         region = MemoryRegion::MainRam;



    for (size_t i = 0; i < out.size(); i++)
    {
        Word  address = GetAddressOf (offset + i);
        auto  other   = m_others.find (address);

        value.reset();

        out[i] = TryGetKnown (address, value, region) ? value.value_or (0) : 0;

        if (m_showOther && other != m_others.end())
        {
            out[i] = other->second;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryEditModel::ReadMarks
//
//  I/O and ROM each get a mark, so a window can color the bytes an edit
//  cannot reach and the ones it patches rather than writes. A byte that
//  changed since the last read is marked so above either. Outside the current
//  read a byte keeps the mark the last read to reach it gave, so the marks
//  come with the values in the same paint; a byte no read has reached is
//  marked unread rather than drawn as plain RAM.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryEditModel::ReadMarks (uint64_t offset, std::span<uint8_t> out) const
{
    size_t               index  = 0;
    std::optional<Byte>  value;
    MemoryRegion         region = MemoryRegion::MainRam;



    for (size_t i = 0; i < out.size(); i++)
    {
        Word  address = GetAddressOf (offset + i);

        out[i] = kMarkNone;

        if (m_others.contains (address))
        {
            out[i] = kMarkDiffers;
            continue;
        }

        if (TryGetShown (address, index) && m_changes.IsChanged (address))
        {
            out[i] = kMarkChanged;
            continue;
        }

        if (!TryGetKnown (address, value, region))
        {
            out[i] = kMarkUnread;
            continue;
        }

        switch (region)
        {
        case MemoryRegion::Io:      out[i] = kMarkIo;  break;
        case MemoryRegion::Rom:
        case MemoryRegion::SlotRom: out[i] = kMarkRom; break;
        default:                                        break;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryEditModel::WriteBytes
//
//  Every byte must have been shown and must not be I/O, or none is written.
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryEditModel::WriteBytes (uint64_t offset, std::span<const uint8_t> bytes) const
{
    Edit    edit;
    size_t  index = 0;



    edit.address = GetAddressOf (offset);

    for (size_t i = 0; i < bytes.size(); i++)
    {
        if (!TryGetShown (GetAddressOf (offset + i), index) || !m_bytes[index].has_value() ||
            (index < m_regions.size() && m_regions[index] == MemoryRegion::Io))
        {
            return false;
        }

        edit.replaced.push_back (*m_bytes[index]);
    }

    for (size_t i = 0; i < bytes.size(); i++)
    {
        (void) TryGetShown (GetAddressOf (offset + i), index);
        m_bytes[index] = bytes[i];
    }

    edit.written.assign (bytes.begin(), bytes.end());
    SendPatch (edit.address, bytes);
    m_history.push_back (std::move (edit));
    m_redo.clear();

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryEditModel::TryGetByteTip
//
//  The byte's address, which the view's own offset column gives only for the
//  first byte of each row, and its symbol, then what its color means, as its
//  mark says: changed, I/O or ROM. Plain RAM has no color and no word. Below
//  them, a byte read has its value in hex, in decimal and as a character, and
//  its region.
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryEditModel::TryGetByteTip (uint64_t offset, std::wstring & tip) const
{
    static constexpr Byte  kLowSeven  = 0x7F;
    static constexpr Byte  kFirstChar = 0x20;
    uint8_t                mark       = kMarkNone;
    Word                   address    = GetAddressOf (offset);
    std::optional<Byte>    value;
    MemoryRegion           region     = MemoryRegion::MainRam;
    std::wstring           detail;
    std::wstring           label;



    ReadMarks (offset, std::span<uint8_t> (&mark, 1));

    tip = std::format (L"${:04X}", address);

    if (m_symbols != nullptr)
    {
        auto  found = std::ranges::find_if (*m_symbols, [address] (const SymbolInfo & symbol) { return !symbol.isConstant && symbol.address == address; });

        if (found != m_symbols->end())
        {
            tip += L"  " + TextEncoding::NarrowToWide (found->name);
        }
    }

    if (TryGetKnown (address, value, region))
    {
        if (value.has_value())
        {
            Byte  low = (Byte) (*value & kLowSeven);

            detail = std::format (L"${:02X}  {}", *value, *value);

            if (low >= kFirstChar && low < kLowSeven)
            {
                detail += std::format (L"  '{}'", (wchar_t) low);
            }
        }

        label   = MemoryRegionKeys::GetLabel (GetRegionKey (region, address), m_slotCards, m_machineId);
        detail += (detail.empty() ? L"" : L"\n") + (label.empty() ? std::wstring (L"Main RAM") : label);
    }

    switch (mark)
    {
    case kMarkChanged: tip += L"  changed";      break;
    case kMarkIo:      tip += L"  I/O";          break;
    case kMarkRom:     tip += L"  ROM";          break;
    case kMarkUnread:  tip += L"  not read yet"; break;
    case kMarkDiffers: tip += std::format (L"  differs: the other range has ${:02X}", m_others.at (GetAddressOf (offset))); break;
    default:                                     break;
    }

    if (!detail.empty())
    {
        tip += L"\n" + detail;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryEditModel::ReadRegions
//
//  The region of each byte as the last read to reach it gave it, so a window
//  scrolled past its read keeps the outlines it was shown there; a byte no
//  read has reached is unknown. The system ROM is split into its parts, so
//  each is outlined and labeled apart.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryEditModel::ReadRegions (uint64_t offset, std::span<uint16_t> out) const
{
    std::optional<Byte>  value;
    MemoryRegion         region = MemoryRegion::MainRam;



    for (size_t i = 0; i < out.size(); i++)
    {
        Word  address = GetAddressOf (offset + i);

        out[i] = TryGetKnown (address, value, region) ? GetRegionKey (region, address) : kRegionUnknown;

        if (out[i] == kRegionRom)
        {
            out[i] = MemoryRegionKeys::GetRomPartKey (m_machineId, address);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryEditModel::TryGetRegionStyle
//
//  A slot's ROM and expansion ROM are outlined in ROM's color and a slot's
//  I/O in I/O's, as their bytes are drawn, and a slot's ranges are labeled
//  with its card.
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryEditModel::TryGetRegionStyle (uint16_t region, uint32_t & outArgb, std::wstring & outLabel) const
{
    outLabel = MemoryRegionKeys::GetLabel (region, m_slotCards, m_machineId);
    outArgb  = MemoryRegionKeys::GetColor (region, m_regionColors);

    return !outLabel.empty() && outArgb != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryEditModel::Undo
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryEditModel::Undo (std::optional<Word> & outChanged)
{
    Edit  edit;



    outChanged.reset();

    if (!CanUndo())
    {
        return false;
    }

    outChanged = FindChanged (m_history.back().address, m_history.back().written);

    if (outChanged.has_value())
    {
        m_history.pop_back();
        return false;
    }

    edit = std::move (m_history.back());
    m_history.pop_back();

    m_unconfirmed = IsShownWhole (edit.address, edit.written.size()) ? std::nullopt
                                                                     : std::optional<Unconfirmed> ({ true, edit.address, edit.replaced, edit.written });

    ShowWritten (edit.address, edit.replaced);
    SendPatch   (edit.address, edit.replaced, edit.written);
    m_redo.push_back (std::move (edit));

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryEditModel::Redo
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryEditModel::Redo (std::optional<Word> & outChanged)
{
    Edit  edit;



    outChanged.reset();

    if (!CanRedo())
    {
        return false;
    }

    outChanged = FindChanged (m_redo.back().address, m_redo.back().replaced);

    if (outChanged.has_value())
    {
        m_redo.pop_back();
        return false;
    }

    edit = std::move (m_redo.back());
    m_redo.pop_back();

    m_unconfirmed = IsShownWhole (edit.address, edit.replaced.size()) ? std::nullopt
                                                                      : std::optional<Unconfirmed> ({ false, edit.address, edit.written, edit.replaced });

    ShowWritten (edit.address, edit.written);
    SendPatch   (edit.address, edit.written, edit.replaced);
    m_history.push_back (std::move (edit));

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryEditModel::FindChanged
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> MemoryEditModel::FindChanged (Word address, const std::vector<Byte> & required) const
{
    std::optional<Byte>  value;
    MemoryRegion         region = MemoryRegion::MainRam;



    for (size_t i = 0; i < required.size(); i++)
    {
        Word  at = (Word) (address + i);

        if (TryGetKnown (at, value, region) && value.has_value() && *value != required[i])
        {
            return at;
        }
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryEditModel::ShowWritten
//
////////////////////////////////////////////////////////////////////////////////

void MemoryEditModel::ShowWritten (Word address, const std::vector<Byte> & bytes)
{
    size_t  index = 0;



    for (size_t i = 0; i < bytes.size(); i++)
    {
        Word  at = (Word) (address + i);

        if (TryGetShown (at, index))
        {
            m_bytes[index] = bytes[i];
        }

        if (at < m_keptRegions.size() && m_keptRegions[at] != 0)
        {
            m_keptBytes[at] = bytes[i];
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryEditModel::SendPatch
//
////////////////////////////////////////////////////////////////////////////////

void MemoryEditModel::SendPatch (Word address, std::span<const Byte> bytes, std::span<const Byte> required) const
{
    if (m_onPatch)
    {
        m_onPatch (address, bytes, required);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryEditModel::GetUndoText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring MemoryEditModel::GetUndoText() const
{
    return m_history.empty() ? std::wstring() : ByteChanges::GetEditText (m_history.back().address, m_history.back().written.size());
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryEditModel::GetRedoText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring MemoryEditModel::GetRedoText() const
{
    return m_redo.empty() ? std::wstring() : ByteChanges::GetEditText (m_redo.back().address, m_redo.back().written.size());
}
