#include "Pch.h"

#include "Ui/Debugger/Panes/DeviceLogPane.h"
#include "Core/TextEncoding.h"
#include "Debugger/DeviceEventText.h"
#include "Debugger/IoEventLog.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogPane::GetOptionsText
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceLogPane::GetOptionsText() const
{
    return "columnLayout=" + GetColumnsText();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogPane::SetOptionsText
//
////////////////////////////////////////////////////////////////////////////////

void DeviceLogPane::SetOptionsText (const std::string & text)
{
    static constexpr std::string_view  kKey  = "columnLayout=";
    size_t                             start = text.find (kKey);
    size_t                             end   = 0;



    if (start != std::string::npos)
    {
        start += kKey.size();
        end    = text.find (';', start);

        SetColumnsText (text.substr (start, (end == std::string::npos) ? end : end - start));
    }

    MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogPane::GetColumnSpecs
//
////////////////////////////////////////////////////////////////////////////////

DeviceLogPane::ColumnSpecs DeviceLogPane::GetColumnSpecs() const
{
    bool  hasAddress = m_kind != IoLogKind::Drive;
    bool  hasSlot    = m_kind != IoLogKind::Dos && m_kind != IoLogKind::Memory;
    bool  hasSource  = m_kind != IoLogKind::Memory;



    return { { L"Time",    DxuiTextHAlign::Left,  kFit, true,       L"The host's clock at the entry" },
             { L"Cycle",   DxuiTextHAlign::Right, 110,  true,       L"The CPU's cycle count since the last power cycle" },
             { L"Address", DxuiTextHAlign::Left,   70,  hasAddress, L"The address the CPU accessed or called" },
             { L"Slot",    DxuiTextHAlign::Right,  48,  hasSlot,    L"The slot of the card" },
             { L"Source",  DxuiTextHAlign::Left,  140,  hasSource,  L"The device or program the entry is from" },
             { L"Event",   DxuiTextHAlign::Left,    0,  true,       L"What happened" } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogPane::MakeCells
//
////////////////////////////////////////////////////////////////////////////////

void DeviceLogPane::MakeCells (
    const Row  & row,
    Cells      & out) const
{
    const IoEvent          & event = row.event;
    std::span<const Byte>    bytes;



    if (row.data != nullptr)
    {
        bytes = *row.data;
    }

    if (DeviceEventText::HasAddress (event))
    {
        out[kAddress].text = std::format (L"${:04X}", event.address);
    }

    if (event.slot > 0)
    {
        out[kSlot].text = std::format (L"{}", event.slot);
    }

    out[kSource].text = TextEncoding::NarrowToWide (DeviceEventText::GetSource (event));
    out[kEvent].text  = TextEncoding::NarrowToWide (IoEventLog::FormatEvent (event, bytes));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogPane::FindHexBytes
//
//  A DOS call's bytes are in the first DosData row after it from the same
//  call: a write's is the next row, and a read's is after the rows of the
//  calls made during it. A second call of the kind from the same address ends
//  the search, since the first one then had none.
//
////////////////////////////////////////////////////////////////////////////////

DeviceLogPane::Bytes DeviceLogPane::FindHexBytes (size_t index) const
{
    static constexpr size_t  kMaxRowsAhead = 4096;
    const std::vector<Row> & rows          = GetRows().GetRows();
    const IoEvent          & call          = rows[index].event;
    size_t                   last          = std::min (rows.size(), index + 1 + kMaxRowsAhead);
    bool                     isSame        = false;



    if (m_kind != IoLogKind::Dos)
    {
        return rows[index].data;
    }

    for (size_t i = index + 1; i < last && rows[i].position < GetShownBefore(); i++)
    {
        const IoEvent  & event = rows[i].event;

        isSame = rows[i].kind == DebugLogRowKind::Event && event.address == call.address && event.command == call.command;

        if (isSame && event.kind == IoEventKind::DosData && event.control == static_cast<Byte> (call.kind))
        {
            return rows[i].data;
        }

        if (isSame && event.kind == call.kind)
        {
            return nullptr;
        }
    }

    return nullptr;
}
