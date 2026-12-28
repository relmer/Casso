#include "Pch.h"

#include "Ui/Debugger/Panes/DeviceLogGrouper.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Ui/Debugger/Panes/DeviceLogPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogGrouper::Restart
//
////////////////////////////////////////////////////////////////////////////////

void DeviceLogGrouper::Restart()
{
    m_tapeOut.Restart();
    m_tapeIn.Restart();
    m_line.reset();
    m_move.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogGrouper::EndGroups
//
////////////////////////////////////////////////////////////////////////////////

void DeviceLogGrouper::EndGroups (bool isUnknown)
{
    (void) isUnknown;

    m_tapeOut.End();
    m_tapeIn.End();
    m_line.reset();
    m_move.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogGrouper::FindGroup
//
////////////////////////////////////////////////////////////////////////////////

size_t DeviceLogGrouper::FindGroup (const Rows & rows, size_t index)
{
    const IoEvent  & event = rows[index].event;
    size_t           first = index;



    if (event.kind != IoEventKind::MouseMoved)
    {
        m_move.reset();
    }

    switch (event.kind)
    {
    case IoEventKind::TapeOut:
        return m_tapeOut.Add (event.cycle, index);

    case IoEventKind::TapeIn:
        return m_tapeIn.Add (event.cycle, index);

    case IoEventKind::PrinterByte:
        return FindLine (rows, index);

    case IoEventKind::MouseMoved:
        first     = (m_move.has_value() && m_moveWay == event.value) ? *m_move : index;
        m_move    = first;
        m_moveWay = event.value;
        return first;

    default:
        return index;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogGrouper::FindLine
//
//  A line ends after its return, with the line feed after that if there is
//  one, or at a pause.
//
////////////////////////////////////////////////////////////////////////////////

size_t DeviceLogGrouper::FindLine (const Rows & rows, size_t index)
{
    const IoEvent  & event   = rows[index].event;
    Byte             ch      = (Byte) (event.value & kCharacter);
    bool             isEnded = m_lineLast == kLineFeed || (m_lineLast == kReturn && ch != kLineFeed);



    if (!m_line.has_value() || isEnded || m_lineCount >= kMaxLine || event.cycle > m_lineCycle + kMaxPause)
    {
        m_line      = index;
        m_lineCount = 0;
    }

    m_lineCount++;
    m_lineCycle = event.cycle;
    m_lineLast  = ch;

    return *m_line;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogGrouper::GetPrinted
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> DeviceLogGrouper::GetPrinted (const Rows & rows, size_t first) const
{
    std::vector<Byte>  bytes;



    for (size_t at = first; at < rows.size(); at = GetNext (at))
    {
        if (rows[at].event.kind == IoEventKind::PrinterByte)
        {
            bytes.push_back (rows[at].event.value);
        }
    }

    return bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogGrouper::FormatPrinted
//
//  The characters, without the return and line feed, and a count of the
//  control bytes; graphics are a count of bytes alone.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DeviceLogGrouper::FormatPrinted (std::span<const Byte> bytes)
{
    constexpr Byte  kFirstPrintable = 0x20;
    std::wstring    text;
    size_t          controls        = 0;
    Byte            ch              = 0;



    for (Byte byte : bytes)
    {
        ch = (Byte) (byte & kCharacter);

        if (ch >= kFirstPrintable && ch < kCharacter)
        {
            text += (wchar_t) ch;
        }
        else if (ch != kReturn && ch != kLineFeed)
        {
            controls++;
        }
    }

    if (text.size() < controls || (text.empty() && controls == 0))
    {
        return std::format (L"Printed {} bytes", bytes.size());
    }

    return std::format (L"Printed \"{}\"{}", text, (controls > 0) ? std::format (L", {} control bytes", controls) : std::wstring());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogGrouper::AddGroupCells
//
////////////////////////////////////////////////////////////////////////////////

void DeviceLogGrouper::AddGroupCells (const Rows & rows, size_t first, Cells & out) const
{
    std::wstring  & text = out[DeviceLogPane::kEvent].text;



    switch (rows[first].event.kind)
    {
    case IoEventKind::TapeOut:
        text = L"Output: " + m_tapeOut.Format (first);
        break;

    case IoEventKind::TapeIn:
        text = L"Input: " + m_tapeIn.Format (first);
        break;

    case IoEventKind::PrinterByte:
        text = FormatPrinted (GetPrinted (rows, first));
        break;

    default:
        text += std::format (L" ({} times)", DebuggerStatusText::FormatCount (GetCount (first)));
        break;
    }
}
