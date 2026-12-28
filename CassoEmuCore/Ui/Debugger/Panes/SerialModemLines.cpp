#include "Pch.h"

#include "Ui/Debugger/Panes/SerialModemLines.h"





static constexpr char  s_kpszConnect[]   = "CONNECT";
static constexpr char  s_kpszNoCarrier[] = "NO CARRIER";
static constexpr char  s_kpszRing[]      = "RING";
static constexpr char  s_kpszOk[]        = "OK";
static constexpr char  s_kpszEscape[]    = "+++";





////////////////////////////////////////////////////////////////////////////////
//
//  SerialModemLines::Build
//
//  The ports' states at the first run that isn't settled are kept, and the
//  runs after it start from them each time. A lost run is part of the modem's
//  exchange but is not marked, so its row is always listed as lost.
//
////////////////////////////////////////////////////////////////////////////////

void SerialModemLines::Build (
    const Rows           & rows,
    const SerialLogRuns  & runs,
    bool                   isRestart)
{
    std::map<Byte, Port>  ports;
    size_t                settled = std::min (runs.GetSettledCount(), rows.size());



    if (isRestart || rows.size() < m_isModemLine.size())
    {
        m_isModemLine.clear();
        m_settledPorts.clear();
        m_settledCount = 0;
    }

    m_isModemLine.resize (rows.size(), false);
    ports = m_settledPorts;

    for (size_t i = m_settledCount; i < rows.size(); i++)
    {
        const IoEvent  & event = rows[i].event;

        if (i == settled)
        {
            m_settledPorts = ports;
        }

        if (rows[i].kind != DebugLogRowKind::Event)
        {
            ports.clear();
        }
        else if (event.kind == IoEventKind::SerialConnection)
        {
            ReadConnection (ports[event.chip], event.value != 0);
        }
        else if (runs.IsFirst (i) && event.kind == IoEventKind::SerialSent)
        {
            m_isModemLine[i] = ReadSent (ports[event.chip], GetLine (rows, runs, i));
        }
        else if (runs.IsFirst (i))
        {
            m_isModemLine[i] = ReadReceived (ports[event.chip], GetLine (rows, runs, i)) && event.kind != IoEventKind::SerialOverrun;
        }
    }

    if (settled == rows.size())
    {
        m_settledPorts = ports;
    }

    m_settledCount = settled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialModemLines::GetLine
//
//  A run's text in capitals, with no high bits, control characters or spaces
//  at its ends.
//
////////////////////////////////////////////////////////////////////////////////

std::string SerialModemLines::GetLine (
    const Rows           & rows,
    const SerialLogRuns  & runs,
    size_t                 first)
{
    constexpr Byte     kCharacterMask = 0x7F;
    constexpr Byte     kSpace         = 0x20;
    std::vector<Byte>  bytes;
    std::string        line;



    runs.GetBytes (rows, first, UINT64_MAX, bytes);

    for (Byte value : bytes)
    {
        Byte  character = (Byte) (value & kCharacterMask);

        if (character > kSpace || (character == kSpace && !line.empty()))
        {
            line += (char) std::toupper (character);
        }
    }

    while (!line.empty() && line.back() == (char) kSpace)
    {
        line.pop_back();
    }

    return line;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialModemLines::IsResult
//
//  A result code in words, or as the digits a modem sends after ATV0.
//
////////////////////////////////////////////////////////////////////////////////

bool SerialModemLines::IsResult (const std::string & line)
{
    static constexpr const char  * kResults[] = { s_kpszOk, s_kpszRing, s_kpszNoCarrier, "ERROR", "NO DIALTONE", "NO DIAL TONE", "BUSY", "NO ANSWER" };
    static constexpr size_t        kMaxDigits = 2;
    bool                           isDigits   = !line.empty() && line.size() <= kMaxDigits && line.find_first_not_of ("0123456789") == std::string::npos;



    return isDigits || line.starts_with (s_kpszConnect) || std::ranges::any_of (kResults, [&] (const char * result) { return line == result; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialModemLines::ReadSent
//
////////////////////////////////////////////////////////////////////////////////

bool SerialModemLines::ReadSent (
    Port               & port,
    const std::string  & line)
{
    if (port.isInCall)
    {
        port.isEscaping = line == s_kpszEscape;
        return port.isEscaping;
    }

    if (!IsCommand (line))
    {
        return false;
    }

    port.hasSentCommand = true;
    port.isCalling      = line.starts_with ("ATA") || line.find ('D') != std::string::npos || line.starts_with ("A/");
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialModemLines::ReadReceived
//
//  The modem's CONNECT comes just after its connection opens, and its echo
//  and replies before then are its own.
//
////////////////////////////////////////////////////////////////////////////////

bool SerialModemLines::ReadReceived (
    Port               & port,
    const std::string  & line)
{
    bool  isConnect   = line.starts_with (s_kpszConnect);
    bool  isEscapeEnd = port.isInCall && port.isEscaping && line == s_kpszOk;
    bool  isCallEnd   = port.isInCall && line == s_kpszNoCarrier;



    if (port.isInCall && port.isConnectDue)
    {
        port.isConnectDue = !isConnect && IsCommand (line);
        return isConnect || port.isConnectDue;
    }

    if (isEscapeEnd || isCallEnd)
    {
        port.isInCall   = false;
        port.isEscaping = false;
        return true;
    }

    if (port.isInCall || (!IsCommand (line) && !IsResult (line)) || (!port.hasSentCommand && line != s_kpszRing))
    {
        return false;
    }

    port.isInCall  = isConnect;
    port.isCalling = line == s_kpszRing || (port.isCalling && IsCommand (line));
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialModemLines::ReadConnection
//
//  A connection with no call placed or answered is an attachment's with no
//  modem in it, such as a TCP server's.
//
////////////////////////////////////////////////////////////////////////////////

void SerialModemLines::ReadConnection (
    Port  & port,
    bool    isOpen)
{
    port.isConnectDue = isOpen && port.isCalling;
    port.isInCall     = port.isConnectDue;
    port.isCalling    = false;
    port.isEscaping   = false;
}
