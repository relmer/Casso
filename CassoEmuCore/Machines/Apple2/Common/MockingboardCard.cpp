#include "Pch.h"

#include "Machines/Apple2/Common/MockingboardCard.h"
#include "Core/MachineConfig.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MockingboardCard
//
////////////////////////////////////////////////////////////////////////////////

MockingboardCard::MockingboardCard (int slot, MockingboardVariant variant)
{
    m_slot    = slot;
    m_base    = static_cast<Word> (kIoBase + slot * kSlotStride);
    m_variant = variant;

    m_audioSource[0].SetPsg (&m_psg[0]);
    m_audioSource[1].SetPsg (&m_psg[1]);

    // Mockingboard is dual-mono: PSG #1 hard-left, PSG #2 hard-right.
    m_audioSource[0].SetPan (1.0f, 0.0f);
    m_audioSource[1].SetPan (0.0f, 1.0f);

    // The card wires both PSGs to the Apple II system clock. Stating it here
    // keeps the machine's rate in one place instead of leaving each chip
    // holding its own copy of the number.
    m_psg[0].SetClock (static_cast<double> (kAppleCpuClock));
    m_psg[1].SetClock (static_cast<double> (kAppleCpuClock));

    // The card has AY-3-8913s, the part with no I/O ports.
    m_psg[0].SetVariant (AyVariant::Ay8913);
    m_psg[1].SetVariant (AyVariant::Ay8913);

    // The sound+speech variant installs the voice chip in socket 1. The
    // sound-only variant allocates nothing, so it cannot even accidentally
    // acquire speech behavior.
    if (variant == MockingboardVariant::SoundSpeech)
    {
        m_speech = make_unique<Ssi263>();

        // The card drives the voice chip's XCK from the same system clock as
        // the PSGs above -- one clock net feeds every chip on the board. The
        // datasheet's colorburst-over-two suggestion is generic advice for a
        // standalone design, and taking it as this card's rate left every
        // XCK-derived quantity 1.75x off: pitch and filter frequencies high,
        // phonemes short. Speech came out audibly thin and hurried.
        m_speech->SetXckClock (static_cast<double> (kAppleCpuClock));

        // Tick is fed the CPU's cycle counts. On this card that is the same
        // rate as XCK, but the two stay separately stated because the class
        // serves any card, and a board that clocked the chip differently would
        // still count Tick in ITS machine's cycles.
        m_speech->SetTickClock (static_cast<double> (kAppleCpuClock));
    }

    m_speechSource.SetSpeech (m_speech.get());
}





////////////////////////////////////////////////////////////////////////////////
//
//  Read
//
//  Decodes the register access, refreshing the VIA's port-A input from the
//  PSG first when the control lines currently select a PSG read so the CPU
//  sees live AY data.
//
//  The chips are first advanced through every cycle before the access.
//
//  Every read on this card is a VIA read. The voice chip is decoded for writes
//  only and drives nothing onto the data bus, so $Cn40-$Cn44 read back as VIA
//  #1's registers reached through the third mirror -- $Cn40 is its port B, and
//  what comes back is whatever the speech writes themselves left in ORB, gated
//  by the DDRB those same writes set. Reading A/R back is a Phasor native mode
//  facility and this card is not a Phasor. Substituting the request bit into
//  D7 here would be a courtesy hardware does not extend, and software written
//  against it would hang on a real board.
//
////////////////////////////////////////////////////////////////////////////////

Byte MockingboardCard::Read (Word address)
{
    Word   offset = static_cast<Word> ((address - m_base) & (kPageSize - 1));
    int    index  = (offset & kVia2Select) ? 1 : 0;
    Byte   reg    = static_cast<Byte> (offset & Via6522::kRegisterMask);



    if (HasCycleSource())
    {
        SyncToCycle (*m_busCycle);
    }

    SyncPortAInput (index);

    return m_via[index].ReadRegister (reg);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Write
//
//  The VIA path always executes -- the board's VIAs see none of A4-A6, so a
//  speech-range write lands in the VIA mirror on real hardware too. When the
//  offset decodes to an installed voice chip, the same write ALSO reaches the
//  chip: a tap, not a replacement.
//
//  A write clears the flags that are set at the start of its cycle and stores
//  its value at the end, so the chips are advanced through that cycle between
//  the two. A counter loaded here starts to count on the next one.
//
////////////////////////////////////////////////////////////////////////////////

void MockingboardCard::Write (Word address, Byte value)
{
    Word   offset = static_cast<Word> ((address - m_base) & (kPageSize - 1));
    int    index  = (offset & kVia2Select) ? 1 : 0;
    Byte   reg    = static_cast<Byte> (offset & Via6522::kRegisterMask);



    if (HasCycleSource())
    {
        SyncToCycle (*m_busCycle);
        m_via[index].BeginWrite (reg, value);
        SyncToCycle (*m_busCycle + 1);
        m_via[index].EndWrite (reg, value);
    }
    else
    {
        m_via[index].WriteRegister (reg, value);
    }

    SyncPsg (index);

    if (IsInstalledSpeech (offset))
    {
        m_speech->WriteRegister (static_cast<Byte> (offset), value);

        SyncSpeechRequest();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
////////////////////////////////////////////////////////////////////////////////

void MockingboardCard::Reset()
{
    int   i = 0;



    for (i = 0; i < kViaCount; i++)
    {
        m_via[i].Reset();
        m_psg[i].Reset();
        m_lastControl[i] = 0;
    }

    if (m_speech != nullptr)
    {
        m_speech->Reset();

        SyncSpeechRequest();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftReset
//
//  The card's RESET line is tied to the Apple reset line, so Ctrl-Reset
//  silences the PSGs and clears the VIAs, except for the timer counters, the
//  timer latches and the shift register.
//
////////////////////////////////////////////////////////////////////////////////

void MockingboardCard::SoftReset()
{
    Reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PowerCycle
//
//  A reset, plus zeroing the VIA state that the reset line does not clear.
//  The Mockingboard has no DRAM to randomize, so the Prng required by the
//  MemoryDevice contract is unused.
//
//  The CPU's cycle count is zeroed after the devices are power cycled.
//  SyncToCycle detects that at the next access or tick.
//
////////////////////////////////////////////////////////////////////////////////

void MockingboardCard::PowerCycle (Prng & prng)
{
    int   i = 0;



    UNREFERENCED_PARAMETER (prng);

    for (i = 0; i < kViaCount; i++)
    {
        m_via[i].PowerCycle();
    }

    Reset();

    if (HasCycleSource())
    {
        m_syncedCycles = *m_totalCycles;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Tick
//
//  Advances the card at the end of an instruction of `cycles` phi2 clocks. With
//  a cycle source attached, some or all of those cycles may have been applied
//  already by a register access in that instruction, so the card is advanced to
//  the CPU's total cycle count instead.
//
////////////////////////////////////////////////////////////////////////////////

void MockingboardCard::Tick (uint32_t cycles)
{
    if (HasCycleSource())
    {
        SyncToCycle (*m_totalCycles);
    }
    else
    {
        AdvanceChips (cycles);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetCpuCycleSource
//
//  Cycles before the source is attached are not applied to the chips. The VIAs
//  compute the cycle of each interrupt assertion and release from the synced
//  count.
//
////////////////////////////////////////////////////////////////////////////////

void MockingboardCard::SetCpuCycleSource (const uint64_t * busCycle, const uint64_t * totalCycles)
{
    int   i = 0;



    m_busCycle     = busCycle;
    m_totalCycles  = totalCycles;
    m_syncedCycles = HasCycleSource() ? *m_totalCycles : 0;

    for (i = 0; i < kViaCount; i++)
    {
        m_via[i].SetCycleCount (HasCycleSource() ? &m_syncedCycles : nullptr);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncToCycle
//
//  Advances the chips until `target` CPU cycles have been applied, which is
//  nothing when that many already have been: a write advances the chips one
//  cycle past a read at the same bus cycle, and a debugger's read with the CPU
//  stopped uses the bus cycle of the last access.
//
//  A power cycle zeroes the CPU's cycle counters. The synced count is then far
//  ahead of the total, and it restarts from the target. The total is what is
//  compared, because the bus cycle may be well behind it when a debugger reads
//  the card.
//
////////////////////////////////////////////////////////////////////////////////

void MockingboardCard::SyncToCycle (uint64_t target)
{
    if (m_syncedCycles > *m_totalCycles + kMaxCyclesAhead)
    {
        m_syncedCycles = target;
    }

    if (target > m_syncedCycles)
    {
        AdvanceChips (static_cast<uint32_t> (target - m_syncedCycles));

        m_syncedCycles = target;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AdvanceChips
//
//  Advances both VIAs and the voice chip by `cycles` phi2 clocks. Both the VIA
//  timers and the voice chip's phoneme countdown are in that domain. The voice
//  chip's XCK is a separate clock.
//
//  SyncToCycle updates the synced count after this returns, so during a tick it
//  is the cycle the tick starts on.
//
////////////////////////////////////////////////////////////////////////////////

void MockingboardCard::AdvanceChips (uint32_t cycles)
{
    int   i = 0;



    for (i = 0; i < kViaCount; i++)
    {
        m_via[i].Tick (cycles);
    }

    if (m_speech != nullptr)
    {
        m_speech->Tick (cycles);

        SyncSpeechRequest();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AttachInterruptController
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MockingboardCard::AttachInterruptController (IInterruptController * ic)
{
    HRESULT   hr = S_OK;
    int       i  = 0;



    for (i = 0; i < kViaCount; i++)
    {
        hr = m_via[i].AttachInterruptController (ic);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSampleRate
//
////////////////////////////////////////////////////////////////////////////////

void MockingboardCard::SetSampleRate (uint32_t sampleRate)
{
    int   i = 0;



    for (i = 0; i < kViaCount; i++)
    {
        m_psg[i].SetSampleRate (sampleRate);
    }

    if (m_speech != nullptr)
    {
        m_speech->SetSampleRate (sampleRate);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncPortAInput
//
//  Sets the level of the port-A pins that the VIA doesn't drive. The PSG drives
//  them only during a read, and at any other time the 6522's pull-ups make them
//  read as 1.
//
////////////////////////////////////////////////////////////////////////////////

void MockingboardCard::SyncPortAInput (int index)
{
    Byte  portB  = m_via[index].GetPortB();
    bool  isRead = (portB & kAyResetLow) != 0 && (portB & kAyControlMask) == kAyBc1;



    m_via[index].SetPortAInput (isRead ? m_psg[index].ReadData() : Via6522::kUndrivenPort);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncPsg
//
//  Translates the current VIA port state into a PSG bus operation. RESET
//  (PB2 low) clears the chip; otherwise a change in the BDIR/BC1 lines into
//  an active combination latches an address or writes data. A read is a level
//  and not an event; see SyncPortAInput.
//
////////////////////////////////////////////////////////////////////////////////

void MockingboardCard::SyncPsg (int index)
{
    Byte   portB   = m_via[index].GetPortB();
    Byte   portA   = 0;
    Byte   control = static_cast<Byte> (portB & kAyControlMask);



    SyncPortAInput (index);

    portA = m_via[index].GetPortA();

    if ((portB & kAyResetLow) == 0)
    {
        m_psg[index].Reset();
        m_lastControl[index] = 0;
    }
    else if (control != m_lastControl[index])
    {
        switch (control)
        {
        case (kAyBdir | kAyBc1):   // latch register address
            m_psg[index].LatchAddress (portA);
            break;

        case kAyBdir:              // write data to the latched register
            m_psg[index].WriteData (portA);
            break;

        default:                   // read or inactive
            break;
        }

        m_lastControl[index] = control;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Create
//
////////////////////////////////////////////////////////////////////////////////

unique_ptr<MemoryDevice> MockingboardCard::Create (const DeviceConfig & config, MemoryBus & bus)
{
    UNREFERENCED_PARAMETER (bus);

    return make_unique<MockingboardCard> (config.slot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CreateSpeech
//
//  Factory for the sound+speech variant. A separate registered type rather
//  than a config field, so machine profiles select a card model the way a
//  buyer did -- by product name.
//
////////////////////////////////////////////////////////////////////////////////

unique_ptr<MemoryDevice> MockingboardCard::CreateSpeech (const DeviceConfig & config, MemoryBus & bus)
{
    UNREFERENCED_PARAMETER (bus);

    return make_unique<MockingboardCard> (config.slot, MockingboardVariant::SoundSpeech);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsInstalledSpeech
//
//  True when the page offset selects the speech chip. A6 selects the socket
//  that has one on the sound+speech variant, and A5 selects the empty one. The
//  sound-only variant has no sockets.
//
//  A Phasor in its native mode also requires A4 and A7 to be clear. mb-audit's
//  SSI-263 test A, which was run on a Mockingboard C, requires the chip at
//  every address with A6 set.
//
////////////////////////////////////////////////////////////////////////////////

bool MockingboardCard::IsInstalledSpeech (Word offset) const
{
    return m_speech != nullptr && (offset & kSpeechSelect) != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncSpeechRequest
//
//  Drives the voice chip's A/R output onto VIA #2's CA1. A/R is active low:
//  a pending request pulls the line down, so with PCR bit 0 clear (falling
//  edge) the request's assertion latches the CA1 interrupt flag.
//
//  The SECOND VIA, for the socket at $Cn40 -- each speech chip interrupts
//  through the OTHER channel's 6522. The board wires the $Cn20 socket's A/R
//  (pin 4) to VIA #1's CA1 and the $Cn40 socket's to VIA #2's, which is what
//  makes the handshake usable at all: speech writes alias onto VIA #1, so a
//  driver polling the flag for the $Cn40 chip would otherwise be clobbering
//  the register it was watching. Sweet Micro's own speech driver arms
//  $Cn0C/$Cn0D/$Cn0E for its $Cn20 chip, which leaves $Cn8C/$Cn8D/$Cn8E for
//  this one.
//
////////////////////////////////////////////////////////////////////////////////

void MockingboardCard::SyncSpeechRequest()
{
    m_via[1].SetCa1 (!m_speech->IsRequesting());
}
