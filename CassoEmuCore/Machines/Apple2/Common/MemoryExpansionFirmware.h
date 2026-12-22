#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryExpansionFirmware
//
//  Casso's firmware for the memory expansion card, assembled from
//  MemoryExpansion.s for a slot and a memory size: the slot page at $Cn00 and
//  the card's part of the expansion ROM space, $C800-$CEFF.
//
////////////////////////////////////////////////////////////////////////////////

class MemoryExpansionFirmware
{
public:
    static constexpr size_t  kSlotPageSize     = 0x100;
    static constexpr size_t  kExpansionRomSize = 0x700;

    HRESULT  Build       (int slot, int memoryKB, std::string & outErrors);
    bool     IsBuilt     () const { return !m_slotPage.empty(); }

    Byte     GetSlotByte (Word address) const { return m_slotPage[address & (kSlotPageSize - 1)]; }

    // `address` is in $C800-$CEFF.
    Byte     GetRomByte  (Word address) const { return m_expansionRom[address - kExpansionRomStart]; }

private:
    static constexpr Word    kSlotPages         = 0xC000;
    static constexpr Word    kExpansionRomStart = 0xC800;

    std::vector<Byte>  m_slotPage;
    std::vector<Byte>  m_expansionRom;
};
