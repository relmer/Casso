#pragma once

#include "Pch.h"

#include "Core/IMachineState.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/FluxTrack.h"


class DriveFaultModel;





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2NibbleEngine
//
//  Faithful port of the Disk II Logic State Sequencer (LSS) -- the P6
//  state machine inside the controller that turns the raw magnetic flux
//  stream into the CPU-visible data register. Owns the per-drive stream
//  cursor, the 8-bit data latch, and the LSS state/clock. Head position,
//  motor state, drive selection, write protect, and Q6/Q7 latches are
//  owned by Disk2Controller and pushed in via setters.
//
//  The sequencer runs at 2 MHz (two LSS clocks per CPU cycle). Eight LSS
//  clocks make one bit cell, so the head advances one bit every four CPU
//  cycles -- the standard ~250 kbps Disk II data rate at 1.023 MHz. On a bit
//  track the read pulse is sampled once per bit cell, at LSS clock 4.
//
//  Every bit track plays at this cell, whatever optimal bit timing a WOZ
//  image's INFO gives. A track holds one revolution, so its bit count already
//  sets how fast a drive turning at 300 RPM passes its bits. Playing a track
//  faster than the controller's own cell also runs into a limit of the real
//  sequencer: the wait before a zero is shifted in is a fixed eight clocks,
//  so at 3.5 us a byte that ends in zeros finishes late but is still cleared
//  on time. Some bytes then stay in the data register for 12 or 13 clocks,
//  short of the 14 a seven-cycle polling loop needs, and the Disk II boot ROM
//  cannot read the disk.
//
//  A read can run slower than nominal: with a read lag of N cells, every Nth
//  cell read gets one extra sequencer clock, and flux time stops for that
//  clock. A real drive and the CPU have separate clocks, so they drift
//  against each other; the lag models that drift. Writes always use the
//  nominal cell. The engine's default lag is 0, nominal speed.
//  A negative lag of -N cells runs a bit track faster instead: every Nth
//  cell read is one clock short.
//
//  A flux track is played by time instead. Each transition reaches the
//  sequencer on the clock where its recorded time falls, so cells written
//  longer or shorter than nominal stay that way -- which is what copy
//  protection that times its reads is checking.
//
//  References:
//    - "Understanding the Apple IIe" (Sather), Fig 9.11 (DOS 3.3 / 16-
//      sector P6 Logic State Sequencer), Table 9.3 (LSS commands) and
//      Table 9.5 with p. 9-33 (how long a finished byte stays valid).
//    - WOZ disk image spec, incl. "Freaking Out Like a MC3470":
//        https://applesauce.codes/woz/
//    - Reference LSS stepping loop and P6 sequencer ROM adapted from
//      apple2js (MIT, (c) Will Scullin):
//        https://github.com/whscullin/apple2js
//        js/cards/disk2.ts (SEQUENCER_ROM_16)
//        js/cards/drivers/WozDiskDriver.ts (moveHead)
//      The sequencer ROM itself is factual hardware data (the physical
//      contents of the P6 PROM); the surrounding code is an independent
//      C++ implementation.
//
////////////////////////////////////////////////////////////////////////////////

class Disk2NibbleEngine : public IMachineState, public IPendingWriteOwner
{
public:
    static constexpr int   kCyclesPerBit = 4;
    static constexpr int   kMinTrack     = 0;
    static constexpr int   kMaxTrack     = 159;

    // Nominal bit length of an unformatted quarter-track. When the head
    // sits over a position the image holds no data for, the disk still
    // spins: the bit cursor advances over this many cells of "no flux"
    // (rawBit 0), which the head-window weak-bit model turns into the
    // ~30% random stream a real drive reads off blank surface.
    static constexpr size_t kUnformattedTrackBits = 51200;

    // The read amplifier's window: with no transition in this many cells it
    // has no signal to hold its gain on and turns noise into random bits. The
    // disk inspector marks the same stretches, so the two share the number.
    static constexpr int       kHeadWindowCells = 4;
    static constexpr uint32_t  kFakeBitSeed     = 0x2545F491u;

    Disk2NibbleEngine();
    ~Disk2NibbleEngine() override;

    void  SetDiskImage     (DiskImage * disk);
    void  SetMotorOn       (bool on);
    void  SetWriteMode     (bool q7);
    void  SetShiftLoadMode (bool q6);
    void  SetCurrentTrack  (int track);
    void  SetReadLagCells  (int cells);
    void  SetSplitTrack    (int track)                { m_splitTrack = track; }
    void  SetFaults        (DriveFaultModel * faults) { m_faults = faults; }
    void  Reset            ();

    //  Blocks the read pulses, for a drive whose circuit gates them: the
    //  Apple ///'s, after its disk is changed.
    void  SetReadBlocked   (bool isBlocked);

    //  Whether a disk going in or out covers the write protect sensor.
    void  SetSensorCovered (bool isCovered) { m_isSensorCovered = isCovered; }
    bool  IsSensorCovered  () const { return m_isSensorCovered; }

    bool    IsMotorOn       () const { return m_motorOn; }
    bool    IsWriteMode     () const { return m_writeMode; }
    bool    IsWriting       () const;
    int     GetCurrentTrack () const { return m_currentTrack; }
    size_t  GetBitPosition  () const { return m_bitPos; }
    int     GetReadLagCells () const { return m_readLagCells; }

    // Lifetime nibble I/O counters, read on the CPU thread by the drive
    // status publisher. The read counter increments once per assembled
    // nibble (LSS "byte ready" rising edge); the write counter increments on
    // each CPU latch write while in write mode.
    uint64_t  GetReadNibbles  () const { return m_readNibbles; }
    uint64_t  GetWriteNibbles () const { return m_writeNibbles; }

    // Diagnostic / test peek at the current data latch contents. ReadLatch
    // is itself a pure sample (no side effect), so this is identical to
    // ReadLatch but const and counter-free.
    uint8_t    PeekReadLatch() const { return m_readLatch; }

    // The latch after cpuCycles more cycles of reading, worked out on a copy
    // of the engine, so the drive itself does not move: the debugger's peek.
    // Only for a drive that is not writing.
    uint8_t    PeekLatchAfter (uint32_t cpuCycles) const;

    // A copy for peeks, with no write open, so nothing it does is written to
    // the image; and the copy run on by cpuCycles more cycles of reading. A copy
    // run on twice is where one run on by the sum is. Only for a drive that
    // is not writing.
    Disk2NibbleEngine  MakePeekCopy    () const;
    void               AdvancePeekCopy (uint32_t cpuCycles);

    // Moves a peek copy's head on by up to cpuCycles without running the
    // sequencer, and returns the cycles it moved. The sequencer's state is
    // then stale, so the copy must be run on before its latch is read.
    uint64_t           SkipPeekCopy    (uint64_t cpuCycles);

    // Whether the drive is where `other` is, in everything a run on from
    // there reads: its disk, track, motor and modes, the bit under the head,
    // the sequencer and its latch, and the weak-bit generator.
    bool               IsSameReadState (const Disk2NibbleEngine & other) const;

    // The next `count` nibbles the latch will assemble, read on a copy of the
    // engine, so the drive and its latch do not move; isRandom is set when
    // any bit came from the rule for long runs without a transition. Fewer
    // come back when the disk does not turn. Only for a drive not writing.
    void       PeekNibbles (int count, std::vector<Byte> & outNibbles, bool & outIsRandom) const;

    void     Tick       (uint32_t cpuCycles);
    uint8_t  ReadLatch  ();
    void     WriteLatch (uint8_t value);

    // One bit cell for an IWM, which has a shift register in place of the
    // sequencer: returns 1 when the read head finds a transition in the
    // cell, and with `isWriting` writes `bit` to it instead. A flux track
    // moves on by the cell's eight sequencer clocks.
    uint8_t    StepCell        (bool isWriting, uint8_t bit);
    void       CountReadNibble () { m_readNibbles++; }

    // Passive-watcher hook: returns true exactly once per fully-
    // assembled MSB-set nibble. ReadLatch is a pure sample with no
    // consume side effect (the CPU polls $C0EC in a tight BPL loop
    // and sees the same byte many times); feeding every sampled
    // ReadLatch return into the Disk2AddressMarkWatcher fills the
    // watcher with garbage repeats and partial-assembly bytes, and
    // its state machines never match a real D5 AA 96 prologue.
    // ConsumeFreshNibble is the side-channel the controller uses
    // to feed the watcher exactly one nibble per LSS assembly
    // rising edge -- byte-identical to the real "byte ready"
    // signal. Does NOT affect ReadLatch's CPU-visible value.
    bool       ConsumeFreshNibble (uint8_t & outNibble);

    // IMachineState: head position, motor and Q6/Q7 as last pushed in, the bit
    // cursor, the sequencer registers, the head window, the weak-bit generator,
    // the nibble counters, the flux timeline, any write held for a flux
    // track, the cells read since the last read lag clock, the stretch a
    // write has covered so far, for the trim as it ends, and the direction of
    // the last step, for what an erased track reads. The read lag itself
    // is wiring. The disk pointer is wiring and is not saved, so the media must
    // be loaded before this, which checks the bit cursor against the track
    // under the head.
    HRESULT    SaveState (StateWriter & writer) const override;
    HRESULT    LoadState (StateReader & reader) override;

    static constexpr uint32_t  kStateTag           = IMachineState::MakeTag ('D', '2', 'E', 'N');
    static constexpr uint16_t  kStateVersion       = 7;
    static constexpr uint16_t  kLagStateVersion    = 4;   // the first with the read lag's cell count
    static constexpr uint16_t  kTrimStateVersion   = 5;   // the first with the stretch a write covered
    static constexpr uint16_t  kStepStateVersion   = 6;   // the first with the direction of the last step
    static constexpr uint16_t  kUnitStateVersion   = 7;   // the first with a flux write's start in 1/45-tick units
    static constexpr uint16_t  kOldestStateVersion = 2;   // version 1 was never released

    // Puts the changes of the open write in the image, if there is one: the
    // cells written to a flux track are spliced into it, and the tracks beside
    // the write are trimmed. DiskImage calls the first before a save, and the
    // second, which also ends the write, before an eject or a reload.
    void       CommitPendingWrite() override;
    void       EndPendingWrite   () override;

    // Diagnostic / test peek at the flux timeline, in 1/45-tick units.
    uint64_t  GetFluxTime           () const { return m_fluxNow; }
    uint64_t  GetLastFluxPulseClock () const { return m_fluxPulseClock; }
    uint64_t  GetFluxPulseCount     () const { return m_fluxPulseCount; }
    bool      IsOnFluxTrack         () const { return m_isFluxSlot; }
    int       GetSlot               () const { return m_slot; }
    double    GetAngle              () const;
    size_t    GetCurrentTrackBits   () const;

    // Flux time is kept in exact units of 1/45 of a 125 ns tick. The master
    // clock is 14.31818 MHz = 315/22 MHz, the CPU runs at 1/14 of it (45/44
    // MHz) and the sequencer at twice the CPU (45/22 MHz). An 8 MHz flux tick
    // is therefore 8 / (45/22) = 176/45 of a sequencer clock, and a bit cell of
    // eight clocks is 1408/45 = 31.29 ticks. Integer units keep that exact, so
    // a disk spinning for hours never drifts.
    static constexpr uint64_t  kFluxUnitsPerTick     = 45;
    static constexpr uint64_t  kFluxUnitsPerLssClock = 176;
    static constexpr uint64_t  kFluxUnitsPerCell     = 1408;

private:
    // Logic State Sequencer clocking. The P6 sequencer runs at 2 MHz --
    // two LSS clocks per 1.023 MHz CPU cycle. Eight LSS clocks make one
    // bit cell, so the head advances one bit every four CPU cycles. The
    // read pulse is sampled once per bit cell, at clock 4.

    // Data-latch MSB ("byte ready" / QA, 74LS323 QH). Doubles as the read
    // "byte ready" signal and the write shift register's serial output.
    static constexpr uint8_t    kLatchMsbMask  = 0x80;

    // The clock within each eight-clock cell where a bit track's pulse is
    // sampled and a written bit is committed.
    static constexpr int        kLssReadClock  = 4;

    // The extra clock a read lag inserts after a cell's last clock.
    static constexpr int        kLssLagClock   = 8;

    // Sequencer ROM index bit positions (see "Understanding the Apple IIe"
    // Fig 9.11 column ordering): pulse-absent, latch MSB, Q6, Q7, then the
    // 4-bit current state shifted into the high nibble.

    // P6 sequencer command opcodes (low nibble of each ROM entry). See
    // UtA2e Table 9.3 "Logic State Sequencer Commands".
    static constexpr uint8_t  kLssCmdClr        = 0x0;   // latch <- 0
    static constexpr uint8_t  kLssCmdNop        = 0x8;   // hold
    static constexpr uint8_t  kLssCmdShiftZero  = 0x9;   // latch <- latch << 1
    static constexpr uint8_t  kLssCmdShiftRight = 0xA;   // latch >>= 1 (WP -> 0xFF)
    static constexpr uint8_t  kLssCmdLoad       = 0xB;   // latch <- bus
    static constexpr uint8_t  kLssCmdShiftOne   = 0xD;   // latch <- (latch << 1) | 1


    // DOS 3.3 / 16-sector P6 Logic State Sequencer ROM. 16 states (rows) x
    // 16 input combinations (columns). Column index = Q7<<3 | Q6<<2 |
    // QA<<1 | (pulse ? 0 : 1). High nibble of each entry is the next
    // state; low nibble is the command opcode above.
    //
    // Source: "Understanding the Apple IIe" (Sather) Fig 9.11; identical
    // bytes published in apple2js (MIT, (c) Will Scullin), js/cards/
    // disk2.ts SEQUENCER_ROM_16. The ROM contents are factual hardware
    // data (the physical P6 PROM image).
    static constexpr uint8_t   kSequencerRom16[256] =
    {
        //                Q7 L (Read)                                     Q7 H (Write)
        //    Q6 L (Shift)            Q6 H (Load)             Q6 L (Shift)             Q6 H (Load)
        //  QA L        QA H        QA L        QA H        QA L        QA H        QA L        QA H
        0x18, 0x18, 0x18, 0x18, 0x0A, 0x0A, 0x0A, 0x0A, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, // 0
        0x2D, 0x2D, 0x38, 0x38, 0x0A, 0x0A, 0x0A, 0x0A, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, // 1
        0xD8, 0x38, 0x08, 0x28, 0x0A, 0x0A, 0x0A, 0x0A, 0x39, 0x39, 0x39, 0x39, 0x3B, 0x3B, 0x3B, 0x3B, // 2
        0xD8, 0x48, 0x48, 0x48, 0x0A, 0x0A, 0x0A, 0x0A, 0x48, 0x48, 0x48, 0x48, 0x48, 0x48, 0x48, 0x48, // 3
        0xD8, 0x58, 0xD8, 0x58, 0x0A, 0x0A, 0x0A, 0x0A, 0x58, 0x58, 0x58, 0x58, 0x58, 0x58, 0x58, 0x58, // 4
        0xD8, 0x68, 0xD8, 0x68, 0x0A, 0x0A, 0x0A, 0x0A, 0x68, 0x68, 0x68, 0x68, 0x68, 0x68, 0x68, 0x68, // 5
        0xD8, 0x78, 0xD8, 0x78, 0x0A, 0x0A, 0x0A, 0x0A, 0x78, 0x78, 0x78, 0x78, 0x78, 0x78, 0x78, 0x78, // 6
        0xD8, 0x88, 0xD8, 0x88, 0x0A, 0x0A, 0x0A, 0x0A, 0x08, 0x08, 0x88, 0x88, 0x08, 0x08, 0x88, 0x88, // 7
        0xD8, 0x98, 0xD8, 0x98, 0x0A, 0x0A, 0x0A, 0x0A, 0x98, 0x98, 0x98, 0x98, 0x98, 0x98, 0x98, 0x98, // 8
        0xD8, 0x29, 0xD8, 0xA8, 0x0A, 0x0A, 0x0A, 0x0A, 0xA8, 0xA8, 0xA8, 0xA8, 0xA8, 0xA8, 0xA8, 0xA8, // 9
        0xCD, 0xBD, 0xD8, 0xB8, 0x0A, 0x0A, 0x0A, 0x0A, 0xB9, 0xB9, 0xB9, 0xB9, 0xBB, 0xBB, 0xBB, 0xBB, // A
        0xD9, 0x59, 0xD8, 0xC8, 0x0A, 0x0A, 0x0A, 0x0A, 0xC8, 0xC8, 0xC8, 0xC8, 0xC8, 0xC8, 0xC8, 0xC8, // B
        0xD9, 0xD9, 0xD8, 0xA0, 0x0A, 0x0A, 0x0A, 0x0A, 0xD8, 0xD8, 0xD8, 0xD8, 0xD8, 0xD8, 0xD8, 0xD8, // C
        0xD8, 0x08, 0xE8, 0xE8, 0x0A, 0x0A, 0x0A, 0x0A, 0xE8, 0xE8, 0xE8, 0xE8, 0xE8, 0xE8, 0xE8, 0xE8, // D
        0xFD, 0xFD, 0xF8, 0xF8, 0x0A, 0x0A, 0x0A, 0x0A, 0xF8, 0xF8, 0xF8, 0xF8, 0xF8, 0xF8, 0xF8, 0xF8, // E
        0xDD, 0x4D, 0xE0, 0xE0, 0x0A, 0x0A, 0x0A, 0x0A, 0x88, 0x88, 0x08, 0x08, 0x88, 0x88, 0x08, 0x08  // F
    };

    void     StepLss            ();

    //  StepLss's steps: the read pulse for this clock, the sequencer's
    //  command and next state, and the bit cell's write and head motion.
    uint8_t  SampleReadPulse    (bool readClock, bool hasTrack);
    void     RunSequencer       (uint8_t pulse);
    void     StepBitCell        (bool hasTrack);

    uint8_t  ApplyHeadWindow    (uint8_t inBit);
    uint8_t  NextFakeBit        ();
    void     ResolveSlot        ();
    void     FindSlot           (bool canReadBeside);
    void     RefreshSlot        ();
    void     PlaceHead          (double angle);
    void     SeekFlux           (double angle);
    uint8_t  StepFluxPulse      ();
    void     RecordFluxWriteBit (uint8_t bit);
    void     PrepareWrite       ();
    void     SwapSplitTrack     ();
    void     NoteWrittenCell    ();
    void     TrimNeighbors      ();
    void     EndTrim            ();
    void     SpliceWrite        ();
    bool     IsWriteOpen        () const { return m_burstActive || m_trimCells > 0; }
    void     SettleSlot         ();

    // The flux playback and held-write fields of a saved state, read and
    // checked before any of them is committed.
    struct SavedFlux
    {
        uint64_t           now            = 0;
        uint64_t           due            = 0;
        uint64_t           lastPulse      = 0;
        uint64_t           revUnits       = 0;
        FluxTrack::Cursor  cursor;
        uint64_t           pulseClock     = 0;
        uint64_t           pulseCount     = 0;
        bool               burstActive    = false;
        int                burstSlot      = -1;
        uint64_t           burstStart     = 0;
        vector<uint8_t>    burstBits;
    };

    void            WriteFluxState (StateWriter & writer) const;
    static HRESULT  ReadFluxState  (StateReader & reader, SavedFlux & outFlux);
    HRESULT         CheckFluxState (const SavedFlux & flux) const;
    bool            IsOnFluxTrack  (const SavedFlux & flux, int slot) const;
    void            ApplyFluxState (SavedFlux & flux, bool isSlotBeside);
protected:
    DiskImage *  m_disk          = nullptr;
    int          m_currentTrack  = 0;
    int          m_lastStep      = 0;        // 1 after a step up, -1 after a step down

    // A test's second track under a head halfway between two, read on
    // alternate revolutions; -1 for none (DriveFaultModel::GetReadTracks).
    int          m_splitTrack    = -1;
    bool         m_motorOn       = false;
    bool         m_writeMode     = false;
    bool         m_shiftLoadMode = false;
    size_t       m_bitPos        = 0;

    // Whether the write under way has its slot from the disk yet.
    bool         m_isWritePrepared = false;

    // The cells written since the write began, and the angle of the first,
    // for the trim of neighboring data when the write ends.
    size_t       m_trimCells       = 0;
    double       m_trimStart       = 0;

    // Logic State Sequencer registers. m_lssState is the 4-bit P6
    // sequencer state (high nibble of the ROM command); m_lssClock is
    // the 0..7 bit-cell clock; m_readLatch is the 8-bit data register
    // the CPU reads at $C0EC; m_bus is the value last written by the
    // CPU, loaded into the latch by the LSS LOAD command during writes.
    // m_lssState starts at 2 (UtA2e p.9-29) so the sequencer produces
    // correctly synced nibbles immediately rather than emitting a
    // spurious leading 1.
    uint8_t      m_lssState      = 2;
    int          m_lssClock      = 0;
    uint8_t      m_readLatch     = 0;
    uint8_t      m_bus           = 0;
    bool         m_latchIsFresh  = false;

    // Read lag: one extra clock every m_readLagCells cells read, 0 for none.
    // m_lagCellCount is the count of cells read since the last extra clock.
    int          m_readLagCells  = 0;
    int          m_lagCellCount  = 0;

    // Bit faults for tests of a drive test suite; null for none.
    DriveFaultModel  * m_faults  = nullptr;

    // The MC3470 read amplifier's window of the last 4 bit cells, and the
    // generator state for the fake bits read when all 4 are empty.
    // ApplyHeadWindow has the model.
    uint8_t      m_headWindow     = 0;
    uint32_t     m_fakeBitState   = kFakeBitSeed;

    // Lifetime nibble I/O counters (increment on CPU read of $C0EC
    // when MSB-set, and on CPU write of $C0ED in write mode). Surfaced
    // to the status-bar tooltip via the controller.
    uint64_t     m_readNibbles   = 0;
    uint64_t     m_writeNibbles  = 0;

    // The slot under the head, resolved when the head, the disk or the
    // disk's layout changes rather than on every sequencer clock.
    int          m_slot             = -1;
    bool         m_isSlotBeside     = false;    // m_slot is the next quarter track's (DiskImage::ResolveHeadSlot)
    bool         m_isFluxSlot       = false;
    bool         m_isReadBlocked    = false;
    bool         m_isSensorCovered  = false;
    uint64_t     m_layoutGeneration = UINT64_MAX;

    // Flux playback, in 1/45-tick units. m_fluxDue is when the next
    // transition reaches the head; m_fluxLastPulse is when the last real one
    // did, which is what the weak-bit window measures from.
    uint64_t           m_fluxNow       = 0;
    uint64_t           m_fluxDue       = UINT64_MAX;
    uint64_t           m_fluxLastPulse = 0;
    uint64_t           m_fluxRevUnits  = 0;
    FluxTrack::Cursor  m_fluxCursor;

    // The clock time of the last pulse handed to the sequencer, real or
    // weak, and how many there have been. Diagnostics only.
    uint64_t           m_fluxPulseClock = 0;
    uint64_t           m_fluxPulseCount = 0;

    // A write to a flux track. It is spliced into the track when it ends. The
    // start is in 1/45-tick units.
    bool               m_burstActive    = false;
    int                m_burstSlot      = -1;
    uint64_t           m_burstStart     = 0;
    vector<uint8_t>    m_burstBits;
};
