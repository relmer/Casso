#pragma once

#include "Pch.h"

struct IoEvent;





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceEventText
//
//  What the drive, DOS, memory, interrupt and device logs' panes list for an
//  entry, and the network log's for a register write, a command and a DHCP
//  message: the device it came from, and what happened.
//
////////////////////////////////////////////////////////////////////////////////

class DeviceEventText
{
public:
    static std::string  Format       (const IoEvent & entry, std::span<const Byte> bytes);
    static std::string  GetSource    (const IoEvent & entry);
    static bool         HasAddress   (const IoEvent & entry);

    //  Whether the entry's `block` is the address of the instruction the CPU
    //  was at.
    static bool         HasInstruction (const IoEvent & entry);

    //  An interrupt request's directions of movement, as "moved left and up",
    //  or empty for one that is not for a movement.
    static std::string  GetMovement    (const IoEvent & entry);

    //  The block a two-sided 3.5-inch disk's sector is in. The outer tracks
    //  have more sectors than the inner ones, in five zones of 16 tracks.
    static uint32_t     GetFloppyBlock (int track, int side, int sector);

    //  The program's handler for an interrupt the CPU took, which is the
    //  address in its vector unless the ROM jumps to another; 0 for unknown.
    static Word         GetHandler     (const IoEvent & entry);

    //  "IRQ", "NMI", or "BRK" for an interrupt the CPU serviced.
    static const char * GetInterruptName (const IoEvent & entry);

    //  A ProDOS call's name and a ProDOS error's meaning; the same for
    //  DOS 3.3's file manager. Empty for an unknown number.
    static std::string  GetProDosCall  (Byte call);
    static std::string  GetProDosError (Byte error);
    static std::string  GetDosCall     (Byte call);
    static std::string  GetDosError    (Byte error);
    static std::string  GetSectorCall  (Byte call);
    static std::string  GetSectorError (Byte error);

    //  A W5100 register's name in the data sheet, with the number of the byte
    //  in one of several bytes: S0_DIPR2.
    static std::string  GetNetworkRegister (uint32_t address);
    static std::string  FormatIp           (uint32_t address);

private:
    static std::string  FormatProDosCall (const IoEvent & entry, const std::string & path);
    static std::string  FormatDosCall    (const IoEvent & entry, const std::string & name);
    static std::string  FormatReturn     (const IoEvent & entry);
    static std::string  FormatTaken      (const IoEvent & entry);
    static std::string  FormatMapBits    (uint16_t turnedOn, uint16_t turnedOff);
    static std::string  FormatCommand    (const IoEvent & entry);
    static std::string  FormatDhcp       (const IoEvent & entry);
    static std::string  FormatNumber     (const std::string & name, const char * kind, Byte number);
    static std::string  FormatFailure    (const std::string & call, Byte error, const std::string & meaning);
};
