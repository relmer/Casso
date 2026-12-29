#include "Pch.h"

#include "Ui/Debugger/Panes/MemoryLogGrouper.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Ui/Debugger/Panes/DeviceLogPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryLogGrouper::FindGroup
//
////////////////////////////////////////////////////////////////////////////////

size_t MemoryLogGrouper::FindGroup (const Rows & rows, size_t index)
{
    const IoEvent  & event = rows[index].event;



    return m_repeats.Add ({ event.address, event.block, event.turnedOn, event.turnedOff, event.length }, index);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryLogGrouper::FormatMap
//
//  Main RAM below $C000 with every switch off, and what differs from it. A
//  bank that reads and writes the same memory is listed once.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring MemoryLogGrouper::FormatMap (uint16_t bits)
{
    using L = IoEventLog;

    auto          isOn     = [bits] (uint16_t bit) { return (bits & bit) != 0; };
    const bool    isAuxLc  = isOn (L::kMapAltZp);
    std::wstring  bank     = std::format (L"{}bank {} at $D000", isAuxLc ? L"auxiliary " : L"", isOn (L::kMapLcBank2) ? 2 : 1);
    std::wstring  text;



    if (isOn (L::kMapRamRd) == isOn (L::kMapRamWrt))
    {
        text = isOn (L::kMapRamRd) ? L"Auxiliary RAM" : L"Main RAM";
    }
    else
    {
        text = isOn (L::kMapRamRd) ? L"Reads auxiliary RAM, writes main" : L"Reads main RAM, writes auxiliary";
    }

    text += isOn (L::kMapAltZp)                              ? L", auxiliary zero page" : L"";
    text += (isOn (L::kMap80Store) && isOn (L::kMapAuxText))  ? L", auxiliary text page" : L"";
    text += (isOn (L::kMap80Store) && isOn (L::kMapAuxHires)) ? L", auxiliary hi-res page" : L"";

    if (isOn (L::kMapLcRead))
    {
        text += L", RAM " + bank + (isOn (L::kMapLcWrite) ? L"" : L", write protected");
    }
    else
    {
        text += L", ROM at $D000" + (isOn (L::kMapLcWrite) ? L", writes go to RAM " + bank.substr (0, bank.find (L" at ")) : std::wstring());
    }

    text += isOn (L::kMapIntCxRom) ? L", internal ROM at $C100" : L"";

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryLogGrouper::AddRowCells
//
////////////////////////////////////////////////////////////////////////////////

void MemoryLogGrouper::AddRowCells (const Rows & rows, size_t index, Cells & out) const
{
    out[DeviceLogPane::kMemory].text = FormatMap (rows[index].event.length);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryLogGrouper::AddGroupCells
//
////////////////////////////////////////////////////////////////////////////////

void MemoryLogGrouper::AddGroupCells (const Rows & rows, size_t first, Cells & out) const
{
    (void) rows;

    out[DeviceLogPane::kEvent].text += std::format (L" ({} times)", DebuggerStatusText::FormatCount (GetCount (first)));
}
