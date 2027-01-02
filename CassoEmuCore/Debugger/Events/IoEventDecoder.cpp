#include "Pch.h"

#include "Debugger/Events/IoEventDecoder.h"
#include "Debugger/DebugMemoryView.h"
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
    m_pc          = machine.GetCpu()->GetInstructionStartPtr();
    m_pages       = machine.GetMemoryBus().GetShadowReadPageTable();
    m_machine     = &machine;
    m_isApple3    = machine.GetApple3() != nullptr;
    m_videoBits   = GetVideoModeBits (machine);
    m_mapBits     = GetMemoryMapBits (machine);
    m_hasBoard    = {};
    m_lastControl = {};

    ForgetReads();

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
//  each card's page for writes. The Apple /// has its smooth scroll switch
//  too, and its keyboard port where a //e has the VBL switch.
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
    else
    {
        outFilter.AddReads  (IoEventLog::kVblSwitch, IoEventLog::kVblSwitch);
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
//  HIRES are in the mode and the map. The cycle and the beam are the
//  machine's at the access.
//
////////////////////////////////////////////////////////////////////////////////

void IoEventDecoder::DecodeOther (
    MachineHost     & machine,
    Word              address,
    Byte              value,
    bool              isWrite,
    IIoEventWriter  & writer)
{
    uint16_t   after    = m_videoBits;
    int        slot     = isWrite ? GetBoardSlot (address) : 0;
    bool       isScroll = m_isApple3 && address >= Apple3Video::kSmoothScrollOff && address <= Apple3Video::kSmoothScrollOn;
    bool       isChange = false;
    IoEvent  * event    = nullptr;



    if (!m_isApple3 && address == IoEventLog::kVblSwitch && !isWrite)
    {
        DecodeVblRead (machine, address, value, writer);
        return;
    }

    if (slot > 0)
    {
        DecodeBoard (machine, slot, address, value, writer);
        return;
    }

    if (isScroll || IoEventLog::IsVideoSwitch (address, isWrite))
    {
        after = GetVideoModeBits (machine);
    }

    isChange = after != m_videoBits;

    if (isChange)
    {
        event = AddVideo (machine, IoEventKind::VideoMode, address, 0, isWrite, writer);

        if (event != nullptr)
        {
            event->turnedOn  = (uint16_t) (after & ~m_videoBits);
            event->turnedOff = (uint16_t) (m_videoBits & ~after);
            event->length    = after;
        }

        m_videoBits = after;
    }

    if (!isWrite && address >= IoEventLog::kDisplayFirst && address <= IoEventLog::kDisplayLast)
    {
        DecodeBusRead (machine, address, value, isChange, writer);
    }

    if (IoEventLog::IsMapSwitch (address, isWrite))
    {
        DecodeMap (machine, address, writer);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventDecoder::ForgetReads
//
////////////////////////////////////////////////////////////////////////////////

void IoEventDecoder::ForgetReads()
{
    m_vblBit.reset();

    m_hasBusRead    = false;
    m_isBusReported = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventDecoder::ReadCode
//
////////////////////////////////////////////////////////////////////////////////

std::array<Byte, 3> IoEventDecoder::ReadCode (MachineHost & machine, Word address)
{
    DebugMemoryView      memory (machine);
    std::array<Byte, 3>  code   = {};



    for (Byte & each : code)
    {
        (void) memory.TryPeek (address, each);
        address++;
    }

    return code;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventDecoder::AddVideo
//
//  An entry of the video log, with what every one has: the access, the
//  instruction that made it, the beam's place and the mode. Returns nullptr
//  when no log takes it.
//
////////////////////////////////////////////////////////////////////////////////

IoEvent * IoEventDecoder::AddVideo (
    MachineHost     & machine,
    IoEventKind       kind,
    Word              address,
    Byte              value,
    bool              isWrite,
    IIoEventWriter  & writer) const
{
    const VideoTiming  * timing = machine.GetVideoTiming();
    IoEvent            * event  = writer.AddEvent (kind, *m_cycles);



    if (event == nullptr)
    {
        return nullptr;
    }

    event->cycle       = *m_cycles;
    event->kind        = kind;
    event->address     = address;
    event->value       = value;
    event->control     = isWrite ? 1 : 0;
    event->block       = *m_pc;
    event->code        = ReadCode (*m_pc);
    event->length      = m_videoBits;
    event->scanline    = (timing != nullptr) ? timing->GetCurrentScanline() : 0;
    event->cycleInLine = (timing != nullptr) ? timing->GetHorizontalPos()   : 0;

    event->cycleInFrame = event->scanline * VideoTiming::kCyclesPerScanline + event->cycleInLine;
    event->isApple2Mode = m_isApple3 && machine.GetApple3()->GetMmu().IsLockedOut();

    return event;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventDecoder::DecodeVblRead
//
//  Adds an entry of a read of the VBL switch when bit 7 differs from the read
//  before.
//
////////////////////////////////////////////////////////////////////////////////

void IoEventDecoder::DecodeVblRead (
    MachineHost     & machine,
    Word              address,
    Byte              value,
    IIoEventWriter  & writer)
{
    Byte  bit       = (Byte) (value & IoEventLog::kVblBit);
    bool  isChanged = m_vblBit.has_value() && *m_vblBit != bit;



    m_vblBit = bit;

    if (isChanged)
    {
        (void) AddVideo (machine, IoEventKind::VblRead, address, value, false, writer);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventDecoder::DecodeBusRead
//
//  Adds the entry of a loop on the floating bus at its second read.
//
////////////////////////////////////////////////////////////////////////////////

void IoEventDecoder::DecodeBusRead (
    MachineHost     & machine,
    Word              address,
    Byte              value,
    bool              isChange,
    IIoEventWriter  & writer)
{
    Word      pc     = *m_pc;
    uint64_t  cycle  = *m_cycles;
    bool      isLoop = m_hasBusRead && !isChange && pc == m_busPc && cycle > m_busCycle && cycle - m_busCycle <= kLoopCycles;
    bool      isNew  = isLoop && !m_isBusReported;



    m_hasBusRead    = true;
    m_busPc         = pc;
    m_busCycle      = cycle;
    m_isBusReported = isLoop;

    if (isNew)
    {
        (void) AddVideo (machine, IoEventKind::BusRead, address, value, false, writer);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventDecoder::DecodeMap
//
//  Adds an entry of an access that changed the memory map.
//
////////////////////////////////////////////////////////////////////////////////

void IoEventDecoder::DecodeMap (
    MachineHost     & machine,
    Word              address,
    IIoEventWriter  & writer)
{
    uint16_t   after = GetMemoryMapBits (machine);
    IoEvent  * event = nullptr;



    if (after == m_mapBits)
    {
        return;
    }

    event = writer.AddEvent (IoEventKind::MemorySwitch, *m_cycles);

    if (event != nullptr)
    {
        event->cycle     = *m_cycles;
        event->kind      = IoEventKind::MemorySwitch;
        event->address   = address;
        event->turnedOn  = (uint16_t) (after & ~m_mapBits);
        event->turnedOff = (uint16_t) (m_mapBits & ~after);
        event->length    = after;
        event->block     = *m_pc;
        event->code      = ReadCode (*m_pc);
    }

    m_mapBits = after;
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
//  IoEventDecoder::AddBoard
//
//  An entry of a write to a Mockingboard's page, with the access and the
//  instruction that made it. Returns nullptr when no log takes it.
//
////////////////////////////////////////////////////////////////////////////////

IoEvent * IoEventDecoder::AddBoard (
    IoEventKind       kind,
    int               slot,
    Word              address,
    Byte              value,
    IIoEventWriter  & writer) const
{
    IoEvent  * event = writer.AddEvent (kind, *m_cycles);



    if (event != nullptr)
    {
        event->cycle   = *m_cycles;
        event->kind    = kind;
        event->slot    = (Byte) slot;
        event->address = address;
        event->value   = value;
        event->block   = *m_pc;
        event->code    = ReadCode (*m_pc);
    }

    return event;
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

void IoEventDecoder::DecodeBoard (
    MachineHost     & machine,
    int               slot,
    Word              address,
    Byte              value,
    IIoEventWriter  & writer)
{
    MockingboardCard  * card   = nullptr;
    int                 chip   = ((address & kChipSelect) != 0) ? 1 : 0;
    Byte                reg    = (Byte) (address & kRegMask);
    Word                offset = (Word) (address & kPageMask);
    IoEvent           * event  = AddBoard (IoEventKind::ViaWrite, slot, address, value, writer);



    if (event != nullptr)
    {
        event->chip = (Byte) chip;
        event->reg  = reg;
    }

    for (MockingboardCard * each : machine.GetRefs().mockingboards)
    {
        card = (each->GetSlot() == slot) ? each : card;
    }

    if (card == nullptr)
    {
        return;
    }

    if (reg == kRegOrb)
    {
        DecodeAyWrite (*card, chip, writer);
    }

    if (card->IsInstalledSpeech (offset))
    {
        //  The card has a speech chip in one socket, whichever 6522 the
        //  address selects too, so the entry has no chip.
        event = AddBoard (IoEventKind::SpeechWrite, slot, address, value, writer);

        if (event != nullptr)
        {
            event->reg = Ssi263::SelectRegister ((Byte) offset);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventDecoder::DecodeAyWrite
//
//  Adds an entry of the AY write a change on port B's control lines makes.
//  Reset low clears the decode.
//
////////////////////////////////////////////////////////////////////////////////

void IoEventDecoder::DecodeAyWrite (
    MockingboardCard  & card,
    int                 chip,
    IIoEventWriter    & writer)
{
    Byte       portB   = card.GetVia (chip).GetPortB();
    Byte       control = (Byte) (portB & kAyControl);
    int        slot    = card.GetSlot() % kSlotCount;
    IoEvent  * event   = nullptr;



    if ((portB & kAyResetLow) == 0)
    {
        m_lastControl[slot][chip] = 0;
        return;
    }

    if (control == m_lastControl[slot][chip])
    {
        return;
    }

    m_lastControl[slot][chip] = control;

    if (control == kAyWrite)
    {
        event = writer.AddEvent (IoEventKind::AyWrite, *m_cycles);
    }

    if (event != nullptr)
    {
        event->cycle = *m_cycles;
        event->kind  = IoEventKind::AyWrite;
        event->slot  = (Byte) slot;
        event->chip  = (Byte) chip;
        event->reg   = card.GetPsg (chip).GetLatchedAddress();
        event->value = card.GetVia (chip).GetPortA();
        event->block = *m_pc;
    }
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
