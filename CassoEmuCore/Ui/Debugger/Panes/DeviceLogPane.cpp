#include "Pch.h"

#include "Ui/Debugger/Panes/DeviceLogPane.h"
#include "Core/TextEncoding.h"
#include "Ui/Debugger/Panes/LogInstructionText.h"
#include "Debugger/DeviceEventText.h"
#include "Debugger/IoEventLog.h"
#include "Ui/Debugger/Panes/DeviceLogGrouper.h"
#include "Ui/Debugger/Panes/DosLogGrouper.h"
#include "Ui/Debugger/Panes/DriveLogGrouper.h"
#include "Ui/Debugger/Panes/InterruptLogGrouper.h"
#include "Ui/Debugger/Panes/MemoryLogGrouper.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogPane::DeviceLogPane
//
////////////////////////////////////////////////////////////////////////////////

DeviceLogPane::DeviceLogPane (
    DxuiListView  * list,
    RequestFn       request,
    IoLogKind       kind,
    SymbolFn        symbol) :
    EventLogPane (list, std::move (request)),
    m_kind       (kind),
    m_symbol     (std::move (symbol))
{
    SetGrouper (MakeGrouper (kind, m_symbol));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogPane::MakeGrouper
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<DeviceLogPane::Grouper> DeviceLogPane::MakeGrouper (IoLogKind kind, const SymbolFn & symbol)
{
    switch (kind)
    {
    case IoLogKind::Drive:     return std::make_unique<DriveLogGrouper>();
    case IoLogKind::Dos:       return std::make_unique<DosLogGrouper>();
    case IoLogKind::Memory:    return std::make_unique<MemoryLogGrouper>();
    case IoLogKind::Interrupt: return std::make_unique<InterruptLogGrouper> (symbol);
    default:                   return std::make_unique<DeviceLogGrouper>();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogPane::FormatInstruction
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DeviceLogPane::FormatInstruction (const IoEvent & event) const
{
    return LogInstructionText::Format ((Word) event.block, event.code, m_symbol);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogPane::GetFilterKey
//
////////////////////////////////////////////////////////////////////////////////

std::optional<uint64_t> DeviceLogPane::GetFilterKey (const Row & row, size_t column) const
{
    const DriveLogGrouper  * drive = dynamic_cast<const DriveLogGrouper *> (GetGrouper());



    if (column == kMemory)
    {
        return row.event.length;
    }

    if (column == kFile && drive != nullptr)
    {
        return std::hash<std::string>() (drive->GetFile ((size_t) (&row - GetRows().GetRows().data())));
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogPane::GetPrintedBytes
//
//  The bytes of the printed line a row begins, or of its byte alone.
//
////////////////////////////////////////////////////////////////////////////////

DeviceLogPane::Bytes DeviceLogPane::GetPrintedBytes (size_t index) const
{
    const std::vector<Row>        & rows    = GetRows().GetRows();
    const DeviceLogGrouper        * printed = dynamic_cast<const DeviceLogGrouper *> (GetGrouper());
    std::pair<uint64_t, size_t>     key;



    if (printed == nullptr || rows[index].event.kind != IoEventKind::PrinterByte)
    {
        return nullptr;
    }

    key = { rows[index].cycle, printed->GetCount (index) };

    if (m_printed == nullptr || key != m_printedKey)
    {
        m_printedKey = key;
        m_printed    = std::make_shared<const std::vector<Byte>> (printed->GetPrinted (rows, index));
    }

    return m_printed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogPane::GetHexParts
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DeviceLogPane::Bytes> DeviceLogPane::GetHexParts (int viewRow) const
{
    const std::vector<int>  & view = GetView();



    if (m_kind != IoLogKind::Device)
    {
        return EventLogPane::GetHexParts (viewRow);
    }

    if (viewRow < 0 || (size_t) viewRow >= view.size() || view[(size_t) viewRow] < 0)
    {
        return {};
    }

    return { GetPrintedBytes ((size_t) view[(size_t) viewRow]) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogPane::GetNewestBytes
//
////////////////////////////////////////////////////////////////////////////////

DeviceLogPane::Bytes DeviceLogPane::GetNewestBytes() const
{
    const std::vector<Row>  & rows = GetRows().GetRows();



    if (m_kind != IoLogKind::Device)
    {
        return EventLogPane::GetNewestBytes();
    }

    for (size_t i = rows.size(); i > 0; i--)
    {
        if (rows[i - 1].position < GetShownBefore() && rows[i - 1].event.kind == IoEventKind::PrinterByte && IsLetThrough (GetListedIndex (i - 1)))
        {
            return GetPrintedBytes (GetGrouper()->GetFirst (i - 1));
        }
    }

    return nullptr;
}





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
    bool  hasAddress     = m_kind != IoLogKind::Drive;
    bool  hasSlot        = m_kind != IoLogKind::Dos && m_kind != IoLogKind::Memory;
    bool  hasSource      = m_kind != IoLogKind::Memory;
    bool  hasFile        = m_kind == IoLogKind::Drive || m_kind == IoLogKind::Dos;
    bool  hasInstruction = m_kind == IoLogKind::Memory || m_kind == IoLogKind::Interrupt || m_kind == IoLogKind::Device;



    return { { L"Time",    DxuiTextHAlign::Left,  kFit, true,       L"The host's clock at the entry" },
             { L"Cycle",   DxuiTextHAlign::Right, 110,  true,       L"The CPU's cycle count since the last power cycle" },
             { L"Address", DxuiTextHAlign::Left,   70,  hasAddress, L"The address the CPU accessed or called" },
             { L"Slot",    DxuiTextHAlign::Right,  48,  hasSlot,    L"The slot of the card" },
             { L"Source",  DxuiTextHAlign::Left,  140,  hasSource,  L"The device or program the entry is from" },
             { L"Instruction", DxuiTextHAlign::Left, 230, hasInstruction, L"The instruction and symbol at the PC" },
             { L"Handler", DxuiTextHAlign::Left,  160,  m_kind == IoLogKind::Interrupt, L"The address and symbol of the program's interrupt handler. If the CPU's vector points to Apple's ROM, this is the address stored at $03FE for an IRQ, or $03FC for an NMI." },
             { L"Memory",  DxuiTextHAlign::Left,  340,  m_kind == IoLogKind::Memory, L"The memory the program reads and writes after the change" },
             { L"File",    DxuiTextHAlign::Left,  160,  hasFile,    L"The file read or written. Blank until the program reads the directory." },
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
    const IoEvent          & event  = row.event;
    bool                     isCall = m_kind == IoLogKind::Dos;
    std::span<const Byte>    bytes;



    if (row.data != nullptr)
    {
        bytes = *row.data;
    }

    if (DeviceEventText::HasAddress (event))
    {
        out[kAddress].text = std::format (L"${:04X}", isCall && event.turnedOn != 0 ? event.turnedOn : event.address);
    }

    if (DeviceEventText::HasInstruction (event))
    {
        out[kInstruction].text = FormatInstruction (event);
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
