#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/SerialLogRuns.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SerialModemLines
//
//  Which runs of the serial log are a modem's commands and its replies, and
//  not the data of a call, found from the text alone, so the log stores
//  nothing for it and a rebuilt log has the same marks.
//
//  Outside a call, a sent line that starts with AT or A/ is a command, and a
//  line that arrives and is a command's echo or a result code is a reply,
//  whether or not the program read it before the next byte arrived. A
//  call starts at CONNECT, or at a connection after a dial or an answer, and
//  ends at NO CARRIER, at a disconnection, or at OK after the +++ escape.
//
////////////////////////////////////////////////////////////////////////////////

class SerialModemLines
{
public:
    using Rows = std::vector<IoLogRow>;

    //  After SerialLogRuns::Build. Only the runs that newer bytes could
    //  change are read again.
    void  Build         (const Rows & rows, const SerialLogRuns & runs, bool isRestart);

    //  A run, by the row it starts at.
    bool  IsModemLine   (size_t first) const { return first < m_isModemLine.size() && m_isModemLine[first]; }

private:
    struct Port
    {
        bool  isInCall         = false;
        bool  isCalling        = false;    // dialed, answered or ringing, with no result yet
        bool  isConnectDue     = false;    // connected, with CONNECT to come
        bool  isEscaping       = false;    // +++ was sent in a call
        bool  hasSentCommand   = false;

        std::string  command;              // the last one sent, for its echo
    };

    static std::string  GetLine     (const Rows & rows, const SerialLogRuns & runs, size_t first);
    static bool         IsCommand   (const std::string & line) { return line.starts_with ("AT") || line.starts_with ("A/"); }
    static bool         IsResult    (const std::string & line);

    //  Part of the last command, from an echo that was cut up or partly lost.
    static bool         IsEcho      (const Port & port, const std::string & line) { return line.size() > 1 && port.command.find (line) != std::string::npos; }

    static bool         ReadSent       (Port & port, const std::string & line);
    static bool         ReadReceived   (Port & port, const std::string & line);
    static void         ReadConnection (Port & port, bool isOpen);

    std::vector<bool>     m_isModemLine;
    std::map<Byte, Port>  m_settledPorts;
    size_t                m_settledCount = 0;
};
