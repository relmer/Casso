#include "Pch.h"

#include "Debugger/DebugMemoryView.h"

#include "Debugger/DebugZ80.h"
#include "Devices/RomDevice.h"
#include "Machines/Apple2/Apple2c/Apple2cRomBank.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Apple2e/PremiumSoftCard.h"
#include "Machines/Apple2/Common/CxxxRomRouter.h"
#include "Machines/Apple2/Common/ExpansionRomBus.h"
#include "Machines/Apple2/Common/LanguageCard.h"
#include "Machines/Apple2/Common/Z80AddressMap.h"
#include "Shell/MachineHost.h"
#include "Debugger/DebugMemoryImage.h"
#include "Debugger/IDebugTarget.h"
#include "Devices/RamDevice.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::DebugMemoryView
//
////////////////////////////////////////////////////////////////////////////////

DebugMemoryView::DebugMemoryView (MachineHost & host) :
    m_host (host)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::TryPeek
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::TryPeek (Word address, Byte & value) const
{
    return m_isZ80Space ? TryPeekZ80 (address, value) : TryPeekApple (address, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::TryPeekZ80
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::TryPeekZ80 (Word address, Byte & value) const
{
    PremiumSoftCard  * card = DebugZ80::Find (m_host).premiumCard;



    if (card != nullptr)
    {
        value = card->PeekMemory (address);
        return true;
    }

    return TryPeekApple (Z80AddressMap::ToApple (address), value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::GetSpaceCard
//
////////////////////////////////////////////////////////////////////////////////

PremiumSoftCard * DebugMemoryView::GetSpaceCard() const
{
    return m_isZ80Space ? DebugZ80::Find (m_host).premiumCard : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::ToApple
//
////////////////////////////////////////////////////////////////////////////////

Word DebugMemoryView::ToApple (Word address) const
{
    return m_isZ80Space ? Z80AddressMap::ToApple (address) : address;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::TryPeekApple
//
//  $0000-$BFFF and $D000-$FFFF come from the bus's shadow read pages, which
//  hold what the MMU and language card mapped even while a page is watched.
//  $C100-$CFFF comes from the Cxxx ROM router's own peek on machines that have
//  one. Where nothing is mapped, a ROM device's image answers. $C000-$C0FF is
//  never read.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::TryPeekApple (Word address, Byte & value) const
{
    Byte        * page = nullptr;
    Apple2eMmu  * mmu  = m_host.GetMmu();



    value = 0;

    if (IsInSpace (address))
    {
        value = m_isSpaceEmpty ? kNoRamByte : *GetSpaceByte (address);
        return true;
    }

    if (address >= kIoFirst && address <= kIoLast)
    {
        return false;
    }

    if (address >= kSlotRomFirst && address <= kSlotRomLast && mmu != nullptr)
    {
        return mmu->GetCxxxRouter()->TryPeek (address, value);
    }

    page = m_host.GetMemoryBus().GetShadowReadPage (address);

    if (page != nullptr)
    {
        value = page[address & kPageMask];
        return true;
    }

    return TryPeekRomDevice (address, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::CopyAll
//
//  The answers TryPeek and GetRegion give, page by page: a page the bus maps
//  directly is copied whole, I/O is what TryPeekIo reads, and only the slot
//  ROM pages and any page no device maps directly are read a byte at a time.
//
////////////////////////////////////////////////////////////////////////////////

void DebugMemoryView::CopyAll (DebugMemoryImage & image) const
{
    MemoryBus  & bus   = m_host.GetMemoryBus();
    Byte       * page  = nullptr;
    size_t       first = 0;



    for (size_t address = 0; address < DebugMemoryImage::kBytes; address++)
    {
        image.fetched[address] = bus.IsFetched ((Word) address);
    }

    for (size_t index = 0; index < DebugMemoryImage::kPages; index++)
    {
        first                = index * DebugMemoryImage::kPageBytes;
        image.regions[index] = GetRegion ((Word) first);
        page                 = bus.GetShadowReadPage ((Word) first);

        if (first >= kIoFirst && first <= kIoLast)
        {
            for (size_t offset = 0; offset < DebugMemoryImage::kPageBytes; offset++)
            {
                image.readable[first + offset] = TryPeekIo ((Word) (first + offset), image.bytes[first + offset]);
            }

            continue;
        }

        if (page != nullptr && (first < kSlotRomFirst || first > kSlotRomLast))
        {
            std::copy_n (page, DebugMemoryImage::kPageBytes, image.bytes.begin() + first);

            for (size_t offset = 0; offset < DebugMemoryImage::kPageBytes; offset++)
            {
                image.readable[first + offset] = true;
            }

            continue;
        }

        for (size_t offset = 0; offset < DebugMemoryImage::kPageBytes; offset++)
        {
            image.readable[first + offset] = TryPeek ((Word) (first + offset), image.bytes[first + offset]);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::TryPeekIo
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::TryPeekIo (Word address, Byte & value) const
{
    PremiumSoftCard  * card = GetSpaceCard();



    if (card != nullptr)
    {
        value = card->PeekMemory (address);
        return true;
    }

    return m_host.GetMemoryBus().TryPeekIo (ToApple (address), value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::TryPoke
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::TryPoke (Word address, Byte value)
{
    PremiumSoftCard  * card = GetSpaceCard();



    if (card != nullptr)
    {
        card->PokeMemory (address, value);
        return true;
    }

    return TryPokeApple (ToApple (address), value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::TryPokeApple
//
//  Below $C000 a poke lands where a CPU write would. In $D000-$FFFF it lands
//  in language-card RAM while that RAM is the read source, so the new byte is
//  the one the CPU and the debugger then see. ROM and I/O are not writable.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::TryPokeApple (Word address, Byte value)
{
    MemoryBus     & bus    = m_host.GetMemoryBus();
    MemoryRegion    region = GetAppleRegion (address);
    Byte          * page   = nullptr;



    if (IsInSpace (address))
    {
        WriteSpace (address, value);
        return true;
    }

    if (address < kIoFirst)
    {
        page = bus.GetShadowWritePage (address);
    }
    else if (region == MemoryRegion::LcBank1 || region == MemoryRegion::LcBank2)
    {
        page = bus.GetShadowReadPage (address);
    }

    if (page == nullptr)
    {
        return false;
    }

    page[address & kPageMask] = value;
    bus.MarkPointerWritten (&page[address & kPageMask]);
    bus.MarkVideoDirty();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::TryPatch
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::TryPatch (Word address, Byte value)
{
    PremiumSoftCard  * card = GetSpaceCard();



    if (card != nullptr)
    {
        card->PokeMemory (address, value);
        return true;
    }

    return TryPatchApple (ToApple (address), value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::TryPatchApple
//
//  What a memory window's edit does: RAM and language-card RAM take it in
//  the bank the window shows, ROM takes it into the image the CPU reads from, and an I/O
//  address is not written, since writing one is a side effect only OUT may cause.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::TryPatchApple (Word address, Byte value)
{
    MemoryRegion  region  = GetAppleRegion (address);
    bool          patched = false;



    if (IsInSpace (address))
    {
        WriteSpace (address, value);
        return true;
    }

    switch (region)
    {
    case MemoryRegion::Io:
        break;

    case MemoryRegion::Rom:
    case MemoryRegion::SlotRom:
        patched = TryPatchRom (address, value);
        break;

    default:
        patched = TryPokeShown (address, value);
        break;
    }

    if (patched)
    {
        m_host.GetMemoryBus().MarkVideoDirty();
    }

    return patched;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::TryPokeShown
//
//  RAM written in the bank a read shows, which is the bank a memory window
//  shows. With RAMRD and RAMWRT apart, a CPU write lands in the other bank.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::TryPokeShown (Word address, Byte value)
{
    Byte  * page = m_host.GetMemoryBus().GetShadowReadPage (address);



    if (page == nullptr)
    {
        return false;
    }

    page[address & kPageMask] = value;
    m_host.GetMemoryBus().MarkPointerWritten (&page[address & kPageMask]);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::TryPatchRom
//
//  The //c's bank switcher goes first, because a patch there has to reach the
//  bank's own image as well as the live copies. Otherwise the router answers
//  for $C100-$CFFF, the language card for $D000-$FFFF, and a ROM device for a
//  machine with neither.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::TryPatchRom (Word address, Byte value)
{
    Apple2cRomBank  * romBank = m_host.GetApple2cRomBank();
    Apple2eMmu      * mmu     = m_host.GetMmu();
    LanguageCard    * lc      = m_host.GetRefs().languageCard;
    RomDevice       * rom     = nullptr;



    if (romBank != nullptr)
    {
        return romBank->TryPatch (address, value);
    }

    if (address >= kSlotRomFirst && address <= kSlotRomLast)
    {
        return mmu != nullptr && mmu->GetCxxxRouter()->TryPatch (address, value);
    }

    if (lc != nullptr && lc->TryPatchRom (address, value))
    {
        return true;
    }

    for (const BusEntry & entry : m_host.GetMemoryBus().GetEntries())
    {
        if (address >= entry.start && address <= entry.end)
        {
            rom = dynamic_cast<RomDevice *> (entry.device);
            return rom != nullptr && rom->TryPatch (address, value);
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::TryGetExpansionRomSlot
//
//  From the cards' shared expansion space. On a machine with slots the slot
//  is 0 when no card's expansion ROM is selected, or no card has one.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::TryGetExpansionRomSlot (int & slot) const
{
    const Apple2eMmu       * mmu = m_host.GetMmu();
    const ExpansionRomBus  * bus = m_host.GetRefs().expansionRomBus;



    slot = 0;

    if (mmu != nullptr && !mmu->GetCxxxRouter()->HasExternalSlots())
    {
        return false;
    }

    slot = (bus != nullptr) ? bus->GetSelectedSlot() : 0;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::MakeSourceKey
//
////////////////////////////////////////////////////////////////////////////////

uint16_t DebugMemoryView::MakeSourceKey (MemoryRegion region, Word address, int slot)
{
    constexpr Word  kExpansionRomFirst = 0xC800;
    bool            isExpansion        = region == MemoryRegion::SlotRom && address >= kExpansionRomFirst;



    return (uint16_t) (((int) region + 1) | (isExpansion ? (slot + 1) << 8 : 0));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::GetSourceKey
//
////////////////////////////////////////////////////////////////////////////////

uint16_t DebugMemoryView::GetSourceKey (Word address) const
{
    MemoryRegion  region = GetRegion (address);
    int           slot   = 0;



    //  The slot is part of the key only for slot ROM.
    if (region == MemoryRegion::SlotRom && !TryGetExpansionRomSlot (slot))
    {
        slot = 0;
    }

    return MakeSourceKey (region, address, slot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::GetRegion
//
//  The Premium SoftCard IIe's memory is the machine's auxiliary memory.
//
////////////////////////////////////////////////////////////////////////////////

MemoryRegion DebugMemoryView::GetRegion (Word address) const
{
    return (GetSpaceCard() != nullptr) ? MemoryRegion::AuxRam : GetAppleRegion (ToApple (address));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::GetAppleRegion
//
////////////////////////////////////////////////////////////////////////////////

MemoryRegion DebugMemoryView::GetAppleRegion (Word address) const
{
    Apple2eMmu    * mmu = m_host.GetMmu();
    LanguageCard  * lc  = m_host.GetRefs().languageCard;



    if (IsInSpace (address))
    {
        return m_spaceRegion;
    }

    if (address >= kIoFirst && address <= kIoLast)
    {
        return MemoryRegion::Io;
    }

    if (address >= kSlotRomFirst && address <= kSlotRomLast)
    {
        return (mmu != nullptr && mmu->GetCxxxRouter()->IsInternalRomSelected (address)) ? MemoryRegion::Rom
                                                                                          : MemoryRegion::SlotRom;
    }

    if (address < kIoFirst)
    {
        return IsAuxPage (m_host.GetMemoryBus().GetShadowReadPage (address)) ? MemoryRegion::AuxRam
                                                                             : MemoryRegion::MainRam;
    }

    if (lc != nullptr && lc->IsReadRam())
    {
        return lc->IsBank2() ? MemoryRegion::LcBank2 : MemoryRegion::LcBank1;
    }

    return MemoryRegion::Rom;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::TryPeekRom
//
//  The ROM a language card banks $D000-$FFFF over, else any ROM device
//  covering the address, even where the bus maps RAM or another device
//  there first.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::TryPeekRom (Word address, Byte & value) const
{
    LanguageCard  * lc = m_host.GetRefs().languageCard;



    value = 0;

    if (GetSpaceCard() != nullptr)
    {
        return false;
    }

    address = ToApple (address);

    if (lc != nullptr && address >= kLcFirst)
    {
        value = lc->ReadRom (address);
        return true;
    }

    for (const BusEntry & entry : m_host.GetMemoryBus().GetEntries())
    {
        const RomDevice  * rom = dynamic_cast<const RomDevice *> (entry.device);



        if (rom != nullptr && address >= entry.start && address <= entry.end)
        {
            value = rom->GetData()[address - entry.start];
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::TryPeekRomDevice
//
//  The first bus entry covering address answers only if it is a ROM device,
//  whose image can be read directly. Any other device is left alone.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::TryPeekRomDevice (Word address, Byte & value) const
{
    const RomDevice  * rom = nullptr;



    for (const BusEntry & entry : m_host.GetMemoryBus().GetEntries())
    {
        if (address < entry.start || address > entry.end)
        {
            continue;
        }

        rom = dynamic_cast<const RomDevice *> (entry.device);

        if (rom == nullptr)
        {
            return false;
        }

        value = rom->GetData()[address - entry.start];
        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::IsAuxPage
//
//  True when page points into the //e MMU's auxiliary RAM.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::IsAuxPage (const Byte * page) const
{
    const Apple2eMmu  * mmu = m_host.GetMmu();



    return mmu != nullptr && page != nullptr && (mmu->IsAuxCell (page) || mmu->IsNoCell (page));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::GetSpaces
//
//  MAIN and AUX cover $0000-$BFFF on a machine with an MMU. LC1 and LC2
//  cover $D000-$FFFF on a machine with a language card, and AUXLC1 and
//  AUXLC2 do too when it has an MMU. On a machine with a Z80, Z80 covers the
//  Z80's addresses and M6502 the current view of the 6502's.
//
////////////////////////////////////////////////////////////////////////////////

void DebugMemoryView::GetSpaces (std::vector<DebugMemorySpace> & spaces) const
{
    bool  hasMmu = m_host.GetMmu() != nullptr;



    spaces.clear();

    if (hasMmu && m_host.GetRefs().mainRamDev != nullptr)
    {
        spaces.push_back (DebugMemorySpace { "MAIN", 0x0000, kLowRamLast });
        spaces.push_back (DebugMemorySpace { "AUX",  0x0000, kLowRamLast });
    }

    if (m_host.GetRefs().languageCard != nullptr)
    {
        spaces.push_back (DebugMemorySpace { "LC1", kLcFirst, kLcLast });
        spaces.push_back (DebugMemorySpace { "LC2", kLcFirst, kLcLast });

        if (hasMmu)
        {
            spaces.push_back (DebugMemorySpace { "AUXLC1", kLcFirst, kLcLast });
            spaces.push_back (DebugMemorySpace { "AUXLC2", kLcFirst, kLcLast });
        }
    }

    if (DebugZ80::Find (m_host).cpu != nullptr)
    {
        spaces.push_back (DebugMemorySpace { DebugMemorySpace::kpszZ80,   0x0000, kLcLast });
        spaces.push_back (DebugMemorySpace { DebugMemorySpace::kpszM6502, 0x0000, kLcLast });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::TrySelectSpace
//
//  An empty word returns to the current view. A word GetSpaces doesn't list
//  selects nothing and returns false. With a memory board in the auxiliary
//  slot, AUX is the bank its register selects.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::TrySelectSpace (const std::string & word)
{
    Apple2eMmu  * mmu     = m_host.GetMmu();
    RamDevice   * mainRam = m_host.GetRefs().mainRamDev;
    bool          isKnown = word.empty();
    bool          hasZ80  = DebugZ80::Find (m_host).cpu != nullptr;



    m_spaceBase    = nullptr;
    m_spaceHigh    = nullptr;
    m_isSpaceEmpty = false;
    m_isZ80Space   = hasZ80 && word == DebugMemorySpace::kpszZ80;

    if (hasZ80 && (m_isZ80Space || word == DebugMemorySpace::kpszM6502))
    {
        isKnown = true;
    }
    else if (TrySelectLcSpace (word))
    {
        isKnown = true;
    }
    else if (word == "MAIN" && mmu != nullptr && mainRam != nullptr)
    {
        m_spaceBase   = mainRam->GetData();
        m_spaceFirst  = mainRam->GetStart();
        m_spaceLast   = std::min<Word> (mainRam->GetEnd(), kLowRamLast);
        m_spaceRegion = MemoryRegion::MainRam;
        isKnown       = true;
    }
    else if (word == "AUX" && mmu != nullptr)
    {
        m_isSpaceEmpty = !mmu->IsAuxBankInstalled();
        m_spaceBase    = m_isSpaceEmpty ? mmu->GetAuxBuffer() : mmu->GetSelectedAuxRam();
        m_spaceFirst   = 0x0000;
        m_spaceLast    = kLowRamLast;
        m_spaceRegion  = MemoryRegion::AuxRam;
        isKnown        = true;
    }

    return isKnown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::TrySelectLcSpace
//
//  A language card space: bank 1 or bank 2 at $D000-$DFFF and the high RAM
//  at $E000-$FFFF, main or aux. Returns false for any other word. A memory
//  board's banks other than 0 have their language card memory at the end, in
//  the order bank 1, bank 2, and the high RAM.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::TrySelectLcSpace (const std::string & word)
{
    LanguageCard  * lc      = m_host.GetRefs().languageCard;
    Apple2eMmu    * mmu     = m_host.GetMmu();
    bool            isAux   = word.starts_with ("AUX");
    std::string     bank    = isAux ? word.substr (3) : word;
    Byte          * window  = nullptr;



    if (lc == nullptr || (bank != "LC1" && bank != "LC2") || (isAux && mmu == nullptr))
    {
        return false;
    }

    m_spaceBase   = (bank == "LC1") ? lc->GetBank1 (isAux) : lc->GetBank2 (isAux);
    m_spaceHigh   = lc->GetHighRam (isAux);
    m_spaceFirst  = kLcFirst;
    m_spaceLast   = kLcLast;
    m_spaceRegion = (bank == "LC1") ? MemoryRegion::LcBank1 : MemoryRegion::LcBank2;

    if (isAux && mmu->GetAuxBank() != 0)
    {
        m_isSpaceEmpty = !mmu->IsAuxBankInstalled();
    }

    if (isAux && mmu->GetAuxBank() != 0 && !m_isSpaceEmpty)
    {
        window      = mmu->GetSelectedAuxRam() + kAuxRamSize - LanguageCard::kAuxRamSize;
        m_spaceBase = window + ((bank == "LC1") ? 0 : LanguageCard::kAuxBank2Offset);
        m_spaceHigh = window + LanguageCard::kAuxHighOffset;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::IsInSpace
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::IsInSpace (Word address) const
{
    return m_spaceBase != nullptr && address >= m_spaceFirst && address <= m_spaceLast;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::GetSpaceByte
//
//  The selected space's byte at an address IsInSpace accepts.
//
////////////////////////////////////////////////////////////////////////////////

Byte * DebugMemoryView::GetSpaceByte (Word address) const
{
    if (m_spaceHigh != nullptr && address >= kLcHighFirst)
    {
        return &m_spaceHigh[address - kLcHighFirst];
    }

    return &m_spaceBase[address - m_spaceFirst];
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::WriteSpace
//
//  A write into the selected space marks the byte written and the video
//  dirty, as a write through the bus does. A bank that isn't installed has
//  nowhere for it.
//
////////////////////////////////////////////////////////////////////////////////

void DebugMemoryView::WriteSpace (Word address, Byte value)
{
    MemoryBus  & bus  = m_host.GetMemoryBus();
    Byte       * cell = GetSpaceByte (address);



    if (m_isSpaceEmpty)
    {
        return;
    }

    *cell = value;
    bus.MarkPointerWritten (cell);
    bus.MarkVideoDirty();
}
