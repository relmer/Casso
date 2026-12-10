#pragma once

#include "Pch.h"

#include "Core/MemoryBus.h"

class SiderCard;





////////////////////////////////////////////////////////////////////////////////
//
//  SiderCommandLog
//
//  Every controller command a guest sends to a Sider card, one line per
//  command in the form scripts\EmuTargets\SiderInstall.lua writes for MAME:
//  the ID bit on the data lines at selection, the six command bytes, the
//  data bytes of a command with a short data phase ($03, $0C, $0D, $0E),
//  and the bytes read while status bit 6 (C/D) is set, the completion
//  status and the message. The log is attached to
//  the machine's bus as its I/O observer and forwards each read of the
//  card's registers to the card.
//
////////////////////////////////////////////////////////////////////////////////

class SiderCommandLog : public IIoAccessObserver
{
public:
    SiderCommandLog (SiderCard & card, int slot);

    bool  OnIoAccess (Word address, bool isWrite, Byte value, Byte & outValue) override;

    //  The lines so far, the command in progress included.
    std::vector<std::string>  GetLines () const;

private:
    static constexpr size_t  kCommandBytes = 6;
    static constexpr size_t  kMaxInBytes   = 8;
    static constexpr size_t  kMaxEndBytes  = 2;
    static constexpr Byte    kSelect       = 0x80;
    static constexpr Byte    kCommandPhase = 0x40;

    void         OnWrite       (Word offset, Byte value);
    void         OnRead        (Word offset, Byte value);
    std::string  FormatCommand () const;

    static size_t       GetShortOutCount (Byte code);
    static size_t       GetShortInCount  (Byte code);
    static std::string  FormatBytes      (const std::vector<Byte> & bytes);

    SiderCard                & m_card;
    Word                       m_ioStart     = 0;
    std::vector<std::string>   m_lines;
    std::vector<Byte>          m_command;
    std::vector<Byte>          m_extra;
    std::vector<Byte>          m_inBytes;
    std::vector<Byte>          m_endBytes;
    Byte                       m_status      = 0;
    Byte                       m_lastOut     = 0;
    Byte                       m_id          = 0;
    bool                       m_hasCommand  = false;
};
