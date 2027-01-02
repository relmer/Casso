#include "Pch.h"

#include "Machines/Apple2/Common/Disk2NibbleEngine.h"
#include "Devices/Disk/DiskImage.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Machines/Apple2/Common/DriveFaultModel.h"
#include "Machines/Apple2/Common/NibbleFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  The blank track's length
//
////////////////////////////////////////////////////////////////////////////////

static_assert (Disk2NibbleEngine::kUnformattedTrackBits == NibbleFormat::kTrackBitCapacity,
               "a track the guest creates is the length a sector image's tracks are");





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
//  A write open here is ended in the image, which then has no pointer to the
//  freed drive.
//
////////////////////////////////////////////////////////////////////////////////

Disk2NibbleEngine::~Disk2NibbleEngine()
{
    EndPendingWrite();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PeekLatchAfter
//
//  A pending flux-track write is cleared on the copy before it runs, so the
//  copy cannot put it in the image, neither on the way nor when it goes.
//
////////////////////////////////////////////////////////////////////////////////

uint8_t Disk2NibbleEngine::PeekLatchAfter (uint32_t cpuCycles) const
{
    Disk2NibbleEngine  copy = MakePeekCopy();



    copy.AdvancePeekCopy (cpuCycles);

    return copy.m_readLatch;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakePeekCopy
//
////////////////////////////////////////////////////////////////////////////////

Disk2NibbleEngine Disk2NibbleEngine::MakePeekCopy() const
{
    Disk2NibbleEngine  copy = *this;



    copy.m_burstActive = false;
    copy.m_trimCells   = 0;
    copy.m_burstBits.clear();

    return copy;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AdvancePeekCopy
//
//  A write the run begins is cleared after it, as MakePeekCopy clears one.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::AdvancePeekCopy (uint32_t cpuCycles)
{
    Tick (cpuCycles);

    m_burstActive = false;
    m_trimCells   = 0;
    m_burstBits.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SkipPeekCopy
//
//  Moves the head on by whole blocks of cells, so the cell clock and the
//  read lag's count end where they began. A block is one cell, or with a
//  read lag the cells to the next lag clock, which adds one clock, and two
//  of either when its clocks are odd, since a CPU cycle is two clocks. A
//  flux track is placed by its angle after the move.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t Disk2NibbleEngine::SkipPeekCopy (uint64_t cpuCycles)
{
    constexpr uint64_t  kLssClocksPerCpuCycle = 2;
    constexpr uint64_t  kLssClocksPerCell     = 8;
    uint64_t            blockCells            = (m_readLagCells > 0) ? (uint64_t) m_readLagCells : 1;
    uint64_t            blockClocks           = blockCells * kLssClocksPerCell + ((m_readLagCells > 0) ? 1 : 0);
    uint64_t            blocks                = 0;
    uint64_t            skippedClocks         = 0;
    size_t              bits                  = GetCurrentTrackBits();
    double              angle                 = 0;



    if (!m_motorOn || (bits == 0 && !m_isFluxSlot))
    {
        return cpuCycles;
    }

    if (blockClocks % kLssClocksPerCpuCycle != 0)
    {
        blockCells  *= 2;
        blockClocks *= 2;
    }

    blocks        = cpuCycles * kLssClocksPerCpuCycle / blockClocks;
    skippedClocks = blocks * blockClocks;

    if (m_isFluxSlot)
    {
        angle = (double) ((m_fluxNow + skippedClocks * kFluxUnitsPerLssClock) % m_fluxRevUnits) / (double) m_fluxRevUnits;
        SeekFlux (angle);
    }
    else
    {
        m_bitPos = (size_t) ((m_bitPos + blocks * blockCells % bits) % bits);
    }

    return skippedClocks / kLssClocksPerCpuCycle;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsSameReadState
//
////////////////////////////////////////////////////////////////////////////////

bool Disk2NibbleEngine::IsSameReadState (const Disk2NibbleEngine & other) const
{
    return m_disk             == other.m_disk             &&
           m_currentTrack     == other.m_currentTrack     &&
           m_motorOn          == other.m_motorOn          &&
           m_writeMode        == other.m_writeMode        &&
           m_shiftLoadMode    == other.m_shiftLoadMode    &&
           m_bitPos           == other.m_bitPos           &&
           m_lssState         == other.m_lssState         &&
           m_lssClock         == other.m_lssClock         &&
           m_lagCellCount     == other.m_lagCellCount     &&
           m_readLatch        == other.m_readLatch        &&
           m_bus              == other.m_bus              &&
           m_latchIsFresh     == other.m_latchIsFresh     &&
           m_headWindow       == other.m_headWindow       &&
           m_fakeBitState     == other.m_fakeBitState     &&
           m_slot             == other.m_slot             &&
           m_isFluxSlot       == other.m_isFluxSlot       &&
           m_isReadBlocked    == other.m_isReadBlocked    &&
           m_isSensorCovered  == other.m_isSensorCovered  &&
           m_layoutGeneration == other.m_layoutGeneration &&
           m_fluxNow          == other.m_fluxNow          &&
           m_fluxDue          == other.m_fluxDue          &&
           m_fluxLastPulse    == other.m_fluxLastPulse    &&
           m_fluxRevUnits     == other.m_fluxRevUnits     &&
           m_fluxPulseClock   == other.m_fluxPulseClock   &&
           m_fluxPulseCount   == other.m_fluxPulseCount;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PeekNibbles
//
//  One bit cell at a time on the copy, taking each nibble as it assembles,
//  for at most a revolution and a half. A weak bit drawn on the way moves
//  the copy's generator, so comparing the two generators finds a random
//  region.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::PeekNibbles (int count, std::vector<Byte> & outNibbles, bool & outIsRandom) const
{
    constexpr int      kCellLimit = 75000;
    Disk2NibbleEngine  copy       = *this;
    uint8_t            nibble     = 0;



    copy.m_burstActive = false;
    copy.m_trimCells   = 0;
    copy.m_burstBits.clear();
    outNibbles.clear();

    for (int cell = 0; cell < kCellLimit && (int) outNibbles.size() < count; cell++)
    {
        copy.Tick (kCyclesPerBit);

        if (copy.ConsumeFreshNibble (nibble))
        {
            outNibbles.push_back (nibble);
        }
    }

    outIsRandom = copy.m_fakeBitState != m_fakeBitState;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetDiskImage
//
//  Called by Disk2Controller on Mount / Eject / DriveSelect transitions.
//  Resets the bit cursor so the new image starts streaming from offset 0.
//
//  The disk store ends an open write before it frees or replaces an image, so
//  a write open here means that the old image is alive. Its cells go into the
//  image, with no trim.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::SetDiskImage (DiskImage * disk)
{
    if (IsWriteOpen() && m_disk != nullptr)
    {
        SpliceWrite();
        m_disk->SetPendingWriteOwner (nullptr);
    }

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
//  The motor going off ends a write even with Q7 high. The trim is done here
//  so it is in the image before the controller's motor-off flush.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::SetMotorOn (bool on)
{
    if (!on)
    {
        EndPendingWrite();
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
        SpliceWrite();
        EndTrim();

        m_isWritePrepared = false;

        SettleSlot();
    }

    m_writeMode = q7;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsWriting
//
//  Whether the disk is partway through a write: from the switch to write mode
//  until the switch back or until the motor is off. Never for a disk that
//  can't be written.
//
////////////////////////////////////////////////////////////////////////////////

bool Disk2NibbleEngine::IsWriting() const
{
    bool  isWritable = m_disk != nullptr && m_disk->IsLoaded() && !m_disk->IsWriteProtected();



    return IsWriteOpen() || (m_motorOn && m_writeMode && isWritable);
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
        SpliceWrite();
        EndTrim();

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
    FindSlot (!m_isWritePrepared);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindSlot
//
//  `canReadBeside` specifies whether the head can read the quarter track
//  before an erased one (DiskImage::ResolveHeadSlot).
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::FindSlot (bool canReadBeside)
{
    int  mapped = (m_disk != nullptr) ? m_disk->ResolveQuarterTrack (m_currentTrack) : -1;



    m_slot             = (m_disk != nullptr && canReadBeside) ? m_disk->ResolveHeadSlot (m_currentTrack, m_lastStep) : mapped;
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
//  at the same point of the revolution. A write in progress prepares its slot
//  again, since a step back can remove the slot the write started in.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::RefreshSlot()
{
    double  angle = GetAngle();



    m_isWritePrepared = false;

    ResolveSlot();
    PlaceHead (angle);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettleSlot
//
//  Called after a write ends, which can splice a flux track. RefreshSlot
//  rounds a flux track's time to a whole tick, so a refresh left for the next
//  clock would be absent from a machine loaded from a state saved before it.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::SettleSlot()
{
    if (m_disk != nullptr && m_disk->GetLayoutGeneration() != m_layoutGeneration)
    {
        RefreshSlot();
    }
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
//  The angle is rounded to a unit, not to a tick, so on a track of the same
//  length the clock goes back to exactly where it was. A write saved many
//  times seeks after each save, and a fraction of a tick lost each time would
//  add up.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::SeekFlux (double angle)
{
    const FluxTrack  &  track    = m_disk->GetFluxTrack (m_slot);
    uint64_t            revUnits = track.GetRevolutionTicks() * kFluxUnitsPerTick;
    uint64_t            units    = static_cast<uint64_t> (llround (angle * static_cast<double> (revUnits)));



    if (units >= revUnits)
    {
        units = 0;
    }

    m_fluxRevUnits  = revUnits;
    m_fluxNow       = units;
    m_fluxLastPulse = m_fluxNow;
    m_fluxCursor    = track.FindTransitionAtOrAfter ((units + kFluxUnitsPerTick - 1) / kFluxUnitsPerTick);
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
//  track a bit at a time. A write that runs past a whole turn goes over its
//  start again, so each turn is spliced in as it ends.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::RecordFluxWriteBit (uint8_t bit)
{
    if (!m_burstActive)
    {
        m_burstActive = true;
        m_burstSlot   = m_slot;
        m_burstStart  = m_fluxNow % m_fluxRevUnits;
        m_burstBits.clear();
    }

    m_burstBits.push_back (bit);
    NoteWrittenCell();

    if (m_burstBits.size() >= m_fluxRevUnits / kFluxUnitsPerCell)
    {
        SpliceWrite();
        SettleSlot();
    }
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
//  revolution. An empty drive's image, which has no disk loaded, doesn't
//  get a slot: it isn't in the machine's state, so a slot made there would
//  differ between a run and its replay.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::PrepareWrite()
{
    bool    wasBeside = m_isSlotBeside;
    double  angle     = 0;



    if (m_isWritePrepared || m_disk == nullptr || !m_disk->IsLoaded() || m_disk->IsWriteProtected())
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
//  A write is counted cell by cell from the angle of its first. From that
//  cell on, a save or an eject of the image ends the write first.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::NoteWrittenCell()
{
    if (m_trimCells == 0)
    {
        m_trimStart = GetAngle();
        m_disk->SetPendingWriteOwner (this);
    }

    m_trimCells++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrimNeighbors
//
//  DiskImage::TrimNeighborBands erases the stretch written since the write
//  began from the data a half track to either side.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::TrimNeighbors()
{
    uint64_t  turn = 0;
    uint64_t  cell = m_isFluxSlot ? kFluxUnitsPerCell : 1;



    if (m_trimCells > 0 && m_disk != nullptr)
    {
        turn = m_isFluxSlot ? m_fluxRevUnits : GetCurrentTrackBits();
    }

    if (turn > 0)
    {
        m_disk->TrimNeighborBands (m_currentTrack, m_trimStart, std::min (1.0, static_cast<double> (m_trimCells * cell) / static_cast<double> (turn)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EndTrim
//
//  Called as a write ends.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::EndTrim()
{
    TrimNeighbors();

    if (m_trimCells > 0 && m_disk != nullptr)
    {
        m_disk->SetPendingWriteOwner (nullptr);
    }

    m_trimCells = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommitPendingWrite
//
//  The disk calls this as its file is saved in the middle of a write. The
//  count of written cells isn't reset, so a machine that saved has the same
//  state as its replay, which doesn't save. A splice moves the track's
//  transitions, so the head's place among them is looked up again.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::CommitPendingWrite()
{
    if (IsWriteOpen())
    {
        SpliceWrite();
        TrimNeighbors();
        SettleSlot();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EndPendingWrite
//
//  Ends the open write, if there is one. A guest that goes on writing starts
//  another at the next cell.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::EndPendingWrite()
{
    if (IsWriteOpen())
    {
        SpliceWrite();
        EndTrim();
        SettleSlot();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SpliceWrite
//
//  The slot under the head isn't looked up again. As a write ends, that is
//  done after the trim, since the trim can change which track the head reads.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::SpliceWrite()
{
    if (!m_burstActive)
    {
        return;
    }

    m_burstActive = false;

    if (m_disk != nullptr)
    {
        m_disk->SpliceFluxWrite (m_burstSlot, m_burstStart, m_burstBits);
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



    SpliceWrite();
    EndTrim();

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
//  SetReadBlocked
//
//  With no pulses the latch stays at its last nibble. The drives of a
//  controller share one latch, so it has a nibble from another drive when
//  this drive has not been read.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::SetReadBlocked (bool isBlocked)
{
    if (isBlocked && !m_isReadBlocked && m_readLatch == 0)
    {
        m_readLatch = kLatchMsbMask;
    }

    m_isReadBlocked = isBlocked;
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
//  The controller calls SetWriteMode for a Disk II card only. With an IWM a
//  write starts at its first cell and ends at the first cell that isn't
//  written, after Q7 or the motor switch goes off or the buffer runs dry.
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



    if (isWriting != m_writeMode)
    {
        SetWriteMode (isWriting);
    }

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
            EndPendingWrite();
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
    constexpr int  kLssMaxClock = 7;



    bool     readClock = (m_lssClock == kLssReadClock);
    bool     hasTrack  = false;
    uint8_t  pulse     = 0;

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

    pulse = SampleReadPulse (readClock, hasTrack);

    RunSequencer (pulse);

    if (readClock)
    {
        StepBitCell (hasTrack);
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
//  SampleReadPulse
//
//  The read side. A flux track can deliver a pulse on any clock; a bit track
//  delivers one bit per cell, on the read clock. With no track under the
//  head the head window turns silence into noise, as an empty drive does.
//
////////////////////////////////////////////////////////////////////////////////

uint8_t Disk2NibbleEngine::SampleReadPulse (bool readClock, bool hasTrack)
{
    uint8_t  rawBit = 0;
    uint8_t  pulse  = 0;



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

    return m_isReadBlocked ? 0 : pulse;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunSequencer
//
//  The sequencer: index the P6 ROM by {state, Q7, Q6, latch MSB, no pulse},
//  run the command it gives, and advance to the next state.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::RunSequencer (uint8_t pulse)
{
    constexpr uint8_t  kIdxNoPulse     = 0x01;
    constexpr uint8_t  kIdxLatchMsb    = 0x02;
    constexpr uint8_t  kIdxQ6          = 0x04;
    constexpr uint8_t  kIdxQ7          = 0x08;
    constexpr int      kIdxStateShift  = 4;
    constexpr uint8_t  kLssCommandMask = 0x0F;
    constexpr int      kLssStateShift  = 4;
    constexpr uint8_t  kLssStateMask   = 0x0F;



    bool     prevMsb = (m_readLatch & kLatchMsbMask) != 0;
    uint8_t  command = 0;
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

            if (m_isSensorCovered || (m_disk != nullptr && m_disk->IsWriteProtected()))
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
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepBitCell
//
//  The write side and head motion, once per cell, on the read clock. The bit
//  written is the latch MSB -- the shift register's serial output -- not the
//  sequencer state's high bit: the two only agree in the hardware's
//  sub-clock lockstep, which catching the sequencer up in bursts cannot hold
//  (GH #89).
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::StepBitCell (bool hasTrack)
{
    bool     writing   = false;
    uint8_t  outBit    = (m_readLatch & kLatchMsbMask) ? 1 : 0;
    size_t   trackBits = 0;



    writing = m_writeMode && hasTrack && !m_disk->IsWriteProtected();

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
            EndPendingWrite();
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





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Disk2NibbleEngine::SaveState (StateWriter & writer) const
{
    writer.BeginSection (kStateTag, kStateVersion);

    writer.WriteByte   (static_cast<Byte> (m_currentTrack));
    writer.WriteBool   (m_motorOn);
    writer.WriteBool   (m_writeMode);
    writer.WriteBool   (m_shiftLoadMode);
    writer.WriteUInt64 (m_bitPos);
    writer.WriteByte   (m_lssState);
    writer.WriteByte   (static_cast<Byte> (m_lssClock));
    writer.WriteByte   (m_readLatch);
    writer.WriteByte   (m_bus);
    writer.WriteBool   (m_latchIsFresh);
    writer.WriteByte   (m_headWindow);
    writer.WriteUInt32 (m_fakeBitState);
    writer.WriteUInt64 (m_readNibbles);
    writer.WriteUInt64 (m_writeNibbles);
    writer.WriteBool   (m_isWritePrepared);
    writer.WriteUInt32 (static_cast<uint32_t> (m_lagCellCount));
    writer.WriteUInt64 (m_trimCells);
    writer.WriteUInt64 (std::bit_cast<uint64_t> (m_trimStart));
    writer.WriteUInt32 (static_cast<uint32_t> (m_lastStep));
    writer.WriteBool   (m_isSlotBeside);

    WriteFluxState (writer);

    return writer.EndSection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
//  Reads into locals and range-checks the head position, the sequencer state
//  and clock, and the bit cursor before committing anything, so a bad blob
//  leaves the engine as it was. The cursor is checked against the track the
//  loaded head position resolves to on the disk now attached; an empty drive
//  or an unformatted position has no length to check against. The flux fields
//  are checked against the flux track the head is over, and the slot under the
//  head is looked up again afterward without moving the head, since the saved
//  position is exact.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Disk2NibbleEngine::LoadState (StateReader & reader)
{
    constexpr uint8_t  kLssStateCount = 16;
    constexpr Byte     kLssClockCount = kLssLagClock + 1;



    HRESULT   hr            = S_OK;
    uint16_t  version       = 0;
    Byte      currentTrack  = 0;
    bool      motorOn       = false;
    bool      writeMode     = false;
    bool      shiftLoadMode = false;
    uint64_t  bitPos        = 0;
    Byte      lssState      = 0;
    Byte      lssClock      = 0;
    Byte      readLatch     = 0;
    Byte      bus           = 0;
    bool      latchIsFresh  = false;
    Byte      headWindow    = 0;
    uint32_t  weakRngState  = 0;
    uint64_t  readNibbles   = 0;
    uint64_t  writeNibbles  = 0;
    bool      isPrepared    = false;
    uint32_t  lagCellCount  = 0;
    uint64_t  trimCells     = 0;
    uint64_t  trimStartBits = 0;
    double    trimStart     = 0;
    uint32_t  stepBits      = 0;
    int       lastStep      = 0;
    bool      isSlotBeside  = false;
    int       slot          = -1;
    size_t    trackBits     = 0;
    bool      isOnTrack     = false;
    SavedFlux flux;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    // Version 1 had no flux timeline and was never released, so it does not
    // load.
    CBREx (version >= kOldestStateVersion, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    reader.ReadByte   (currentTrack);
    reader.ReadBool   (motorOn);
    reader.ReadBool   (writeMode);
    reader.ReadBool   (shiftLoadMode);
    reader.ReadUInt64 (bitPos);
    reader.ReadByte   (lssState);
    reader.ReadByte   (lssClock);
    reader.ReadByte   (readLatch);
    reader.ReadByte   (bus);
    reader.ReadBool   (latchIsFresh);
    reader.ReadByte   (headWindow);
    reader.ReadUInt32 (weakRngState);
    reader.ReadUInt64 (readNibbles);
    reader.ReadUInt64 (writeNibbles);

    // Version 2 has no write-prepared flag.
    if (version >= 3)
    {
        reader.ReadBool (isPrepared);
    }

    // Versions before 4 have no read lag.
    if (version >= kLagStateVersion)
    {
        reader.ReadUInt32 (lagCellCount);
    }

    // Versions before 5 load with no trim due.
    if (version >= kTrimStateVersion)
    {
        reader.ReadUInt64 (trimCells);
        reader.ReadUInt64 (trimStartBits);
        trimStart = std::bit_cast<double> (trimStartBits);
    }

    // Versions before 6 load as a head that hasn't moved.
    if (version >= kStepStateVersion)
    {
        reader.ReadUInt32 (stepBits);
        reader.ReadBool   (isSlotBeside);
        lastStep = static_cast<int> (stepBits);
    }

    hr = ReadFluxState (reader, flux);
    CHR (hr);

    // Versions before 7 have the start of a write in ticks.
    if (version < kUnitStateVersion)
    {
        flux.burstStart *= kFluxUnitsPerTick;
    }

    hr = reader.EndSection();
    CHR (hr);

    CBREx (currentTrack <= kMaxTrack,      HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (lssState     <  kLssStateCount, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (lssClock     <  kLssClockCount, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (lagCellCount <= INT_MAX,        HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    // A part of a turn; a NaN fails too.
    CBREx (trimStart >= 0 && trimStart < 1, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    CBREx (lastStep >= -1 && lastStep <= 1, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    if (m_disk != nullptr)
    {
        slot      = isSlotBeside ? m_disk->ResolveHeadSlot (currentTrack, lastStep) : m_disk->ResolveQuarterTrack (currentTrack);
        trackBits = (slot < 0) ? kUnformattedTrackBits : m_disk->GetTrackBitCount (slot);
    }

    CBREx (trackBits == 0 || bitPos < trackBits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hr = CheckFluxState (flux);
    CHR (hr);

    isOnTrack = IsOnFluxTrack (flux, slot);

    m_currentTrack    = currentTrack;
    m_motorOn         = motorOn;
    m_writeMode       = writeMode;
    m_shiftLoadMode   = shiftLoadMode;
    m_bitPos          = static_cast<size_t> (bitPos);
    m_lssState        = lssState;
    m_lssClock        = lssClock;
    m_readLatch       = readLatch;
    m_bus             = bus;
    m_latchIsFresh    = latchIsFresh;
    m_headWindow      = headWindow;
    m_fakeBitState    = weakRngState;
    m_readNibbles     = readNibbles;
    m_writeNibbles    = writeNibbles;
    m_isWritePrepared = isPrepared;
    m_lagCellCount    = static_cast<int> (lagCellCount);
    m_trimCells       = static_cast<size_t> (trimCells);
    m_trimStart       = trimStart;
    m_lastStep        = lastStep;

    ApplyFluxState (flux, isSlotBeside);

    //  An earlier version could save a place on the track from before a write
    //  went into it. The slot is the saved one, and only the place is found
    //  again.
    if (!isOnTrack)
    {
        PlaceHead (GetAngle());
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteFluxState
//
//  The flux timeline and cursor, the pulse diagnostics, and a write held for
//  a flux track with its cells so far. A held write is saved rather than put
//  into the track, since putting it in would change the disk and the head
//  position at a moment the machine did not.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::WriteFluxState (StateWriter & writer) const
{
    writer.WriteUInt64 (m_fluxNow);
    writer.WriteUInt64 (m_fluxDue);
    writer.WriteUInt64 (m_fluxLastPulse);
    writer.WriteUInt64 (m_fluxRevUnits);
    writer.WriteUInt64 (m_fluxCursor.nextIndex);
    writer.WriteUInt64 (m_fluxCursor.tick);
    writer.WriteUInt64 (m_fluxPulseClock);
    writer.WriteUInt64 (m_fluxPulseCount);
    writer.WriteBool   (m_burstActive);
    writer.WriteUInt32 (static_cast<uint32_t> (m_burstSlot));
    writer.WriteUInt64 (m_burstStart);
    writer.WriteUInt32 (static_cast<uint32_t> (m_burstBits.size()));
    writer.WriteBytes  (m_burstBits.data(), m_burstBits.size());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadFluxState
//
//  The fields WriteFluxState saved. The held write's length is capped before
//  its buffer is sized.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Disk2NibbleEngine::ReadFluxState (StateReader & reader, SavedFlux & outFlux)
{
    constexpr uint32_t  kMostSavedCells = 0x10000000;
    HRESULT             hr              = S_OK;
    uint64_t            nextIndex       = 0;
    uint32_t            burstSlot       = 0;
    uint32_t            bitCount        = 0;
    bool                isAllowed       = false;



    reader.ReadUInt64 (outFlux.now);
    reader.ReadUInt64 (outFlux.due);
    reader.ReadUInt64 (outFlux.lastPulse);
    reader.ReadUInt64 (outFlux.revUnits);
    reader.ReadUInt64 (nextIndex);
    reader.ReadUInt64 (outFlux.cursor.tick);
    reader.ReadUInt64 (outFlux.pulseClock);
    reader.ReadUInt64 (outFlux.pulseCount);
    reader.ReadBool   (outFlux.burstActive);
    reader.ReadUInt32 (burstSlot);
    reader.ReadUInt64 (outFlux.burstStart);
    reader.ReadUInt32 (bitCount);

    //  A state from an earlier version can have a write of many turns.
    isAllowed = bitCount <= kMostSavedCells;
    CBREx (isAllowed, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outFlux.cursor.nextIndex = static_cast<size_t> (nextIndex);
    outFlux.burstSlot        = static_cast<int> (burstSlot);

    outFlux.burstBits.resize (bitCount);
    reader.ReadBytes (outFlux.burstBits.data(), bitCount);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CheckFluxState
//
//  An unfinished write must be for a flux track on the disk now attached.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Disk2NibbleEngine::CheckFluxState (const SavedFlux & flux) const
{
    HRESULT   hr          = S_OK;
    bool      isBurstFlux = false;



    BAIL_OUT_IF (!flux.burstActive, S_OK);

    CBREx (m_disk, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    isBurstFlux = (m_disk->GetTrackKind (flux.burstSlot) == TrackKind::Flux);
    CBREx (isBurstFlux, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsOnFluxTrack
//
//  Over a flux track, whether the saved revolution is that track's and the
//  cursor is within its bytes.
//
////////////////////////////////////////////////////////////////////////////////

bool Disk2NibbleEngine::IsOnFluxTrack (const SavedFlux & flux, int slot) const
{
    bool      isFluxSlot = (m_disk != nullptr) && (slot >= 0) && (m_disk->GetTrackKind (slot) == TrackKind::Flux);
    bool      isOnTrack  = true;
    uint64_t  revUnits   = 0;
    size_t    fluxBytes  = 0;



    if (isFluxSlot)
    {
        revUnits  = m_disk->GetFluxTrack (slot).GetRevolutionTicks() * kFluxUnitsPerTick;
        fluxBytes = m_disk->GetFluxTrack (slot).GetBytes().size();
        isOnTrack = flux.revUnits == revUnits && flux.cursor.nextIndex <= fluxBytes;
    }

    return isOnTrack;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyFluxState
//
//  Commits checked flux fields. The slot under the head is looked up again
//  for the loaded head position and the disk as now loaded, and the disk is
//  told whether this drive holds a write for it.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleEngine::ApplyFluxState (SavedFlux & flux, bool isSlotBeside)
{
    m_fluxNow        = flux.now;
    m_fluxDue        = flux.due;
    m_fluxLastPulse  = flux.lastPulse;
    m_fluxRevUnits   = flux.revUnits;
    m_fluxCursor     = flux.cursor;
    m_fluxPulseClock = flux.pulseClock;
    m_fluxPulseCount = flux.pulseCount;
    m_burstActive    = flux.burstActive;
    m_burstSlot      = flux.burstSlot;
    m_burstStart     = flux.burstStart;

    m_burstBits.swap (flux.burstBits);

    FindSlot (isSlotBeside);

    if (m_disk != nullptr)
    {
        m_disk->SetPendingWriteOwner (IsWriteOpen() ? this : nullptr);
    }
}

