#include "Pch.h"

#include "Debugger/HeatBankMap.h"
#include "Core/MemoryBus.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Apple2e/PremiumSoftCard.h"
#include "Machines/Apple2/Common/LanguageCard.h"
#include "Machines/Apple2/Common/Z80AddressMap.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HeatBankMap::Clear
//
////////////////////////////////////////////////////////////////////////////////

void HeatBankMap::Clear()
{
    m_bus        = nullptr;
    m_card       = nullptr;
    m_mmu        = nullptr;
    m_banks      = {};
    m_last       = 0;
    m_bankSpaces = 0;
    m_hasZ80     = false;

    m_regions.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatBankMap::SetAuxBanks
//
////////////////////////////////////////////////////////////////////////////////

void HeatBankMap::SetAuxBanks (const Apple2eMmu * mmu)
{
    m_banks = (mmu != nullptr) ? mmu->GetAuxBankRam() : std::span<const Byte>();
    m_mmu   = m_banks.empty()  ? nullptr              : mmu;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatBankMap::AddRegion
//
//  A buffer already added, as the same buffer can be reached two ways, is
//  not added again.
//
////////////////////////////////////////////////////////////////////////////////

void HeatBankMap::AddRegion (
    const Byte  * base,
    size_t        size,
    HeatSpace     space,
    Word          firstIndex)
{
    bool  isKnown = std::ranges::any_of (m_regions, [base] (const Region & region) { return region.base == base; });



    if (base == nullptr || size == 0 || isKnown)
    {
        return;
    }

    m_regions.push_back (Region { base, size, space, firstIndex });
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatBankMap::AddBank
//
//  The bank's 32K at its packed location; the spaces counted cover the
//  highest bank added.
//
////////////////////////////////////////////////////////////////////////////////

void HeatBankMap::AddBank (
    const Byte  * base,
    Byte          bank)
{
    HeatLocation  location = GetBankLocation (bank, kBankFirst);



    if (base == nullptr)
    {
        return;
    }

    AddRegion (base, kBankSize, location.space, location.index);

    m_bankSpaces = std::max (m_bankSpaces, (size_t) bank / kBanksPerSpace + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatBankMap::HasBank
//
////////////////////////////////////////////////////////////////////////////////

bool HeatBankMap::HasBank (Byte bank) const
{
    HeatLocation  location = GetBankLocation (bank, kBankFirst);



    return std::ranges::any_of (m_regions, [&location] (const Region & region)
    {
        return region.space == location.space && region.firstIndex == location.index;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatBankMap::GetBankLocation
//
////////////////////////////////////////////////////////////////////////////////

HeatLocation HeatBankMap::GetBankLocation (Byte bank, Word address)
{
    size_t  space = (size_t) HeatSpace::Banks + bank / kBanksPerSpace;
    size_t  index = (bank % kBanksPerSpace) * kBankSize + (Word) (address - kBankFirst);



    return HeatLocation { (HeatSpace) space, (Word) index };
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatBankMap::TryGetBankAddress
//
////////////////////////////////////////////////////////////////////////////////

bool HeatBankMap::TryGetBankAddress (
    const HeatLocation  & location,
    Byte                & outBank,
    Word                & outAddress)
{
    size_t  pair = 0;



    if (location.space < HeatSpace::Banks)
    {
        return false;
    }

    pair       = (size_t) location.space - (size_t) HeatSpace::Banks;
    outBank    = (Byte) (pair * kBanksPerSpace + location.index / kBankSize);
    outAddress = (Word) (kBankFirst + location.index % kBankSize);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatBankMap::HasSpace
//
////////////////////////////////////////////////////////////////////////////////

bool HeatBankMap::HasSpace (HeatSpace space) const
{
    if (space == HeatSpace::Cpu || space == HeatSpace::Rom)
    {
        return m_bus != nullptr;
    }

    return std::ranges::any_of (m_regions, [space] (const Region & region) { return region.space == space; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatBankMap::TryResolve
//
//  The byte the page tables point the access at, or, for a write the
//  language card takes, the byte the card stores it in; then the buffer that
//  byte is in. A byte in none of them, or no byte at all, from $C100 up is
//  ROM, except where a memory board doesn't have the selected bank.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatBankMap::TryResolve (
    Word            address,
    bool            isWrite,
    HeatLocation  & outLocation) const
{
    const Byte  * cell = nullptr;



    if (m_bus == nullptr || (address >= kIoFirst && address < kRomFirst))
    {
        return false;
    }

    cell = GetCell (address, isWrite);

    if (cell != nullptr && TryFindRegion (cell, outLocation))
    {
        return true;
    }

    if (address < kRomFirst || (cell != nullptr && m_mmu != nullptr && m_mmu->IsNoCell (cell)))
    {
        return false;
    }

    outLocation = HeatLocation { HeatSpace::Rom, address };
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatBankMap::GetZ80Location
//
////////////////////////////////////////////////////////////////////////////////

HeatLocation HeatBankMap::GetZ80Location (Word address, bool isPremium)
{
    if (!isPremium)
    {
        return HeatLocation { HeatSpace::Cpu, Z80AddressMap::ToApple (address) };
    }

    return HeatLocation { PremiumSoftCard::IsUnderText (address) ? HeatSpace::Rom : HeatSpace::Aux, address };
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatBankMap::GetCell
//
//  The byte the page tables point a read or a write of address at, or, for
//  a write the language card takes, the byte the card stores it in; null
//  for I/O, for a write nothing stores, and without a bus.
//
////////////////////////////////////////////////////////////////////////////////

const Byte * HeatBankMap::GetCell (Word address, bool isWrite) const
{
    const Byte  * page = nullptr;
    const Byte  * cell = nullptr;



    if (m_bus == nullptr || (address >= kIoFirst && address < kRomFirst))
    {
        return nullptr;
    }

    page = isWrite ? m_bus->GetShadowWritePage (address) : m_bus->GetShadowReadPage (address);

    if (page != nullptr)
    {
        cell = page + (address & 0xFF);
    }
    else if (isWrite && m_card != nullptr && address >= kLcFirst)
    {
        cell = m_card->GetWriteTarget (address);
    }

    return cell;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatBankMap::TryPeek
//
//  The Aux space's bytes are those of the selected bank.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatBankMap::TryPeek (
    HeatSpace   space,
    Word        index,
    Byte      & value) const
{
    if (space == HeatSpace::Aux && m_mmu != nullptr && m_mmu->GetAuxBank() != 0)
    {
        value = m_mmu->IsAuxBankInstalled() ? m_mmu->GetSelectedAuxRam()[index] : Byte { 0 };
        return m_mmu->IsAuxBankInstalled();
    }

    for (const Region & region : m_regions)
    {
        if (region.space == space && index >= region.firstIndex && (size_t) (index - region.firstIndex) < region.size)
        {
            value = region.base[index - region.firstIndex];
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatBankMap::TryFindRegion
//
//  A memory board's banks are checked first, with one test. Then the region the
//  last lookup found: an instruction's bytes and most of its data share one.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatBankMap::TryFindRegion (
    const Byte    * cell,
    HeatLocation  & outLocation) const
{
    size_t          count  = m_regions.size();
    size_t          index  = 0;
    const Region  * region = nullptr;
    size_t          offset = (size_t) ((uintptr_t) cell - (uintptr_t) m_banks.data());



    if (offset < m_banks.size())
    {
        outLocation = HeatLocation { HeatSpace::Aux, (Word) offset };
        return true;
    }

    for (size_t tried = 0; tried < count; tried++)
    {
        index  = (m_last + tried) % count;
        region = &m_regions[index];

        if (cell >= region->base && cell < region->base + region->size)
        {
            outLocation = HeatLocation { region->space, (Word) (region->firstIndex + (size_t) (cell - region->base)) };
            m_last      = index;
            return true;
        }
    }

    return false;
}





