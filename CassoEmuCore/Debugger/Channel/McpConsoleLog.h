#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  McpConsoleLog
//
//  The console lines for an MCP client's tool calls. Each call is a line with
//  the client's name, the tool and its arguments as the client sent them,
//  then each debugger line the call ran after an MCP prompt, with its output
//  indented.
//
//  A call that repeats the one before it, with the same lines and the same
//  output, isn't logged again. The count of repeats is logged once a call
//  differs, so an agent's polling loop is one entry and a count.
//
////////////////////////////////////////////////////////////////////////////////

class McpConsoleLog
{
public:
    //  Output lines past this many are counted instead of logged.
    static constexpr size_t  kMaxOutputLines = 24;

    //  Ahead of each line a call ran, as a mode's prompt is ahead of a typed
    //  line, so the line reads apart from a typed one wherever it appears.
    static constexpr const char * kPrompt = "MCP> ";

    std::vector<std::string>  AddCall (const std::string & client, const std::string & tool, const std::string & arguments);
    std::vector<std::string>  AddLine (const std::string & line, const std::vector<std::string> & output);

private:
    using Chunk = std::vector<std::string>;

    struct Entry
    {
        std::string          header;
        std::vector<Chunk>   chunks;
    };

    static Chunk  FormatLine     (const std::string & line, const std::vector<std::string> & output);
    void          FinishCall     (std::vector<std::string> & lines);
    void          AddRepeats     (std::vector<std::string> & lines);
    static void   AddEntry       (const Entry & entry, std::vector<std::string> & lines);

    Entry   m_previous;
    Entry   m_current;
    bool    m_isRepeating = false;
    size_t  m_repeats     = 0;
};
