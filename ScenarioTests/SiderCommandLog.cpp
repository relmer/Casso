#include "Pch.h"

#include "SiderCommandLog.h"
#include "Devices/BlockDevice/SiderCard.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SiderCommandLog
//
////////////////////////////////////////////////////////////////////////////////

SiderCommandLog::SiderCommandLog (SiderCard & card, int slot) :
    m_card (card)
{
    constexpr Word  kSlotIoBase   = 0xC080;
    constexpr Word  kSlotIoStride = 0x10;



    m_ioStart = (Word) (kSlotIoBase + slot * kSlotIoStride);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnIoAccess
//
//  A write is logged and goes on to the card. A read of $C0n0 or $C0n1 is
//  made here, through the card, so the log has the byte the guest reads.
//
////////////////////////////////////////////////////////////////////////////////

bool SiderCommandLog::OnIoAccess (Word address, bool isWrite, Byte value, Byte & outValue)
{
    Word  offset = (Word) (address - m_ioStart);



    if (address < m_ioStart || offset > 1)
    {
        return false;
    }

    if (isWrite)
    {
        OnWrite (offset, value);
        return false;
    }

    outValue = m_card.Read (address);
    OnRead (offset, outValue);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnWrite
//
//  SEL on $C0n1 starts a command. The next six bytes written to $C0n0 are
//  the command, and a short data out phase follows.
//
////////////////////////////////////////////////////////////////////////////////

void SiderCommandLog::OnWrite (Word offset, Byte value)
{
    if (offset == 1)
    {
        if ((value & kSelect) != 0)
        {
            if (m_hasCommand && m_command.size() == kCommandBytes)
            {
                m_lines.push_back (FormatCommand());
            }

            m_hasCommand = true;
            m_id         = m_lastOut;
            m_command.clear();
            m_extra.clear();
            m_inBytes.clear();
            m_endBytes.clear();
        }

        return;
    }

    m_lastOut = value;

    if (!m_hasCommand)
    {
        return;
    }

    if (m_command.size() < kCommandBytes)
    {
        m_command.push_back (value);
    }
    else if (m_extra.size() < GetShortOutCount (m_command[0]))
    {
        m_extra.push_back (value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnRead
//
////////////////////////////////////////////////////////////////////////////////

void SiderCommandLog::OnRead (Word offset, Byte value)
{
    if (offset == 0)
    {
        m_status = value;
        return;
    }

    if (!m_hasCommand || m_command.size() != kCommandBytes)
    {
        return;
    }

    if ((m_status & kCommandPhase) != 0)
    {
        if (m_endBytes.size() < kMaxEndBytes)
        {
            m_endBytes.push_back (value);
        }
    }
    else if (m_inBytes.size() < kMaxInBytes)
    {
        m_inBytes.push_back (value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FormatCommand
//
////////////////////////////////////////////////////////////////////////////////

std::string SiderCommandLog::FormatCommand() const
{
    std::vector<Byte>  data    = m_extra;
    size_t             inCount = GetShortInCount (m_command[0]);



    for (size_t i = 0; i < inCount && i < m_inBytes.size(); i++)
    {
        data.push_back (m_inBytes[i]);
    }

    return std::format ("{:02X}: ", m_id) + FormatBytes (m_command) + " | " + FormatBytes (data) + " | " + FormatBytes (m_endBytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FormatBytes
//
////////////////////////////////////////////////////////////////////////////////

std::string SiderCommandLog::FormatBytes (const std::vector<Byte> & bytes)
{
    std::string  text;



    for (size_t i = 0; i < bytes.size(); i++)
    {
        text += std::format ("{}{:02X}", i == 0 ? "" : " ", bytes[i]);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetLines
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> SiderCommandLog::GetLines() const
{
    std::vector<std::string>  lines = m_lines;



    if (m_hasCommand && m_command.size() == kCommandBytes)
    {
        lines.push_back (FormatCommand());
    }

    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetShortOutCount
//
//  The data out bytes of Initialize drive characteristics and of $0E.
//
////////////////////////////////////////////////////////////////////////////////

size_t SiderCommandLog::GetShortOutCount (Byte code)
{
    constexpr Byte    kInitialize    = 0x0C;
    constexpr Byte    kCode0E        = 0x0E;
    constexpr size_t  kInitializeOut = 8;
    constexpr size_t  kCode0EOut     = 3;



    return code == kInitialize ? kInitializeOut : code == kCode0E ? kCode0EOut : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetShortInCount
//
//  The data in bytes of Request sense and Read ECC burst length.
//
////////////////////////////////////////////////////////////////////////////////

size_t SiderCommandLog::GetShortInCount (Byte code)
{
    constexpr Byte    kRequestSense = 0x03;
    constexpr Byte    kReadBurst    = 0x0D;
    constexpr size_t  kSenseIn      = 4;
    constexpr size_t  kBurstIn      = 1;



    return code == kRequestSense ? kSenseIn : code == kReadBurst ? kBurstIn : 0;
}
