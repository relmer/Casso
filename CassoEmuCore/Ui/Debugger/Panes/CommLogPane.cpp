#include "Pch.h"

#include "Ui/Debugger/Panes/CommLogPane.h"
#include "Core/TextEncoding.h"
#include "Debugger/DeviceEventText.h"
#include "Debugger/IoEventLog.h"
#include "Ui/Debugger/Panes/CommGraph.h"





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

    return std::format ("lanes={};columnLayout={}", lanes, GetColumnsText());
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
    case IoEventKind::SerialOverrun:    return L"Lost";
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
//  CommLogPane::FormatHex
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CommLogPane::FormatHex (std::span<const Byte> bytes)
{
    std::wstring  text;
    size_t        count = std::min (bytes.size(), kMaxHexBytes);



    for (size_t i = 0; i < count; i++)
    {
        text += std::format (L"{}{:02X}", (i > 0) ? L" " : L"", bytes[i]);
    }

    if (bytes.size() > count)
    {
        text += std::format (L" (+{} more)", bytes.size() - count);
    }

    return text;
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
    size_t          count           = std::min (bytes.size(), kMaxHexBytes);



    for (size_t i = 0; i < count; i++)
    {
        text += (bytes[i] >= kFirstPrintable && bytes[i] <= kLastPrintable) ? (wchar_t) bytes[i] : L'.';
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
//  CommLogPane::GetColumnSpecs
//
////////////////////////////////////////////////////////////////////////////////

CommLogPane::ColumnSpecs CommLogPane::GetColumnSpecs() const
{
    return { { L"Time",      DxuiTextHAlign::Left,  kFit, true        },
             { L"Cycle",     DxuiTextHAlign::Right, 110,  true        },
             { m_isNetwork ? L"Socket" : L"Port", DxuiTextHAlign::Left, 70, true },
             { m_isNetwork ? L"Event" : L"Direction", DxuiTextHAlign::Left, 80, true },
             { L"Length",    DxuiTextHAlign::Right,  60,  true        },
             { L"Text",      DxuiTextHAlign::Left,  210,  true        },
             { L"Hex",       DxuiTextHAlign::Left,    0,  true        } };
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
        m_runs.Build (rows, from == 0);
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
    return m_isNetwork || (IsDataRow (row.event) && (!SerialLogRuns::IsByte (row.event) || m_runs.IsFirst (index)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::GetRunBytes
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> CommLogPane::GetRunBytes (const Row & row) const
{
    const std::vector<Row>  & rows  = GetRows().GetRows();
    size_t                    index = static_cast<size_t> (&row - rows.data());
    std::vector<Byte>         bytes;



    m_runs.GetBytes (rows, index, GetShownBefore(), bytes);

    return bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::MakeCells
//
//  A serial connection's row has the far end's address as its text and no
//  hex; a received byte's direction lists its receive errors.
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

    out[kDirection].text = GetEventName (event);

    if (event.kind == IoEventKind::SerialReceived)
    {
        out[kDirection].text += TextEncoding::NarrowToWide (IoEventLog::FormatReceiveErrors (event.reg));
    }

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
        out[kText].text   = m_isNetwork ? FormatText (bytes) : FormatSerialText (bytes);
        out[kHex].text    = FormatHex (bytes);
        out[kLength].text = std::format (L"{}", m_isNetwork ? event.length : bytes.size());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane::GetFilterKey
//
//  A direction's text also depends on a received byte's errors and on whether
//  a connection opened or closed.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<uint64_t> CommLogPane::GetFilterKey (const Row & row, size_t column) const
{
    constexpr int  kDetailShift = 8;
    uint64_t       detail       = (row.event.kind == IoEventKind::SerialReceived)   ? row.event.reg
                                : (row.event.kind == IoEventKind::SerialConnection) ? row.event.value
                                                                                    : 0;



    switch (column)
    {
        case kPort:      return row.event.chip;
        case kDirection: return (uint64_t) row.event.kind | (detail << kDetailShift);
        default:         return std::nullopt;
    }
}
