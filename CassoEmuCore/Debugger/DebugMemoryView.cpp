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
#include "Machines/Apple3/Apple3System.h"
#include "Shell/MachineHost.h"
#include "Debugger/DebugAddress.h"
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
//  one. On an Apple /// the slot ROM pages and the top page, where the VIAs
//  are, have no shadow page, and the MMU reads them without side effects.
//  Where nothing is mapped, the byte is read from a ROM device's image.
//  $C000-$C0FF is never read.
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

    if (m_host.GetApple3() != nullptr && address >= kSlotRomFirst)
    {
        return m_host.GetApple3()->GetMmu().TryPeekIo (address, value);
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
//  This runs for every view the debugger builds, so the bits that most bytes
//  have in common are set together.
//
////////////////////////////////////////////////////////////////////////////////

void DebugMemoryView::CopyAll (DebugMemoryImage & image) const
{
    MemoryBus  & bus   = m_host.GetMemoryBus();
    Byte       * page  = nullptr;
    size_t       first = 0;



    image.readable.set();
    CopyFetched (image);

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
//  DebugMemoryView::CopyFetched
//
//  Each byte's fetch bit, as MemoryBus::IsFetched returns it. Few bytes are
//  fetched, so eight at a time are passed over when none is.
//
////////////////////////////////////////////////////////////////////////////////

void DebugMemoryView::CopyFetched (DebugMemoryImage & image) const
{
    Byte * const  * table = m_host.GetMemoryBus().GetFetchTable();
    uint64_t        eight = 0;



    image.fetched.reset();

    for (size_t address = 0; address < DebugMemoryImage::kBytes; address += sizeof (eight))
    {
        const Byte  * page = table[address / DebugMemoryImage::kPageBytes];



        if (page == nullptr)
        {
            continue;
        }

        page += address % DebugMemoryImage::kPageBytes;
        std::memcpy (&eight, page, sizeof (eight));

        for (size_t offset = 0; eight != 0 && offset < sizeof (eight); offset++)
        {
            if (page[offset] != 0)
            {
                image.fetched.set (address + offset);
            }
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
        if (m_apple3Space.GetSpace() == DebugAddressSpace::Rom)
        {
            return false;
        }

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
//  From the cards' shared expansion space, or the Apple ///'s slots. On a
//  machine with slots the slot is 0 when no card's expansion ROM is
//  selected, or no card has one.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::TryGetExpansionRomSlot (int & slot) const
{
    const Apple2eMmu       * mmu = m_host.GetMmu();
    const ExpansionRomBus  * bus = m_host.GetRefs().expansionRomBus;



    slot = 0;

    if (m_host.GetApple3() != nullptr)
    {
        slot = m_host.GetApple3()->GetSlots().GetSelectedSlot();
        return true;
    }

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
//  DebugMemoryView::GetSourceSpace
//
//  A key has its region, plus one, in the low byte.
//
////////////////////////////////////////////////////////////////////////////////

DebugAddress DebugMemoryView::GetSourceSpace (uint16_t source)
{
    static constexpr uint16_t  kRegionMask = 0xFF;
    int                        region      = (source & kRegionMask) - 1;



    if (region >= (int) MemoryRegion::Bank0 && region <= (int) MemoryRegion::BankLast)
    {
        return DebugAddress::MakeBank ((Byte) (region - (int) MemoryRegion::Bank0), 0);
    }

    return (region == (int) MemoryRegion::SystemBank) ? DebugAddress::MakeSystem (0) : DebugAddress();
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
//  Z80's addresses and M6502 the current view of the 6502's. The Apple /// has
//  a BANKb row on $2000-$9FFF for each installed bank, SYSTEM on $0000-$1FFF
//  and $A000-$FFFF, and ROM on $F000-$FFFF.
//
////////////////////////////////////////////////////////////////////////////////

void DebugMemoryView::GetSpaces (std::vector<DebugMemorySpace> & spaces) const
{
    constexpr Word    kSystemLowLast   = 0x1FFF;
    constexpr Word    kSystemHighFirst = 0xA000;
    constexpr Word    kRomFirst        = 0xF000;
    bool              hasMmu           = m_host.GetMmu() != nullptr;
    Apple3System    * apple3           = m_host.GetApple3();
    size_t            bankCount        = 0;



    spaces.clear();

    if (apple3 != nullptr)
    {
        bankCount = apple3->GetMmu().GetBankCount();

        for (size_t bank = 0; bank < bankCount; bank++)
        {
            spaces.push_back (DebugMemorySpace { std::format ("{}{:X}", DebugAddress::kBankWord, bank), DebugAddress::kFirstBanked, DebugAddress::kLastBanked });
        }

        spaces.push_back (DebugMemorySpace { std::string (DebugAddress::kSystemWord), 0x0000,           kSystemLowLast });
        spaces.push_back (DebugMemorySpace { std::string (DebugAddress::kSystemWord), kSystemHighFirst, kLcLast        });
        spaces.push_back (DebugMemorySpace { std::string (DebugAddress::kRomWord),    kRomFirst,        kLcLast        });
        return;
    }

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
//  DebugMemoryView::CopySpaces
//
//  The spaces are selected on a copy of the view, so the caller's selection
//  doesn't change. A page's bytes are contiguous in every space.
//
////////////////////////////////////////////////////////////////////////////////

void DebugMemoryView::CopySpaces (std::vector<DebugSpaceImage> & images) const
{
    DebugMemoryView                view   = *this;
    std::vector<DebugMemorySpace>  spaces;



    GetSpaces (spaces);
    images.clear();
    images.reserve (spaces.size());

    for (DebugMemorySpace & space : spaces)
    {
        DebugSpaceImage  image;
        size_t           count = (size_t) space.last - space.first + 1;



        if (!view.TrySelectSpace (space.word) || !view.IsInSpace (space.first))
        {
            continue;
        }

        image.region = view.m_spaceRegion;
        image.bytes.resize (count);

        for (size_t at = 0; at < count && view.IsInSpace ((Word) (space.first + at)); at += DebugMemoryImage::kPageBytes)
        {
            std::copy_n (view.GetSpaceByte ((Word) (space.first + at)), DebugMemoryImage::kPageBytes, image.bytes.begin() + at);
        }

        image.space = std::move (space);
        images.push_back (std::move (image));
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
    m_apple3Space  = DebugAddress();
    m_isSpaceEmpty = false;
    m_isZ80Space   = hasZ80 && word == DebugMemorySpace::kpszZ80;

    if (hasZ80 && (m_isZ80Space || word == DebugMemorySpace::kpszM6502))
    {
        isKnown = true;
    }
    else if (TrySelectLcSpace (word) || TrySelectApple3Space (word))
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
//  DebugMemoryView::TrySelectApple3Space
//
//  An Apple /// space: BANKb for an installed bank, SYSTEM or ROM. Returns
//  false for any other word and on any other machine.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::TrySelectApple3Space (const std::string & word)
{
    HRESULT          hr       = S_OK;
    Apple3System   * apple3   = m_host.GetApple3();
    DebugAddress     parsed;
    bool             isFixed  = false;
    bool             isFitted = false;



    CBR (apple3 != nullptr);

    hr = DebugAddress::Parse (word + DebugAddress::kColon + '0', DebugAddress::kColon, parsed);
    CHR (hr);

    isFixed  = !parsed.IsCurrentView();
    isFitted = parsed.GetSpace() != DebugAddressSpace::Bank || parsed.GetBank() < apple3->GetMmu().GetBankCount();

    CBR (isFixed);
    CBR (isFitted);

    m_apple3Space = parsed;
    m_spaceRegion = GetSpaceRegion (parsed);

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::GetSpaceRegion
//
//  The memory region of an address in a fixed Apple /// space: each bank and
//  the system bank have a region of their own, so a listing can print the
//  space in front of the address.
//
////////////////////////////////////////////////////////////////////////////////

MemoryRegion DebugMemoryView::GetSpaceRegion (const DebugAddress & address)
{
    switch (address.GetSpace())
    {
    case DebugAddressSpace::Bank:    return (MemoryRegion) ((int) MemoryRegion::Bank0 + address.GetBank());
    case DebugAddressSpace::System:  return MemoryRegion::SystemBank;
    case DebugAddressSpace::Rom:     return MemoryRegion::Rom;
    default:
        break;
    }

    return MemoryRegion::MainRam;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::GetInSpace
//
//  An address in the selected Apple /// space.
//
////////////////////////////////////////////////////////////////////////////////

DebugAddress DebugMemoryView::GetInSpace (Word address) const
{
    switch (m_apple3Space.GetSpace())
    {
    case DebugAddressSpace::Bank:    return DebugAddress::MakeBank (m_apple3Space.GetBank(), address);
    case DebugAddressSpace::System:  return DebugAddress::MakeSystem (address);
    case DebugAddressSpace::Rom:     return DebugAddress::MakeRom (address);
    default:
        break;
    }

    return DebugAddress (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::IsInSpace
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::IsInSpace (Word address) const
{
    if (!m_apple3Space.IsCurrentView())
    {
        return GetApple3Cell (GetInSpace (address)) != nullptr;
    }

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
    if (!m_apple3Space.IsCurrentView())
    {
        return GetApple3Cell (GetInSpace (address));
    }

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

    if (m_apple3Space.GetSpace() != DebugAddressSpace::Rom)
    {
        bus.MarkPointerWritten (cell);
    }

    bus.MarkVideoDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::TryPeek
//
//  An address in a given space. The current view reads as the Word form
//  does. A fixed space is the Apple ///'s, read from its RAM or ROM with no
//  side effects; a machine without banks has none.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::TryPeek (const DebugAddress & address, Byte & value) const
{
    Byte  * cell = nullptr;



    value = 0;

    if (address.IsCurrentView())
    {
        return TryPeek (address.GetAddress(), value);
    }

    cell = GetApple3Cell (address);

    if (cell == nullptr)
    {
        return false;
    }

    value = *cell;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::TryPoke
//
//  A poke writes a bank or the system bank, never the ROM.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::TryPoke (const DebugAddress & address, Byte value)
{
    if (address.IsCurrentView())
    {
        return TryPoke (address.GetAddress(), value);
    }

    if (address.GetSpace() == DebugAddressSpace::Rom)
    {
        return false;
    }

    return TryPatch (address, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::TryPatch
//
//  A patch writes a bank, the system bank or the ROM image the CPU reads.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::TryPatch (const DebugAddress & address, Byte value)
{
    MemoryBus  & bus  = m_host.GetMemoryBus();
    Byte       * cell = nullptr;



    if (address.IsCurrentView())
    {
        return TryPatch (address.GetAddress(), value);
    }

    cell = GetApple3Cell (address);

    if (cell == nullptr)
    {
        return false;
    }

    *cell = value;

    if (address.GetSpace() != DebugAddressSpace::Rom)
    {
        bus.MarkPointerWritten (cell);
    }

    bus.MarkVideoDirty();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::TryGetRegion
//
////////////////////////////////////////////////////////////////////////////////

bool DebugMemoryView::TryGetRegion (const DebugAddress & address, MemoryRegion & region) const
{
    region = MemoryRegion::MainRam;

    if (address.IsCurrentView())
    {
        region = GetRegion (address.GetAddress());
        return true;
    }

    if (GetApple3Cell (address) == nullptr)
    {
        return false;
    }

    region = GetSpaceRegion (address);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::ResolveCurrentView
//
//  The memory the current view shows at an address: on the Apple ///, the
//  bank, system bank or ROM the registers map there. A machine without
//  banks has only the current view.
//
////////////////////////////////////////////////////////////////////////////////

DebugAddress DebugMemoryView::ResolveCurrentView (Word address) const
{
    Apple3System  * apple3 = m_host.GetApple3();



    return (apple3 != nullptr) ? apple3->GetMmu().ResolveAddress (address) : DebugAddress (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::ResolveSelectedView
//
//  The address in the selected Apple /// space, or what the current view
//  has there when no space is selected or it does not cover the address.
//
////////////////////////////////////////////////////////////////////////////////

DebugAddress DebugMemoryView::ResolveSelectedView (Word address) const
{
    DebugAddress  selected = DebugAddress::MakeInSpace (m_apple3Space, address);



    return (!selected.IsCurrentView() && GetApple3Cell (selected) != nullptr) ? selected : ResolveCurrentView (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView::GetApple3Cell
//
//  The Apple ///'s cell at an address in a fixed space; null on any other
//  machine.
//
////////////////////////////////////////////////////////////////////////////////

Byte * DebugMemoryView::GetApple3Cell (const DebugAddress & address) const
{
    Apple3System  * apple3 = m_host.GetApple3();



    return (apple3 != nullptr) ? apple3->GetMmu().GetDebugCell (address) : nullptr;
}