#include "Pch.h"

#include "Machines/Apple2/Common/Disk2NibbleEngine.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/DriveFaultModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2NibbleEngine
//
////////////////////////////////////////////////////////////////////////////////

Disk2NibbleEngine::Disk2NibbleEngine()
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ~Disk2NibbleEngine
//
//  A write still open when the drive goes away belongs in the image, and the
//  image must not keep a pointer to a drive that no longer exists.
//
////////////////////////////////////////////////////////////////////////////////

Disk2NibbleEngine::~Disk2NibbleEngine()
{
    CommitPendingWrite();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetDiskImage
//
//  Called by Disk2Controller on Mount / Eject / DriveSelect transitions.
//  Resets the bit cursor so the new image starts streaming from offset 0.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::SetDiskImage (DiskImage * disk)
{
    CommitPendingWrite();

    //  The store frees the old image before this call, so no trim is made to it.
    m_trimCells        = 0;
    m_disk             = disk;
    m_bitPos           = 0;
    m_headWindow       = 0;
    m_isWritePrepared  = false;

    ResolveSlot();
    PlaceHead (0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetMotorOn
//
//  Motor-off freezes the bit cursor; the next motor-on resumes from the
//  same position (real Disk II behavior -- the disk keeps spinning for ~1s
//  after motor-off, which the controller models with its spindown timer).
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::SetMotorOn (bool on)
{
    if (!on)
    {
        CommitPendingWrite();
    }

    m_motorOn = on;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetWriteMode
//
//  Leaving write mode ends a write, so one held for a flux track goes in.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::SetWriteMode (bool q7)
{
    if (!q7)
    {
        CommitPendingWrite();
        TrimNeighbors();

        m_isWritePrepared = false;
    }

    m_writeMode = q7;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetShiftLoadMode
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::SetShiftLoadMode (bool q6)
{
    m_shiftLoadMode = q6;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetCurrentTrack
//
//  Clamps to [kMinTrack, kMaxTrack]. Track is a quarter-track index
//  (0..159); the controller passes the head's physical quarter-track
//  position. ResolveQuarterTrack maps it to a backing storage slot (-1 ==
//  unformatted). Switching tracks preserves rotational position as the
//  fraction of a revolution, whatever kind and length either track is.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::SetCurrentTrack (int track)
{
    int      clamped  = track;
    double   angle    = 0;



    if (clamped < kMinTrack)
    {
        clamped = kMinTrack;
    }

    if (clamped > kMaxTrack)
    {
        clamped = kMaxTrack;
    }

    if (clamped != m_currentTrack)
    {
        // Real Disk II behavior: the head physically moves between
        // tracks while the disk keeps spinning, so the head lands on
        // the new track at the same angle it left the old one.
        // Resetting m_bitPos to 0 here used to corrupt every
        // track-change read because the read latch lost its sync
        // alignment and had to spend an entire revolution finding the
        // next address-field sync gap before any sector could be
        // located -- which on a tight RWTS read loop frequently times
        // out and reports a checksum error.
        CommitPendingWrite();
        TrimNeighbors();

        angle             = GetAngle();
        m_lastStep        = (clamped > m_currentTrack) ? 1 : -1;
        m_currentTrack    = clamped;
        m_isWritePrepared = false;

        ResolveSlot();
        PlaceHead (angle);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResolveSlot
//
//  Looks up the slot under the head once, so the sequencer does not have to
//  on each of the 410,000 clocks a revolution takes. A write goes to its
//  quarter track's slot, whichever way the arm came.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::ResolveSlot()
{
    int  mapped = (m_disk != nullptr) ? m_disk->ResolveQuarterTrack (m_currentTrack) : -1;



    m_slot             = (m_disk != nullptr && !m_isWritePrepared) ? m_disk->ResolveHeadSlot (m_currentTrack, m_lastStep) : mapped;
    m_isSlotBeside     = (m_slot != mapped);
    m_isFluxSlot       = (m_slot >= 0) && (m_disk->GetTrackKind (m_slot) == TrackKind::Flux);
    m_layoutGeneration = (m_disk != nullptr) ? m_disk->GetLayoutGeneration() : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RefreshSlot
//
//  The disk's layout changed under the head -- a reload, a new map, a write
//  spliced into a flux track. Look up the slot again and put the head back
//  at the same point of the revolution.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::RefreshSlot()
{
    double  angle = GetAngle();



    ResolveSlot();
    PlaceHead (angle);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SwapSplitTrack
//
//  At the start of a revolution, a head halfway between two tracks moves on
//  to the other of them, so each is read on alternate revolutions. The head
//  stays at the start of the revolution.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::SwapSplitTrack()
{
    std::swap (m_currentTrack, m_splitTrack);

    ResolveSlot();
    m_bitPos = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetAngle
//
//  How far round the revolution the head is, from 0 up to 1.
//
////////////////////////////////////////////////////////////////////////////////

double Disk2NibbleEngine::GetAngle() const
{
    double  angle = 0;
    size_t  bits  = 0;



    if (m_isFluxSlot && m_fluxRevUnits > 0)
    {
        angle = static_cast<double> (m_fluxNow % m_fluxRevUnits) / static_cast<double> (m_fluxRevUnits);
    }
    else
    {
        bits  = GetCurrentTrackBits();
        angle = (bits > 0) ? static_cast<double> (m_bitPos % bits) / static_cast<double> (bits) : 0;
    }

    return angle;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlaceHead
//
//  Puts the head on the newly resolved track at the given angle. Every track
//  change goes by the fraction of a revolution: tracks differ in length by up
//  to a tenth, so carrying the bit index instead would land the head at the
//  wrong point of the disk, and the error would grow with each step.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::PlaceHead (double angle)
{
    size_t  newBits = 0;



    if (m_isFluxSlot)
    {
        SeekFlux (angle);
        return;
    }

    newBits = GetCurrentTrackBits();

    if (newBits == 0)
    {
        m_bitPos = 0;
        return;
    }

    m_bitPos = static_cast<size_t> (llround (angle * static_cast<double> (newBits))) % newBits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SeekFlux
//
//  Starts flux playback at the given angle. The clock restarts at that point
//  of the first revolution, and the cursor at the first transition at or
//  after it.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::SeekFlux (double angle)
{
    const FluxTrack  &  track     = m_disk->GetFluxTrack (m_slot);
    uint64_t            revTicks  = track.GetRevolutionTicks();
    uint64_t            tickInRev = static_cast<uint64_t> (angle * static_cast<double> (revTicks));



    if (tickInRev >= revTicks)
    {
        tickInRev = 0;
    }

    m_fluxRevUnits  = revTicks * kFluxUnitsPerTick;
    m_fluxNow       = tickInRev * kFluxUnitsPerTick;
    m_fluxLastPulse = m_fluxNow;
    m_fluxCursor    = track.FindTransitionAtOrAfter (tickInRev);
    m_fluxDue       = track.HasTransitions() ? m_fluxCursor.tick * kFluxUnitsPerTick : UINT64_MAX;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepFluxPulse
//
//  Reports whether a transition reached the head during the sequencer clock
//  that just moved flux time on. With no real transition for longer than the
//  read amplifier holds its gain -- four cells, the same window the bit-track
//  model uses -- the amplifier turns noise into pulses, once per cell and
//  with the same odds as on a bit track.
//
////////////////////////////////////////////////////////////////////////////////

uint8_t Disk2NibbleEngine::StepFluxPulse()
{
    constexpr uint64_t  kWeakWindowUnits = kHeadWindowCells * kFluxUnitsPerCell;



    uint8_t  pulse = 0;



    if (m_fluxNow >= m_fluxDue)
    {
        const FluxTrack  &  track = m_disk->GetFluxTrack (m_slot);

        pulse           = 1;
        m_fluxLastPulse = m_fluxDue;

        // Two transitions inside one clock reach the sequencer as one pulse.
        while (m_fluxDue <= m_fluxNow)
        {
            track.AdvanceCursor (m_fluxCursor);
            m_fluxDue = m_fluxCursor.tick * kFluxUnitsPerTick;
        }
    }
    else if (m_lssClock == kLssReadClock && m_fluxNow - m_fluxLastPulse > kWeakWindowUnits)
    {
        pulse = NextFakeBit();
    }

    if (pulse != 0)
    {
        m_fluxPulseClock = m_fluxNow;
        m_fluxPulseCount++;
    }

    return pulse;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecordFluxWriteBit
//
//  One written cell on a flux track. The cells are held as bits and spliced
//  into the flux in one pass when the write ends, rather than re-encoding the
//  track a bit at a time.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::RecordFluxWriteBit (uint8_t bit)
{
    if (!m_burstActive)
    {
        m_burstActive    = true;
        m_burstSlot      = m_slot;
        m_burstStartTick = (m_fluxNow % m_fluxRevUnits) / kFluxUnitsPerTick;
        m_burstBits.clear();
        m_disk->SetPendingWriteOwner (this);
    }

    m_burstBits.push_back (bit);
    NoteWrittenCell();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrepareWrite
//
//  Once per write, as it starts: DiskImage::PrepareQuarterTrackWrite returns
//  the slot for a write at this quarter track, which can be a new one, so
//  that a half track's write doesn't replace the whole track beside it. A new
//  slot is a copy of the one under the head, or a blank one as long as a
//  blank position's turn, so the head stays at the same point of the
//  revolution.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::PrepareWrite()
{
    bool    wasBeside = m_isSlotBeside;
    double  angle     = 0;



    if (m_isWritePrepared || m_disk == nullptr || m_disk->IsWriteProtected())
    {
        return;
    }

    angle             = GetAngle();
    m_isWritePrepared = true;

    (void) m_disk->PrepareQuarterTrackWrite (m_currentTrack, kUnformattedTrackBits);
    ResolveSlot();

    //  The two slots can differ in length.
    if (wasBeside)
    {
        PlaceHead (angle);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  NoteWrittenCell
//
//  A write is counted cell by cell from the angle of its first.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::NoteWrittenCell()
{
    if (m_trimCells == 0)
    {
        m_trimStart = GetAngle();
    }

    m_trimCells++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrimNeighbors
//
//  Called as a write ends: DiskImage::TrimNeighborBands erases the written
//  stretch from the data a half track to either side.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::TrimNeighbors()
{
    size_t  turn = 0;



    if (m_trimCells > 0 && m_disk != nullptr)
    {
        turn = m_isFluxSlot ? static_cast<size_t> (m_fluxRevUnits / kFluxUnitsPerCell) : GetCurrentTrackBits();
    }

    if (turn > 0)
    {
        m_disk->TrimNeighborBands (m_currentTrack, m_trimStart, std::min (1.0, static_cast<double> (m_trimCells) / static_cast<double> (turn)));
    }

    m_trimCells = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommitPendingWrite
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::CommitPendingWrite()
{
    if (!m_burstActive)
    {
        return;
    }

    m_burstActive = false;

    if (m_disk != nullptr)
    {
        m_disk->SetPendingWriteOwner (nullptr);
        m_disk->SpliceFluxWrite (m_burstSlot, m_burstStartTick, m_burstBits);
    }

    m_burstBits.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCurrentTrackBits
//
//  Bit length of the stream under the head. A resolved slot reports its
//  real length; an unformatted position (slot -1) reports the nominal
//  blank-track length so the disk keeps spinning and the weak-bit model
//  keeps producing noise.
//
////////////////////////////////////////////////////////////////////////////////

size_t Disk2NibbleEngine::GetCurrentTrackBits() const
{
    int      slot = (m_disk != nullptr && !m_isSlotBeside) ? m_disk->ResolveQuarterTrack (m_currentTrack) : m_slot;
    size_t   bits = 0;



    // No disk at all reports 0 (the drive is empty and must not spin), while
    // an unformatted position on a real disk reports the nominal blank length
    // so rotation and the weak-bit noise model keep running.
    if (m_disk != nullptr)
    {
        bits = (slot < 0) ? kUnformattedTrackBits
                          : m_disk->GetTrackBitCount (slot);
    }

    return bits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetReadLagCells
//
//  Sets how many cells a read runs between extra sequencer clocks. 0 turns
//  the lag off, for nominal speed.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::SetReadLagCells (int cells)
{
    m_readLagCells = cells;
    m_lagCellCount = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::Reset()
{
    constexpr uint8_t    kLssInitialState      = 2;



    CommitPendingWrite();
    TrimNeighbors();

    m_motorOn         = false;
    m_writeMode       = false;
    m_shiftLoadMode   = false;
    m_bitPos          = 0;
    m_lssState        = kLssInitialState;
    m_lssClock        = 0;
    m_lagCellCount    = 0;
    m_readLatch       = 0;
    m_bus             = 0;
    m_latchIsFresh    = false;
    m_readNibbles     = 0;
    m_writeNibbles    = 0;
    m_headWindow      = 0;
    m_fakeBitState    = kFakeBitSeed;
    m_isWritePrepared = false;

    ResolveSlot();
    PlaceHead (0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Tick
//
//  Advance the Logic State Sequencer by two LSS clocks per CPU cycle.
//  Motor-off freezes the sequencer (the controller models the ~1s
//  post-command spindown separately).
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::Tick (uint32_t cpuCycles)
{
    constexpr uint32_t   kLssClocksPerCpuCycle = 2;



    uint32_t   lssClocks = 0;
    uint32_t   i         = 0;

    if (!m_motorOn)
    {
        return;
    }

    lssClocks = cpuCycles * kLssClocksPerCpuCycle;

    for (i = 0; i < lssClocks; i++)
    {
        StepLss();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepCell
//
////////////////////////////////////////////////////////////////////////////////

uint8_t Disk2NibbleEngine::StepCell (bool isWriting, uint8_t bit)
{
    constexpr int  kLssClocksPerCell = 8;
    bool           hasTrack          = false;
    bool           writing           = false;
    uint8_t        rawBit            = 0;
    uint8_t        pulse             = 0;
    size_t         trackBits         = 0;



    if (m_disk != nullptr && m_disk->GetLayoutGeneration() != m_layoutGeneration)
    {
        RefreshSlot();
    }

    if (isWriting)
    {
        PrepareWrite();
    }

    hasTrack = (m_slot >= 0);
    writing  = isWriting && hasTrack && !m_disk->IsWriteProtected();

    if (m_isFluxSlot)
    {
        for (m_lssClock = 0; m_lssClock < kLssClocksPerCell; m_lssClock++)
        {
            m_fluxNow += kFluxUnitsPerLssClock;

            if (m_lssClock == kLssReadClock || m_fluxNow >= m_fluxDue)
            {
                pulse = (uint8_t) (pulse | StepFluxPulse());
            }
        }

        m_lssClock = 0;

        if (writing)
        {
            RecordFluxWriteBit (bit);
        }
        else if (m_burstActive)
        {
            CommitPendingWrite();
        }
    }
    else if (hasTrack)
    {
        rawBit = m_disk->ReadBit (m_slot, m_bitPos);

        if (m_faults != nullptr)
        {
            rawBit  = m_faults->FilterReadBit (m_currentTrack, m_bitPos, rawBit);
            writing = writing && m_faults->IsWritable (m_currentTrack, m_bitPos);
        }

        pulse = ApplyHeadWindow (rawBit);

        if (writing)
        {
            NoteWrittenCell();
            m_disk->WriteBit (m_slot, m_bitPos, bit);
        }

        trackBits = m_disk->GetTrackBitCount (m_slot);

        if (trackBits > 0)
        {
            m_bitPos = (m_bitPos + 1) % trackBits;
        }

        if (m_bitPos == 0 && m_splitTrack >= 0 && !writing)
        {
            SwapSplitTrack();
        }
    }
    else
    {
        pulse = ApplyHeadWindow (0);

        if (m_disk != nullptr)
        {
            m_bitPos = (m_bitPos + 1) % kUnformattedTrackBits;
        }
    }

    return pulse;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepLss
//
//  One 2 MHz Logic State Sequencer clock. Faithful port of the P6 state
//  machine: sample the read pulse (clock 4 only), index the sequencer ROM
//  by {pulse, latch MSB, Q6, Q7, state}, execute the resulting command,
//  advance to the next state, and -- at clock 4 -- write any outgoing bit
//  and advance the head one bit cell.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::StepLss()
{
    constexpr int      kLssMaxClock    = 7;
    constexpr uint8_t  kIdxNoPulse     = 0x01;
    constexpr uint8_t  kIdxLatchMsb    = 0x02;
    constexpr uint8_t  kIdxQ6          = 0x04;
    constexpr uint8_t  kIdxQ7          = 0x08;
    constexpr int      kIdxStateShift  = 4;
    constexpr uint8_t  kLssCommandMask = 0x0F;
    constexpr int      kLssStateShift  = 4;
    constexpr uint8_t  kLssStateMask   = 0x0F;



    bool     readClock = (m_lssClock == kLssReadClock);
    bool     hasTrack  = false;
    bool     writing   = false;
    bool     prevMsb   = false;
    uint8_t  rawBit    = 0;
    uint8_t  pulse     = 0;
    uint8_t  outBit    = 0;
    uint8_t  command   = 0;
    size_t   trackBits = 0;

    if (m_disk != nullptr && m_disk->GetLayoutGeneration() != m_layoutGeneration)
    {
        RefreshSlot();
    }

    if (m_writeMode)
    {
        PrepareWrite();
    }

    // A mapped track implies a disk; with no disk the slot is -1.
    hasTrack = (m_slot >= 0);

    // Read side. A flux track can deliver a pulse on any clock; a bit track
    // delivers one bit per cell, on the read clock. With no track under the
    // head the head window turns silence into noise, as an empty drive does.
    if (m_isFluxSlot)
    {
        // Flux time stops for a read lag's extra clock.
        if (m_lssClock != kLssLagClock)
        {
            m_fluxNow += kFluxUnitsPerLssClock;
        }

        if (readClock || m_fluxNow >= m_fluxDue)
        {
            pulse = StepFluxPulse();
        }
    }
    else if (readClock)
    {
        rawBit = hasTrack ? m_disk->ReadBit (m_slot, m_bitPos) : 0;

        if (m_faults != nullptr)
        {
            rawBit = m_faults->FilterReadBit (m_currentTrack, m_bitPos, rawBit);
        }

        pulse = ApplyHeadWindow (rawBit);
    }

    // The sequencer: index the P6 ROM by {state, Q7, Q6, latch MSB, no pulse}
    // and run the command it gives.
    prevMsb = (m_readLatch & kLatchMsbMask) != 0;
    command = kSequencerRom16[(m_lssState << kIdxStateShift)
                              | (m_writeMode     ? kIdxQ7       : 0)
                              | (m_shiftLoadMode ? kIdxQ6       : 0)
                              | (prevMsb         ? kIdxLatchMsb : 0)
                              | (pulse           ? 0            : kIdxNoPulse)];

    switch (command & kLssCommandMask)
    {
        case kLssCmdClr:
            m_readLatch = 0;
            break;
        case kLssCmdShiftZero:
            m_readLatch = static_cast<uint8_t> (m_readLatch << 1);
            break;
        case kLssCmdShiftOne:
            m_readLatch = static_cast<uint8_t> ((m_readLatch << 1) | 0x01);
            break;
        case kLssCmdShiftRight:
            // Write-protect sense: the switch reads back as the latch MSB.
            m_readLatch = static_cast<uint8_t> (m_readLatch >> 1);

            if (m_disk != nullptr && m_disk->IsWriteProtected())
            {
                m_readLatch |= kLatchMsbMask;
            }

            break;
        case kLssCmdLoad:
            m_readLatch = m_bus;
            break;
        default:
            break;
    }

    m_lssState = static_cast<uint8_t> ((command >> kLssStateShift) & kLssStateMask);

    // A rising latch MSB in read mode means a whole nibble has assembled.
    if (!m_shiftLoadMode && !m_writeMode && !prevMsb && (m_readLatch & kLatchMsbMask) != 0)
    {
        m_latchIsFresh = true;
        m_readNibbles++;
    }

    // Write side and head motion, once per cell. The bit written is the latch
    // MSB -- the shift register's serial output -- not the sequencer state's
    // high bit: the two only agree in the hardware's sub-clock lockstep,
    // which catching the sequencer up in bursts cannot hold (GH #89).
    if (readClock)
    {
        writing = m_writeMode && hasTrack && !m_disk->IsWriteProtected();
        outBit  = (m_readLatch & kLatchMsbMask) ? 1 : 0;

        if (m_isFluxSlot)
        {
            // Flux keeps its own time, so there is no cursor to move. The
            // cells are collected and spliced in when the write ends.
            if (writing)
            {
                RecordFluxWriteBit (outBit);
            }
            else if (m_burstActive)
            {
                CommitPendingWrite();
            }
        }
        else if (hasTrack)
        {
            if (writing && (m_faults == nullptr || m_faults->IsWritable (m_currentTrack, m_bitPos)))
            {
                NoteWrittenCell();
                m_disk->WriteBit (m_slot, m_bitPos, outBit);
            }

            trackBits = m_disk->GetTrackBitCount (m_slot);

            if (trackBits > 0)
            {
                m_bitPos = (m_bitPos + 1) % trackBits;
            }

            if (m_bitPos == 0 && m_splitTrack >= 0 && !writing)
            {
                SwapSplitTrack();
            }
        }
        else if (m_disk != nullptr)
        {
            // A disk with nothing recorded at this position still turns
            // under the head.
            m_bitPos = (m_bitPos + 1) % kUnformattedTrackBits;
        }
    }

    // A read lag inserts one extra clock after every Nth cell's last clock. A
    // negative one leaves out the last clock of every Nth cell of a bit track.
    if (m_lssClock == kLssMaxClock && !m_writeMode && m_readLagCells > 0 && ++m_lagCellCount >= m_readLagCells)
    {
        m_lagCellCount = 0;
        m_lssClock     = kLssLagClock;
    }
    else if (m_lssClock == kLssMaxClock - 1 && m_readLagCells < 0 && !m_writeMode && !m_isFluxSlot && ++m_lagCellCount >= -m_readLagCells)
    {
        m_lagCellCount = 0;
        m_lssClock     = 0;
    }
    else if (++m_lssClock > kLssMaxClock)
    {
        m_lssClock = 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadLatch
//
//  Pure sample of the data register, exactly as the 6502 sees it when it
//  reads $C0EC. The LSS has already been ticked forward to the current
//  cycle by the controller, so the latch holds the correct value. There
//  is NO side effect: the CPU spins a tight LDA $C0EC / BPL loop and must
//  see the same byte on repeated reads until the next nibble assembles.
//
////////////////////////////////////////////////////////////////////////////////

uint8_t Disk2NibbleEngine::ReadLatch()
{
    return m_readLatch;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteLatch
//
//  Stores the CPU-written byte on the controller bus. The LSS LOAD command
//  (Q6 high, Q7 high) copies the bus into the data latch, after which the
//  shift path (Q6 low, Q7 high) streams it onto the track one bit per cell.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::WriteLatch (uint8_t value)
{
    m_bus = value;
    m_writeNibbles++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConsumeFreshNibble
//
//  Passive-watcher side channel: returns true exactly once per LSS
//  "byte ready" rising edge. The controller calls this AFTER ReadLatch
//  so the watcher's address-mark / data-mark state machines see exactly
//  one nibble per assembly cycle instead of the CPU-visible repeat
//  stream. Does NOT touch m_readLatch, so the CPU-visible byte returned
//  by ReadLatch is unchanged.
//
//  Returns false unless both the latch is fresh AND its MSB is set.
//
////////////////////////////////////////////////////////////////////////////////

bool Disk2NibbleEngine::ConsumeFreshNibble (uint8_t & outNibble)
{
    // Both conditions matter: fresh means this is a new assembly cycle, and
    // the MSB means the LSS has finished shifting a whole nibble in.
    bool  ready = m_latchIsFresh && (m_readLatch & kLatchMsbMask) != 0;



    if (ready)
    {
        outNibble      = m_readLatch;
        m_latchIsFresh = false;
    }

    return ready;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyHeadWindow
//
//  The MC3470 read amplifier, from the WOZ 2 reference's section "Freaking
//  Out Like a MC3470". Each bit cell is shifted into a 4-bit
//  window. The bit passed on is the window's bit 1, one cell late, which
//  is the amplifier's latency. With all four cells empty of flux the
//  amplifier has no signal and turns up its gain until noise reads as
//  transitions, so the bit passed on is a fake one. Copy protection that
//  reads an unformatted stretch twice checks that it differs.
//
////////////////////////////////////////////////////////////////////////////////

uint8_t Disk2NibbleEngine::ApplyHeadWindow (uint8_t inBit)
{
    constexpr uint8_t  kWindowMask = (1 << kHeadWindowCells) - 1;



    m_headWindow = (uint8_t) (((m_headWindow << 1) | (inBit & 1)) & kWindowMask);

    return (m_headWindow != 0) ? (uint8_t) ((m_headWindow >> 1) & 1) : NextFakeBit();
}





////////////////////////////////////////////////////////////////////////////////
//
//  NextFakeBit
//
//  A 1 about 30% of the time, the share in the WOZ 2 reference. Each
//  drive steps a xorshift generator from a fixed seed, so a run reads the
//  same fake bits each time, and two reads of one stretch differ.
//
////////////////////////////////////////////////////////////////////////////////

uint8_t Disk2NibbleEngine::NextFakeBit()
{
    m_fakeBitState ^= m_fakeBitState << 13;
    m_fakeBitState ^= m_fakeBitState >> 17;
    m_fakeBitState ^= m_fakeBitState << 5;

    return (m_fakeBitState % 10 < 3) ? 1 : 0;
}


