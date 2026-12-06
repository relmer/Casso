#include "Pch.h"

#include "Debugger/Channel/McpConsoleLog.h"





////////////////////////////////////////////////////////////////////////////////
//
//  McpConsoleLog::AddCall
//
//  The lines to add to the console for a new call: none when it starts the
//  same as the call before it.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> McpConsoleLog::AddCall (const std::string & client, const std::string & tool, const std::string & arguments)
{
    std::vector<std::string>  lines;



    FinishCall (lines);

    m_current        = Entry();
    m_current.header = std::format ("[{}] {} {}", client, tool, arguments);
    m_isRepeating    = m_current.header == m_previous.header;

    if (!m_isRepeating)
    {
        AddRepeats (lines);
        lines.push_back (m_current.header);
    }

    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpConsoleLog::AddLine
//
//  A debugger line the current call ran, with its output. While the call
//  matches the one before it, nothing is added; once it differs, the call
//  is added in full.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> McpConsoleLog::AddLine (const std::string & line, const std::vector<std::string> & output)
{
    std::vector<std::string>  lines;
    Chunk                     chunk = FormatLine (line, output);
    size_t                    index = m_current.chunks.size();



    m_current.chunks.push_back (chunk);

    if (!m_isRepeating)
    {
        lines.insert (lines.end(), chunk.begin(), chunk.end());
        return lines;
    }

    if (index < m_previous.chunks.size() && m_previous.chunks[index] == chunk)
    {
        return lines;
    }

    m_isRepeating = false;
    AddRepeats (lines);
    AddEntry (m_current, lines);
    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpConsoleLog::FormatLine
//
////////////////////////////////////////////////////////////////////////////////

McpConsoleLog::Chunk McpConsoleLog::FormatLine (const std::string & line, const std::vector<std::string> & output)
{
    Chunk   chunk;
    size_t  count = (std::min) (output.size(), kMaxOutputLines);



    chunk.push_back (kPrompt + line);

    for (size_t i = 0; i < count; i++)
    {
        chunk.push_back ("        " + output[i]);
    }

    if (output.size() > count)
    {
        chunk.push_back (std::format ("        ({} more lines)", output.size() - count));
    }

    return chunk;
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpConsoleLog::FinishCall
//
//  A call that matched the one before it to its end is one more repeat. A
//  call that matched only part of it, and ran fewer lines, differs, so it is
//  added in full.
//
////////////////////////////////////////////////////////////////////////////////

void McpConsoleLog::FinishCall (std::vector<std::string> & lines)
{
    if (m_current.header.empty())
    {
        return;
    }

    if (m_isRepeating && m_current.chunks.size() == m_previous.chunks.size())
    {
        m_repeats++;
        return;
    }

    if (m_isRepeating)
    {
        AddRepeats (lines);
        AddEntry (m_current, lines);
    }

    m_previous = m_current;
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpConsoleLog::AddRepeats
//
////////////////////////////////////////////////////////////////////////////////

void McpConsoleLog::AddRepeats (std::vector<std::string> & lines)
{
    if (m_repeats == 0)
    {
        return;
    }

    lines.push_back (std::format ("    Repeated {} more {}.", m_repeats, (m_repeats == 1) ? "time" : "times"));
    m_repeats = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpConsoleLog::AddEntry
//
////////////////////////////////////////////////////////////////////////////////

void McpConsoleLog::AddEntry (const Entry & entry, std::vector<std::string> & lines)
{
    lines.push_back (entry.header);

    for (const Chunk & chunk : entry.chunks)
    {
        lines.insert (lines.end(), chunk.begin(), chunk.end());
    }
}
