#include "Pch.h"

#include "Debugger/DebugStopConsole.h"

#include "Core/TextEncoding.h"
#include "Debugger/AppleWinFormatter.h"
#include "Ui/Debugger/DebuggerStatusText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopConsole::OnStopped
//
//  A disk report has more than one line.
//
////////////////////////////////////////////////////////////////////////////////

void DebugStopConsole::OnStopped (const StopEvent & stop)
{
    std::string               text = TextEncoding::WideToNarrow (DebuggerStatusText::GetStopText (stop.reason, AppleWinFormatter::FormatStop (stop)));
    std::vector<std::string>  lines;
    std::istringstream        stream (text);
    std::string               line;



    while (std::getline (stream, line))
    {
        lines.push_back (line);
    }

    if (!lines.empty() && m_writer)
    {
        m_writer (lines);
    }

    m_next.OnStopped (stop);
}
