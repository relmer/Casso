#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebugAddressSpace
//
//  Which memory an address is in. CurrentView is the memory the CPU
//  accesses at that address now; the others are fixed whatever the
//  registers select, so an address in them reads the same bytes in any
//  machine state.
//
////////////////////////////////////////////////////////////////////////////////

enum class DebugAddressSpace : Byte
{
    CurrentView,
    System,
    Bank,
    Rom,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DebugAddress
//
//  A 16-bit address with the memory it is in, the form every debugger
//  feature uses on a machine with banked memory. A Word converts to the
//  current view, so code written for a 64K address space works as written
//  on every machine without banks.
//
//  The text form is Apple's `b:nnnn` for a bank, `S:nnnn` for the system
//  bank and `R:nnnn` for the ROM; a command mode where `:` already has a
//  meaning uses `/` in its place.
//
////////////////////////////////////////////////////////////////////////////////

class DebugAddress
{
public:
    static constexpr Word  kFirstBanked = 0x2000;
    static constexpr Word  kLastBanked  = 0x9FFF;
    static constexpr Byte  kLastBank    = 0x0E;
    static constexpr char  kColon       = ':';
    static constexpr char  kSlash       = '/';

    static constexpr std::string_view  kBankWord   = "BANK";
    static constexpr std::string_view  kSystemWord = "SYSTEM";
    static constexpr std::string_view  kRomWord    = "ROM";

    constexpr DebugAddress () = default;
    constexpr DebugAddress (Word address) : m_packed (address) {}

    static DebugAddress  MakeBank   (Byte bank, Word address);
    static DebugAddress  MakeSystem (Word address);
    static DebugAddress  MakeRom    (Word address);

    //  An address in the same space and bank as space.
    static DebugAddress  MakeInSpace (const DebugAddress & space, Word address) { return DebugAddress (space.GetSpace(), space.GetBank(), address); }

    Word               GetAddress       () const { return (Word) m_packed; }
    DebugAddressSpace  GetSpace         () const { return (DebugAddressSpace) (Byte) (m_packed >> kSpaceShift); }
    Byte               GetBank          () const { return (Byte) (m_packed >> kBankShift); }
    bool               IsCurrentView    () const { return GetSpace() == DebugAddressSpace::CurrentView; }
    bool               IsInBankedRegion () const { return GetAddress() >= kFirstBanked && GetAddress() <= kLastBanked; }

    bool               operator==       (const DebugAddress & other) const = default;

    bool               IsSameSpace      (const DebugAddress & other) const { return GetSpace() == other.GetSpace() && GetBank() == other.GetBank(); }
    bool               IsInScope        (const DebugAddress & access) const { return IsCurrentView() || IsSameSpace (access); }

    bool               Matches          (const DebugAddress & access) const;

    static HRESULT     Parse            (std::string_view text, char separator, DebugAddress & out);
    std::string        Format           (char separator) const;
    std::string        FormatPrefix     (char separator) const;
    std::string        GetWord          () const;

    //  The address as a list has it: `$0300`, and in a bank `BANK2:$3000`.
    std::string        FormatListed     () const;
    HRESULT            Validate         (size_t bankCount) const;

    static std::string FormatBankRule   (size_t bankCount);

private:
    static constexpr int  kSpaceShift = 16;
    static constexpr int  kBankShift  = 24;

    constexpr DebugAddress (DebugAddressSpace space, Byte bank, Word address) :
        m_packed (((uint32_t) bank << kBankShift) | ((uint32_t) space << kSpaceShift) | address)
    {
    }

    static HRESULT     ParseSpace       (std::string_view word, DebugAddress & out);
    static HRESULT     ParseHex16       (std::string_view text, Word & out);

    //  The address in the low word, then the space, then the bank. It is one
    //  value because the call recorder copies a DebugAddress for each
    //  instruction, and a copy of fields just written one at a time waits for
    //  the writes.
    uint32_t           m_packed = 0;
};
