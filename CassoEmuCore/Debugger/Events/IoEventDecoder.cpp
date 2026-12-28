#include "Pch.h"

#include "Debugger/Events/IoEventDecoder.h"
#include "Devices/Ssi263.h"
#include "Machines/Apple2/Apple2c/Apple2cRomBank.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleSoftSwitchBank.h"
#include "Machines/Apple2/Common/LanguageCard.h"
#include "Machines/Apple2/Common/MockingboardCard.h"
#include "Machines/Apple2/Common/VideoTiming.h"
#include "Machines/Apple3/Apple3Mmu.h"
#include "Machines/Apple3/Apple3System.h"
#include "Machines/Apple3/Apple3Video.h"
#include "Shell/MachineHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventDecoder::Seed
//
////////////////////////////////////////////////////////////////////////////////

void IoEventDecoder::Seed (MachineHost & machine)
{
    int  slot = 0;
    int  chip = 0;



    m_cycles      = machine.GetCpu()->GetCycleCounterPtr();
    m_isApple3    = machine.GetApple3() != nullptr;
    m_videoBits   = GetVideoModeBits (machine);
    m_mapBits     = GetMemoryMapBits (machine);
    m_hasBoard    = {};
    m_lastControl = {};

    for (const MockingboardCard * card : machine.GetRefs().mockingboards)
    {
        slot             = card->GetSlot() % kSlotCount;
        m_hasBoard[slot] = true;

        for (chip = 0; chip < kChipCount; chip++)
        {
            m_lastControl[slot][chip] = card->GetLastControl (chip);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventDecoder::GetFilter
//
//  The ranges IoEventLog::IsVideoSwitch, IsMapSwitch and IsSpeaker take, and
//  each card's page for writes. The Apple /// has its smooth scroll switch too.
//
////////////////////////////////////////////////////////////////////////////////

void IoEventDecoder::GetFilter (IoAccessFilter & outFilter) const
{
    constexpr Word  kPageLast = 0xFF;
    Word            board     = 0;



    outFilter = IoAccessFilter();

    outFilter.AddReads  (IoEventLog::kSpeakerFirst, IoEventLog::kSpeakerLast);
    outFilter.AddReads  (IoEventLog::kDisplayFirst, IoEventLog::kDisplayLast);
    outFilter.AddWrites (IoEventLog::kIieFirst,     IoEventLog::kIieLast);
    outFilter.AddWrites (IoEventLog::kSpeakerFirst, IoEventLog::kSpeakerLast);
    outFilter.AddWrites (IoEventLog::kDisplayFirst, IoEventLog::kDisplayLast);

    outFilter.AddReads  (IoEventLog::kLcFirst,       IoEventLog::kLcLast);
    outFilter.AddWrites (IoEventLog::kLcFirst,       IoEventLog::kLcLast);
    outFilter.AddReads  (IoEventLog::kRomBankSwitch, IoEventLog::kRomBankSwitch);
    outFilter.AddWrites (IoEventLog::kRomBankSwitch, IoEventLog::kRomBankSwitch);

    if (m_isApple3)
    {
        outFilter.AddReads  (Apple3Video::kSmoothScrollOff, Apple3Video::kSmoothScrollOn);
        outFilter.AddWrites (Apple3Video::kSmoothScrollOff, Apple3Video::kSmoothScrollOn);
    }

    for (int slot = 0; slot < kSlotCount; slot++)
    {
        if (m_hasBoard[slot])
        {
            board = (Word) ((kSlotPages + slot) << kPageShift);
            outFilter.AddWrites (board, (Word) (board + kPageLast));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventDecoder::DecodeOther
//
//  An access that is not the speaker's. A video switch is judged by the
//  mode after the access, so one that changes nothing doesn't make an entry,
//  and a memory switch by the map. One access can change both: 80STORE and
//  HIRES are in the mode and the map. The cycle and the beam are the machine's at the access.
//
////////////////////////////////////////////////////////////////////////////////

size_t IoEventDecoder::DecodeOther (
    MachineHost  & machine,
    Word           address,
    Byte           value,
    bool           isWrite,
    Events       & outEvents)
{
    const VideoTiming  * timing = nullptr;
    uint64_t             cycle  = 0;
    uint16_t             after  = 0;
    int                  slot   = isWrite ? GetBoardSlot (address) : 0;
    bool                 scroll = m_isApple3 && address >= Apple3Video::kSmoothScrollOff && address <= Apple3Video::kSmoothScrollOn;
    size_t               count  = 0;
    IoEvent              entry;



    if (scroll || IoEventLog::IsVideoSwitch (address, isWrite))
    {
        after = GetVideoModeBits (machine);
    }
    else
    {
        after = m_videoBits;
    }

    if (after != m_videoBits)
    {
        timing = machine.GetVideoTiming();
        cycle  = *m_cycles;

        entry.cycle       = cycle;
        entry.kind        = IoEventKind::VideoMode;
        entry.address     = address;
        entry.turnedOn    = (uint16_t) (after & ~m_videoBits);
        entry.turnedOff   = (uint16_t) (m_videoBits & ~after);
        entry.scanline    = (timing != nullptr) ? timing->GetCurrentScanline() : 0;
        entry.cycleInLine = (timing != nullptr) ? timing->GetHorizontalPos()   : 0;

        entry.cycleInFrame = entry.scanline * VideoTiming::kCyclesPerScanline + entry.cycleInLine;
        entry.isApple2Mode = machine.GetApple3() != nullptr && machine.GetApple3()->GetMmu().IsLockedOut();

        m_videoBits  = after;
        outEvents[count] = entry;
        count++;
    }

    if (IoEventLog::IsMapSwitch (address, isWrite) && DecodeMap (machine, address, outEvents[count]))
    {
        count++;
    }

    return (slot > 0) ? DecodeBoard (machine, slot, address, value, *m_cycles, outEvents) : count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventDecoder::DecodeMap
//
//  Fills in the entry of an access that changed the memory map, and returns
//  whether it did.
//
////////////////////////////////////////////////////////////////////////////////

bool IoEventDecoder::DecodeMap (
    MachineHost  & machine,
    Word           address,
    IoEvent      & outEvent)
{
    uint16_t  after = GetMemoryMapBits (machine);



    if (after == m_mapBits)
    {
        return false;
    }

    outEvent           = IoEvent();
    outEvent.cycle     = *m_cycles;
    outEvent.kind      = IoEventKind::MemorySwitch;
    outEvent.address   = address;
    outEvent.turnedOn  = (uint16_t) (after & ~m_mapBits);
    outEvent.turnedOff = (uint16_t) (m_mapBits & ~after);

    m_mapBits = after;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventDecoder::GetBoardSlot
//
//  The slot of the Mockingboard whose page has the address, or 0.
//
////////////////////////////////////////////////////////////////////////////////

int IoEventDecoder::GetBoardSlot (Word address) const
{
    int  slot = (address >> kPageShift) - kSlotPages;



    return (slot > 0 && slot < kSlotCount && m_hasBoard[slot]) ? slot : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventDecoder::DecodeBoard
//
//  A write to the card's page: bit 7 of the address picks the chip and the
//  low four bits the 6522 register. A write to port B whose control lines
//  change to write makes an AY register write of port A's byte to the
//  register the AY has latched, as the card does. A write in the installed
//  speech socket's range also makes an entry, with the register the chip
//  selects.
//
////////////////////////////////////////////////////////////////////////////////

size_t IoEventDecoder::DecodeBoard (
    MachineHost  & machine,
    int            slot,
    Word           address,
    Byte           value,
    uint64_t       cycle,
    Events       & outEvents)
{
    MockingboardCard  * card    = nullptr;
    int                 chip    = ((address & kChipSelect) != 0) ? 1 : 0;
    Byte                reg     = (Byte) (address & kRegMask);
    Word                offset  = (Word) (address & kPageMask);
    size_t              count   = 1;
    IoEvent             entry;



    entry.cycle   = cycle;
    entry.kind    = IoEventKind::ViaWrite;
    entry.slot    = (Byte) slot;
    entry.address = address;
    entry.chip    = (Byte) chip;
    entry.reg     = reg;
    entry.value   = value;

    outEvents[0] = entry;

    for (MockingboardCard * each : machine.GetRefs().mockingboards)
    {
        card = (each->GetSlot() == slot) ? each : card;
    }

    if (card == nullptr)
    {
        return count;
    }

    if (reg == kRegOrb && DecodeAyWrite (*card, chip, cycle, outEvents[count]))
    {
        count++;
    }

    if (card->IsInstalledSpeech (offset))
    {
        entry.kind = IoEventKind::SpeechWrite;
        entry.reg  = Ssi263::SelectRegister ((Byte) offset);

        outEvents[count] = entry;
        count++;
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventDecoder::DecodeAyWrite
//
//  Fills in the AY write a change on port B's control lines makes, and returns
//  whether there is one. Reset low clears the decode.
//
////////////////////////////////////////////////////////////////////////////////

bool IoEventDecoder::DecodeAyWrite (
    MockingboardCard  & card,
    int                 chip,
    uint64_t            cycle,
    IoEvent           & outEvent)
{
    Byte  portB   = card.GetVia (chip).GetPortB();
    Byte  control = (Byte) (portB & kAyControl);
    int   slot    = card.GetSlot() % kSlotCount;



    if ((portB & kAyResetLow) == 0)
    {
        m_lastControl[slot][chip] = 0;
        return false;
    }

    if (control == m_lastControl[slot][chip])
    {
        return false;
    }

    m_lastControl[slot][chip] = control;

    if (control != kAyWrite)
    {
        return false;
    }

    outEvent       = IoEvent();
    outEvent.cycle = cycle;
    outEvent.kind  = IoEventKind::AyWrite;
    outEvent.slot  = (Byte) slot;
    outEvent.chip  = (Byte) chip;
    outEvent.reg   = card.GetPsg (chip).GetLatchedAddress();
    outEvent.value = card.GetVia (chip).GetPortA();

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventDecoder::GetVideoModeBits
//
//  The display switches that are on, each where the machine has it, as
//  IoEventLog's mode bits. With 80STORE on, PAGE2 selects main or auxiliary
//  memory and page 1 is displayed, so PAGE2 is off here. The Apple ///'s
//  switches at the same addresses select color, 80 columns and graphics,
//  except in Apple II mode.
//
////////////////////////////////////////////////////////////////////////////////

uint16_t IoEventDecoder::GetVideoModeBits (MachineHost & machine)
{
    const MachineRefs            & refs = machine.GetRefs();
    const Apple2eMmu             * mmu  = machine.GetMmu();
    const AppleSoftSwitchBank    * bank = refs.softSwitches;
    const Apple2eSoftSwitchBank  * iie  = refs.iieSoftSwitches;
    const Apple3Video            * a3   = (machine.GetApple3() != nullptr) ? &machine.GetApple3()->GetVideo() : nullptr;
    bool                           is80 = mmu != nullptr && mmu->Get80Store();
    uint16_t                       bits = 0;



    if (bank != nullptr)
    {
        bits |= !bank->IsGraphicsMode() ? IoEventLog::kText  : 0;
        bits |= bank->IsMixedMode()     ? IoEventLog::kMixed : 0;
        bits |= (bank->IsPage2() && !is80) ? IoEventLog::kPage2 : 0;
        bits |= bank->IsHiresMode()     ? IoEventLog::kHires : 0;
    }

    if (iie != nullptr)
    {
        bits |= iie->Is80ColMode()   ? IoEventLog::k80Col      : 0;
        bits |= iie->IsDoubleHiRes() ? IoEventLog::kDhires     : 0;
        bits |= iie->IsAltCharSet()  ? IoEventLog::kAltCharset : 0;
    }

    if (a3 != nullptr)
    {
        bits |= a3->IsPage2() ? IoEventLog::kPage2 : 0;

        if (a3->IsEmulationMode())
        {
            bits |= a3->IsApple2Text()  ? IoEventLog::kText  : 0;
            bits |= a3->IsApple2Mixed() ? IoEventLog::kMixed : 0;
            bits |= a3->IsApple2HiRes() ? IoEventLog::kHires : 0;
        }
        else
        {
            bits |= !a3->IsGraphics()    ? IoEventLog::kText   : 0;
            bits |= a3->Is80Columns()    ? IoEventLog::k80Col  : 0;
            bits |= a3->IsColor()        ? IoEventLog::kColor  : 0;
            bits |= a3->IsSmoothScroll() ? IoEventLog::kScroll : 0;
        }
    }

    bits |= is80 ? IoEventLog::k80Store : 0;

    return bits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventDecoder::GetMemoryMapBits
//
//  The switches that select the memory at an address, each where the machine
//  has it, as IoEventLog's map bits. PAGE2 selects memory only with 80STORE on,
//  and the hi-res pages only with HIRES on too.
//
////////////////////////////////////////////////////////////////////////////////

uint16_t IoEventDecoder::GetMemoryMapBits (MachineHost & machine)
{
    const MachineRefs          & refs    = machine.GetRefs();
    const Apple2eMmu           * mmu     = machine.GetMmu();
    const AppleSoftSwitchBank  * bank    = refs.softSwitches;
    const LanguageCard         * card    = refs.languageCard;
    const Apple2cRomBank       * rom     = machine.GetApple2cRomBank();
    bool                         isAux   = false;
    uint16_t                     bits    = 0;



    if (mmu != nullptr)
    {
        isAux = mmu->Get80Store() && bank != nullptr && bank->IsPage2();

        bits |= mmu->Get80Store()   ? IoEventLog::kMap80Store   : 0;
        bits |= mmu->GetRamRd()     ? IoEventLog::kMapRamRd     : 0;
        bits |= mmu->GetRamWrt()    ? IoEventLog::kMapRamWrt    : 0;
        bits |= mmu->GetIntCxRom()  ? IoEventLog::kMapIntCxRom  : 0;
        bits |= mmu->GetAltZp()     ? IoEventLog::kMapAltZp     : 0;
        bits |= mmu->GetSlotC3Rom() ? IoEventLog::kMapSlotC3Rom : 0;
        bits |= isAux               ? IoEventLog::kMapAuxText   : 0;
        bits |= (isAux && bank->IsHiresMode()) ? IoEventLog::kMapAuxHires : 0;
    }

    if (card != nullptr)
    {
        bits |= card->IsReadRam()  ? IoEventLog::kMapLcRead  : 0;
        bits |= card->IsWriteRam() ? IoEventLog::kMapLcWrite : 0;
        bits |= card->IsBank2()    ? IoEventLog::kMapLcBank2 : 0;
    }

    if (rom != nullptr && rom->GetCurrentBank() != 0)
    {
        bits |= IoEventLog::kMapAltRom;
    }

    return bits;
}
