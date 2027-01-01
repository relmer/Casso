#pragma once

#include "Pch.h"

#include "Debugger/HeatTypes.h"

class Apple2eMmu;
class LanguageCard;
class MemoryBus;





////////////////////////////////////////////////////////////////////////////////
//
//  HeatBankMap
//
//  Resolves an access the CPU made to where it landed. The bus's page tables
//  say which buffer a read or a write of an address reaches, and each RAM
//  buffer the machine has is added here with the space and index its first
//  byte stands at. A write into the language card's window, which the card
//  takes itself, lands where the card says. A byte in no buffer added is
//  ROM from $C100 up, and nothing below that: I/O is the CPU's alone.
//
//  A numbered 32K bank covers $2000-$9FFF. Two banks share a space from
//  HeatSpace::Banks on: bank n is at (n % 2) * 32K of space Banks + n / 2.
//  GetBankLocation and TryGetBankAddress convert between a bank's address
//  and that location, so no caller depends on the packing.
//
//  The banks of a memory board in the auxiliary slot are all in the Aux space,
//  so an access in any of them counts at its address. The index of a byte is its
//  offset in its bank, which one range test finds for every bank.
//
//  The Z80 of a SoftCard or a Z-RAM accesses the CPU's addresses in another
//  order. A Premium SoftCard IIe's accesses aux RAM directly, except for the
//  text page at $0400, which is separate memory on the card. That page is at
//  $0400 in the Rom space, where there is no ROM.
//
////////////////////////////////////////////////////////////////////////////////

class HeatBankMap
{
public:
    static constexpr Word    kIoFirst       = 0xC000;
    static constexpr Word    kRomFirst      = 0xC100;
    static constexpr Word    kLcFirst       = 0xD000;
    static constexpr Word    kBankFirst     = 0x2000;
    static constexpr Word    kBankLast      = 0x9FFF;
    static constexpr size_t  kBankSize      = 0x8000;
    static constexpr size_t  kBanksPerSpace = 2;

    void   Clear            ();
    void   SetBus           (const MemoryBus * bus)        { m_bus = bus; }
    void   SetLanguageCard  (const LanguageCard * card)    { m_card = card; }
    void   SetAuxBanks      (const Apple2eMmu * mmu);
    void   SetHasZ80        (bool hasZ80)                  { m_hasZ80 = hasZ80; }
    bool   HasZ80           () const                       { return m_hasZ80; }
    void   AddRegion        (const Byte * base, size_t size, HeatSpace space, Word firstIndex);

    //  A numbered bank's 32K, the bytes the CPU reaches at $2000-$9FFF with
    //  the bank selected; whether the map has the bank; and how many spaces
    //  the banks added take.
    void    AddBank           (const Byte * base, Byte bank);
    bool    HasBank           (Byte bank) const;
    size_t  GetBankSpaceCount () const { return m_bankSpaces; }

    //  Where an address of a numbered bank is counted, and the bank and
    //  address of a location in a bank's space; false for any other space.
    static HeatLocation  GetBankLocation   (Byte bank, Word address);
    static bool          TryGetBankAddress (const HeatLocation & location, Byte & outBank, Word & outAddress);

    //  Whether the machine has memory in the space: a buffer added for it,
    //  or, for Rom, a bus.
    bool   HasSpace         (HeatSpace space) const;
    bool   HasLanguageCard  () const { return m_card != nullptr; }

    //  Where a read or a write of address lands now; false for I/O, and for
    //  everything without a bus.
    bool   TryResolve       (Word address, bool isWrite, HeatLocation & outLocation) const;

    //  Where the counts for one of a Z80's addresses are: the Cpu space for the
    //  Z80 on the bus, or the memory of a Premium SoftCard IIe.
    static HeatLocation  GetZ80Location (Word address, bool isPremium);

    //  The byte a read or a write of address reaches now, which a write is
    //  about to replace; null for I/O and for a write no memory takes.
    const Byte * GetCell    (Word address, bool isWrite) const;

    //  The byte a RAM space holds at an index, read from the buffer added
    //  for it; false where no buffer holds it, and for the Cpu and Rom
    //  spaces, which have none.
    bool   TryPeek          (HeatSpace space, Word index, Byte & value) const;

private:
    struct Region
    {
        const Byte  * base       = nullptr;
        size_t        size       = 0;
        HeatSpace     space      = HeatSpace::Cpu;
        Word          firstIndex = 0;
    };

    bool   TryFindRegion    (const Byte * cell, HeatLocation & outLocation) const;

    const MemoryBus        * m_bus        = nullptr;
    const LanguageCard     * m_card       = nullptr;
    const Apple2eMmu       * m_mmu        = nullptr;   // set only with a memory board
    std::span<const Byte>    m_banks;   // the board's banks other than 0
    std::vector<Region>      m_regions;
    size_t                   m_bankSpaces = 0;
    bool                     m_hasZ80     = false;
    mutable size_t           m_last       = 0;   // the region the last lookup found
};
