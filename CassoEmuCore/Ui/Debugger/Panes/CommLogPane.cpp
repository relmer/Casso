#include "Pch.h"

#include "Ui/Debugger/Panes/CommLogPane.h"
#include "Core/TextEncoding.h"
#include "Debugger/DeviceEventText.h"
#include "Debugger/IoEventLog.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Ui/Debugger/Panes/CommGraph.h"
#include "Ui/Debugger/Panes/NetworkLogGrouper.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::CommLogPane
//
////////////////////////////////////////////////////////////////////////////////

CommLogPane::CommLogPane (
    DxuiListView  * list,
    RequestFn       request,
    bool            isNetwork) :
    EventLogPane (list, std::move (request)),
    m_isNetwork  (isNetwork),
    m_lanes      (isNetwork ? CommGraph::kSocketCount : CommGraph::kSerialLaneCount, true)
{
    if (isNetwork)
    {
        SetGrouper (std::make_unique<NetworkLogGrouper>());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::SetLaneShown
//
////////////////////////////////////////////////////////////////////////////////

void CommLogPane::SetLaneShown (
    size_t  lane,
    bool    isShown)
{
    if (lane < m_lanes.size())
    {
        m_lanes[lane] = isShown;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::GetOptionsText
//
////////////////////////////////////////////////////////////////////////////////

std::string CommLogPane::GetOptionsText() const
{
    std::string  lanes;



    for (bool isShown : m_lanes)
    {
        lanes += isShown ? '1' : '0';
    }

    return std::format ("lanes={};modemCommands={};columnLayout={}", lanes, m_isModemLinesShown ? 1 : 0, GetColumnsText());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::SetOptionsText
//
////////////////////////////////////////////////////////////////////////////////

void CommLogPane::SetOptionsText (const std::string & text)
{
    size_t       start = 0;
    size_t       end   = 0;
    size_t       equal = 0;
    size_t       i     = 0;
    std::string  field;
    std::string  key;
    std::string  value;



    while (start < text.size())
    {
        end   = text.find (';', start);
        end   = (end == std::string::npos) ? text.size() : end;
        field = text.substr (start, end - start);
        equal = field.find ('=');
        key   = field.substr (0, equal);
        value = (equal == std::string::npos) ? std::string() : field.substr (equal + 1);

        if (key == "lanes")
        {
            for (i = 0; i < value.size() && i < m_lanes.size(); i++)
            {
                m_lanes[i] = value[i] == '1';
            }
        }
        else if (key == "modemCommands")
        {
            m_isModemLinesShown = value != "0";
        }
        else if (key == "columnLayout")
        {
            SetColumnsText (value);
        }

        start = end + 1;
    }

    MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::IsDataRow
//
////////////////////////////////////////////////////////////////////////////////

bool CommLogPane::IsDataRow (const IoEvent & event)
{
    switch (event.kind)
    {
    case IoEventKind::SerialSent:
    case IoEventKind::SerialReceived:
    case IoEventKind::SerialOverrun:
    case IoEventKind::SerialConnection:
    case IoEventKind::SocketSent:
    case IoEventKind::SocketReceived:
        return true;

    default:
        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::GetEventName
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * CommLogPane::GetEventName (const IoEvent & event)
{
    switch (event.kind)
    {
    case IoEventKind::SerialReceived:
    case IoEventKind::SocketReceived:   return L"Received";
    case IoEventKind::SerialOverrun:    return L"Dropped (overrun)";
    case IoEventKind::SerialConnection: return (event.value != 0) ? L"Connected" : L"Disconnected";
    case IoEventKind::SocketState:      return L"State";
    case IoEventKind::NetworkRegister:  return L"Register";
    case IoEventKind::NetworkCommand:   return L"Command";
    case IoEventKind::NetworkDhcp:      return L"DHCP";
    default:                            return L"Sent";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::FormatText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CommLogPane::FormatText (std::span<const Byte> bytes)
{
    constexpr Byte  kFirstPrintable = 0x20;
    constexpr Byte  kLastPrintable  = 0x7E;
    std::wstring    text;
    size_t          count           = std::min (bytes.size(), kPreviewBytes);



    for (size_t i = 0; i < count; i++)
    {
        text += (bytes[i] >= kFirstPrintable && bytes[i] <= kLastPrintable) ? (wchar_t) bytes[i] : L'.';
    }

    if (bytes.size() > count)
    {
        text += s_kchEllipsis;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::FormatSerialText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CommLogPane::FormatSerialText (std::span<const Byte> bytes)
{
    constexpr Byte     kCharacterMask = 0x7F;
    std::vector<Byte>  characters (bytes.begin(), bytes.end());



    for (Byte & character : characters)
    {
        character &= kCharacterMask;
    }

    return FormatText (characters);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::FormatRun
//
//  A file transfer's blocks, headers, packets and replies in words, and
//  anything else as text.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CommLogPane::FormatRun (
    std::span<const Byte>    bytes,
    const TransferContext  * frame)
{
    std::string  text = (frame != nullptr) ? TransferFrame::Format (*frame, bytes) : TransferFrame::FormatReply (bytes);



    return text.empty() ? FormatSerialText (bytes) : TextEncoding::NarrowToWide (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::GetColumnSpecs
//
////////////////////////////////////////////////////////////////////////////////

CommLogPane::ColumnSpecs CommLogPane::GetColumnSpecs() const
{
    return { { L"Time",      DxuiTextHAlign::Left,  kFit, true        },
             { L"Cycle",     DxuiTextHAlign::Right, 110,  true        },
             { m_isNetwork ? L"Socket" : L"Port", DxuiTextHAlign::Left, 70, true },
             { m_isNetwork ? L"Event" : L"Direction", DxuiTextHAlign::Left, m_isNetwork ? 90 : 270, true },
             { L"Length",    DxuiTextHAlign::Right,  60,  true        },
             { L"Text",      DxuiTextHAlign::Left,    0,  true        } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::PrepareView
//
////////////////////////////////////////////////////////////////////////////////

void CommLogPane::PrepareView (
    const std::vector<Row>  & rows,
    size_t                    from)
{
    if (!m_isNetwork)
    {
        m_runs.Build       (rows, from == 0);
        m_modemLines.Build (rows, m_runs, from == 0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::GetSettledCount
//
//  A run's row changes as bytes are added to it.
//
////////////////////////////////////////////////////////////////////////////////

size_t CommLogPane::GetSettledCount (
    const std::vector<Row>  & rows,
    size_t                    count) const
{
    (void) rows;

    return m_isNetwork ? count : std::min (count, m_runs.GetSettledCount());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::Matches
//
//  A byte's row is listed when it is the first of its run.
//
////////////////////////////////////////////////////////////////////////////////

bool CommLogPane::Matches (
    const Row  & row,
    size_t       index) const
{
    return m_isNetwork || (IsDataRow (row.event) && (!SerialLogRuns::IsByte (row.event) || (m_runs.IsFirst (index) && (m_isModemLinesShown || !m_modemLines.IsModemLine (index)))));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::GetDataRows
//
////////////////////////////////////////////////////////////////////////////////

void CommLogPane::GetDataRows (
    size_t                 row,
    std::vector<size_t>  & outRows) const
{
    const std::vector<Row>  & rows = GetRows().GetRows();



    outRows.clear();

    if (row >= rows.size())
    {
        return;
    }

    if (!m_isNetwork && SerialLogRuns::IsByte (rows[row].event))
    {
        m_runs.GetRows (rows, row, GetShownBefore(), outRows);
    }
    else if (m_isNetwork)
    {
        outRows.push_back (row);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::GetRunBytes
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> CommLogPane::GetRunBytes (const Row & row) const
{
    const std::vector<Row>  & rows  = GetRows().GetRows();
    size_t                    index = GetIndex (row);
    std::vector<Byte>         bytes;



    m_runs.GetBytes (rows, index, GetShownBefore(), bytes);

    return bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::IsModemLine
//
////////////////////////////////////////////////////////////////////////////////

bool CommLogPane::IsModemLine (const Row & row) const
{
    return !m_isNetwork && m_modemLines.IsModemLine (GetIndex (row));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::GetFilterValue
//
//  Rows with bytes dropped are one value, whatever their counts.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CommLogPane::GetFilterValue (const Row & row, size_t column, const Cells & cells) const
{
    static constexpr std::wstring_view  kDropped = L" dropped (overrun)";
    std::wstring                        text     = EventLogPane::GetFilterValue (row, column, cells);
    size_t                              end      = (column == kDirection && !m_isNetwork) ? text.find (kDropped) : std::wstring::npos;
    size_t                              start    = end;



    if (end == std::wstring::npos)
    {
        return text;
    }

    while (start > 0 && (iswdigit (text[start - 1]) != 0 || (text[start - 1] == L',' && start < end)))
    {
        start--;
    }

    return (start == end) ? text : text.replace (start, end - start, L"some");
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::GetFrameParts
//
////////////////////////////////////////////////////////////////////////////////

void CommLogPane::GetFrameParts (
    size_t                               row,
    std::vector<size_t>                & outRows,
    std::vector<ITransferFrame::Part>  & outParts) const
{
    const std::vector<Row>  & rows  = GetRows().GetRows();
    size_t                    first = m_runs.GetFirst (row);
    const TransferContext   * frame = m_isNetwork ? nullptr : m_runs.GetFrame (first);
    std::vector<Byte>         bytes;



    outRows.clear();
    outParts.clear();

    if (frame != nullptr)
    {
        m_runs.GetRows  (rows, first, GetShownBefore(), outRows);
        m_runs.GetBytes (rows, first, GetShownBefore(), bytes);

        outParts = TransferFrame::GetParts (*frame, bytes);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::GetLastEntry
//
////////////////////////////////////////////////////////////////////////////////

size_t CommLogPane::GetLastEntry (size_t index) const
{
    std::vector<size_t>  rows;



    if (m_isNetwork)
    {
        return EventLogPane::GetLastEntry (index);
    }

    GetDataRows (index, rows);

    return rows.empty() ? index : rows.back();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::SetDirectionCell
//
//  Bytes the port dropped are in the row with the ones it received, so text and
//  blocks are whole, and the tip has the count of them.
//
////////////////////////////////////////////////////////////////////////////////

void CommLogPane::SetDirectionCell (
    const Row  & row,
    Cells      & out) const
{
    const IoEvent            & event       = row.event;
    bool                       isModemLine = IsModemLine (row);
    SerialLogRuns::Arrivals    arrivals    = IsSerialArrival (event) ? m_runs.CountArrivals (GetRows().GetRows(), GetIndex (row), GetShownBefore()) : SerialLogRuns::Arrivals();
    bool                       isAllLost   = arrivals.lost > 0 && arrivals.received == 0;
    std::wstring             & text        = out[kDirection].text;



    text = !isModemLine                             ? GetEventName (event)
         : (event.kind == IoEventKind::SerialSent) ? L"To modem"
                                                   : L"From modem";

    if (isAllLost)
    {
        text                = isModemLine ? L"From modem, dropped (overrun)" : L"Dropped (overrun)";
        out[kDirection].tip = L"An overrun: each byte arrived before the program read the one before it, so the serial port dropped it";
    }
    else if (IsSerialArrival (event))
    {
        text  = isModemLine ? L"From modem" : L"Received";
        text += (arrivals.lost > 0) ? std::format (L", {} dropped (overrun)", DebuggerStatusText::FormatCount (arrivals.lost)) : std::wstring();
        text += TextEncoding::NarrowToWide (IoEventLog::FormatReceiveErrors (arrivals.errors));
    }

    if (arrivals.lost > 0 && !isAllLost)
    {
        out[kDirection].tip = std::format (L"An overrun: {} of {} bytes arrived before the program read the one before, so the serial port dropped them",
                                           DebuggerStatusText::FormatCount (arrivals.lost), DebuggerStatusText::FormatCount (arrivals.lost + arrivals.received));
    }

    if (isModemLine && m_modemColor)
    {
        out[kDirection].argb = m_modemColor();
        out[kText].argb      = out[kDirection].argb;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::MakeCells
//
//  A serial connection's row has the far end's address as its text. The bytes
//  of a serial row after its first aren't rows in the list, and have no cells.
//
////////////////////////////////////////////////////////////////////////////////

void CommLogPane::MakeCells (
    const Row  & row,
    Cells      & out) const
{
    const IoEvent          & event        = row.event;
    bool                     isConnection = event.kind == IoEventKind::SerialConnection;
    std::vector<Byte>        run;
    std::span<const Byte>    bytes;



    if (!m_isNetwork && SerialLogRuns::IsByte (event) && !m_runs.IsFirst (GetIndex (row)))
    {
        return;
    }

    if (m_isNetwork || isConnection)
    {
        bytes = (row.data != nullptr) ? std::span<const Byte> (*row.data) : std::span<const Byte>();
    }
    else
    {
        run   = GetRunBytes (row);
        bytes = run;
    }

    if (m_isNetwork)
    {
        out[kPort].text = (event.chip < CommGraph::kSocketCount) ? std::format (L"Socket {}", event.chip) : std::wstring (L"Chip");
    }
    else
    {
        out[kPort].text = TextEncoding::NarrowToWide (IoEventLog::GetSerialPortName (event.chip));
    }

    SetDirectionCell (row, out);

    if (event.kind == IoEventKind::SocketState)
    {
        out[kText].text = CommGraph::GetSocketStateName (event.value);
    }
    else if (isConnection)
    {
        out[kText].text = TextEncoding::NarrowToWide (std::string (bytes.begin(), bytes.end()));
    }
    else if (!IsDataRow (event))
    {
        out[kText].text = TextEncoding::NarrowToWide (DeviceEventText::Format (event, bytes));
    }
    else
    {
        out[kText].text   = m_isNetwork ? FormatText (bytes) : FormatRun (bytes, m_runs.GetFrame (GetIndex (row)));
        out[kLength].text = std::format (L"{}", m_isNetwork ? event.length : bytes.size());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::GetFilterKey
//
//  A direction's text also depends on whether a connection opened or closed, on
//  whether a run is a modem's, and on the errors and the lost bytes in it. The
//  bytes after a run's first have one key, since they have no cells.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<uint64_t> CommLogPane::GetFilterKey (const Row & row, size_t column) const
{
    constexpr int            kDetailShift   = 8;
    constexpr int            kModemShift    = 16;
    constexpr int            kLostShift     = 17;
    constexpr int            kReceivedShift = 18;
    bool                     isByte         = !m_isNetwork && SerialLogRuns::IsByte (row.event);
    IoEventKind              kind           = row.event.kind;
    SerialLogRuns::Arrivals  arrivals;
    uint64_t                 detail         = 0;



    if (column != kPort && column != kDirection)
    {
        return std::nullopt;
    }

    if (isByte && !m_runs.IsFirst (GetIndex (row)))
    {
        return UINT64_MAX;
    }

    if (column == kPort)
    {
        return row.event.chip;
    }

    if (isByte && IsSerialArrival (row.event))
    {
        kind     = IoEventKind::SerialReceived;
        arrivals = m_runs.CountArrivals (GetRows().GetRows(), GetIndex (row), GetShownBefore());
    }

    detail = (kind == IoEventKind::SerialConnection) ? row.event.value : arrivals.errors;

    return (uint64_t) kind | (detail << kDetailShift) | ((uint64_t) IsModemLine (row) << kModemShift) | ((uint64_t) (arrivals.lost > 0) << kLostShift) |
           ((uint64_t) (arrivals.received > 0) << kReceivedShift);
}
