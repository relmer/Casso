#include "Pch.h"
#include "../EhmTestHelper.h"
#include "Core/MemoryBus.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "HResultAssert.h"

// Disk2Controller carries two DiskImage instances; per-test heap allocation
// keeps the C6262 stack-frame budget happy.
#pragma warning (disable: 6262)

using namespace Microsoft::VisualStudio::CppUnitTestFramework;


// Read by the file-scope helpers below as well as by the TEST_CLASS, so no
// single class owns them. `static` supplies the internal linkage the
// anonymous namespace was there for.
static constexpr Word   s_kSlot6Base           = 0xC0E0;
static constexpr Word   s_kPhase0Off           = 0xC0E0;
static constexpr Word   s_kPhase0On            = 0xC0E1;
static constexpr Word   s_kPhase1On            = 0xC0E3;
static constexpr Word   s_kPhase2On            = 0xC0E5;
static constexpr Word   s_kPhase3On            = 0xC0E7;
static constexpr Word   s_kMotorOff            = 0xC0E8;
static constexpr Word   s_kMotorOn             = 0xC0E9;
static constexpr Word   s_kDrive1              = 0xC0EA;
static constexpr Word   s_kDrive2              = 0xC0EB;
static constexpr Word   s_kQ6Off               = 0xC0EC;
static constexpr Word   s_kQ6On                = 0xC0ED;
static constexpr Word   s_kQ7Off               = 0xC0EE;
static constexpr Word   s_kQ7On                = 0xC0EF;
static constexpr int    s_kBitsPerNibble       = 8;
static constexpr size_t s_kSyntheticTrackBytes = 64;





////////////////////////////////////////////////////////////////////////////////
//
//  Helper: write an 8-bit MSB-first nibble into a packed bit-stream image.
//
////////////////////////////////////////////////////////////////////////////////

static void WriteNibbleToImage (DiskImage & img, int track, size_t & bitOffset, Byte nibble)
{
    int   i = 0;



    for (i = 7; i >= 0; i--)
    {
        Byte   b = static_cast<Byte> ((nibble >> i) & 1);

        img.WriteBit (track, bitOffset++, b);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Helper: spin up, enter LSS write mode (Q6=1, Q7=1), and write a byte
//  sequence through the controller's write path. Returns the bit cursor
//  captured immediately before the first nibble was deposited.
//
////////////////////////////////////////////////////////////////////////////////

static size_t WriteBytesThroughLss (Disk2Controller & disk, const Byte * data, int count)
{
    size_t   startBit = 0;
    int      i        = 0;
    int      b        = 0;



    disk.Read (s_kMotorOn);
    disk.Tick (Disk2CardSequencer::kMotorSpinupCycles);
    disk.Read (s_kQ6On);
    disk.Read (s_kQ7On);

    startBit = disk.GetDrive (0).GetEngine().GetBitPosition();

    for (i = 0; i < count; i++)
    {
        disk.Write (s_kQ7On, data[i]);

        for (b = 0; b < s_kBitsPerNibble; b++)
        {
            disk.Tick (Disk2NibbleEngine::kCyclesPerBit);
        }
    }

    return startBit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Helper: step the selected drive's head outward one half-track at a
//  time, energizing each next phase and releasing it as DOS RWTS does.
//  The head starts on an even quarter-track, so its cog phase is
//  (quarterTrack / 2) & 3.
//
////////////////////////////////////////////////////////////////////////////////

static void StepOutward (Disk2Controller & disk, int halfTracks)
{
    int    i       = 0;
    int    phase   = 0;
    Word   onAddr  = 0;
    Word   offAddr = 0;



    for (i = 0; i < halfTracks; i++)
    {
        phase   = ((disk.GetLines().GetQuarterTrack() / 2) + 1) & 3;
        onAddr  = static_cast<Word> (s_kSlot6Base + 1 + phase * 2);
        offAddr = static_cast<Word> (s_kSlot6Base + phase * 2);

        disk.Read (onAddr);
        disk.Read (offAddr);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2Tests
//
//  Phase 9 acceptance: $C0Ex soft-switch surface, phase magnets, motor,
//  drive select, Q6/Q7 LSS cross-product, write-protect, head-clamp, and
//  bit-stream LSS round-trip via the rewritten controller + engine.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Disk2Tests)
{
public:

    TEST_METHOD (Slot6_IORange_C0E0_to_C0EF)
    {
        unique_ptr<Disk2Controller>   disk = make_unique<Disk2Controller> (6);

        Assert::AreEqual (static_cast<Word> (0xC0E0), disk->GetStart());
        Assert::AreEqual (static_cast<Word> (0xC0EF), disk->GetEnd());
    }

    TEST_METHOD (PhaseMagnetsStepHeadCorrectly)
    {
        unique_ptr<Disk2Controller>   disk = make_unique<Disk2Controller> (6);

        disk->Read (s_kMotorOn);

        // Walking phase 0->1->2->3 advances one quarter-track per step.
        disk->Read (s_kPhase0On);
        disk->Read (s_kPhase0Off);
        disk->Read (s_kPhase1On);

        Assert::IsTrue (disk->GetLines().GetQuarterTrack() > 0,
            L"Phase magnet stepping must move the head");
    }

    ////////////////////////////////////////////////////////////////////////
    //  Stepper guard: a realistic single-phase-at-a-time DOS seek must
    //  advance exactly one half-track (2 quarter-tracks) per phase
    //  energize and leave the head on an EVEN quarter-track detent after
    //  every step.
    //
    //  Regression: the prior position-derived stepper could land the
    //  head on an ODD quarter-track between detents (e.g. qt25 for a
    //  track-6 seek) where narrow-band protected disks store no flux,
    //  serving unformatted noise and stalling the loader. The apple2js
    //  PHASE_DELTA model moves an even number of quarter-tracks per
    //  energize, so an odd resting position is unreachable.
    ////////////////////////////////////////////////////////////////////////

    TEST_METHOD (PhaseSeekAlwaysRestsOnEvenQuarterTrack)
    {
        unique_ptr<Disk2Controller>   disk = make_unique<Disk2Controller> (6);
        int                           step = 0;

        disk->Read (s_kMotorOn);

        // From the track-0 detent (phase 0 energized last) an outward
        // seek walks phases 1,2,3,0,1,2,3,0 -- eight half-steps == four
        // whole tracks.
        for (step = 0; step < 8; step++)
        {
            int   phase    = (step + 1) & 3;
            Word  onAddr   = static_cast<Word> (s_kSlot6Base + 1 + phase * 2);
            Word  offAddr  = static_cast<Word> (s_kSlot6Base + phase * 2);
            int   beforeQt = disk->GetLines().GetQuarterTrack();

            disk->Read (onAddr);
            disk->Read (offAddr);

            Assert::AreEqual (beforeQt + 2, disk->GetLines().GetQuarterTrack(),
                L"Each phase energize must advance exactly one half-track");
            Assert::AreEqual (0, disk->GetLines().GetQuarterTrack() & 1,
                L"Head must rest on an even quarter-track after every step");
        }

        Assert::AreEqual (16, disk->GetLines().GetQuarterTrack(),
            L"Eight half-steps must land the head at quarter-track 16 (track 4)");
    }

    TEST_METHOD (MotorOnOffViaC0E8C0E9)
    {
        unique_ptr<Disk2Controller>   disk = make_unique<Disk2Controller> (6);

        disk->Read (s_kMotorOn);
        Assert::IsTrue  (disk->GetLines().IsMotorOn(), L"$C0E9 must enable the motor");

        // $C0E8 starts the ~1 second motor-spindown timer (UTAIIe ch. 9
        // / AppleWin SPINNING_CYCLES). The motor stays on until the
        // timer expires; the controller advances the timer in Tick().
        // A sufficiently large Tick must drop the motor.
        disk->Read (s_kMotorOff);
        Assert::IsTrue (disk->GetLines().IsMotorOn(),
            L"$C0E8 must keep the motor spinning for the spindown window");

        disk->Tick (2'000'000);  // > 1M cycle spindown
        Assert::IsFalse (disk->GetLines().IsMotorOn(),
            L"$C0E8 must disable the motor after the spindown timer expires");
    }

    //  The disks are saved as the motor stops. A write at track 2.5 that ends
    //  there has erased the tracks beside it by then.
    TEST_METHOD (MotorStopDuringAHalfTrackWriteErasesTheTracksBesideBeforeTheSave)
    {
        constexpr int      kHalfSteps   = 5;
        constexpr int      kTracks[]    = { 2, 3 };
        constexpr uint32_t kWriteCycles = 256;
        constexpr uint32_t kPastSpin    = 2'000'000;

        unique_ptr<Disk2Controller>  disk  = make_unique<Disk2Controller> (6);
        DiskImage                  * image = disk->GetDrive (0).GetDisk();
        int                          saves = 0;
        int                          ones  = 0;

        for (int track : kTracks)
        {
            image->ResizeTrack (track, s_kSyntheticTrackBytes * s_kBitsPerNibble);
            std::ranges::fill  (image->GetTrackBitsForWrite (track), static_cast<Byte> (0xFF));
        }

        image->SetLoadedForTest (true, false);

        disk->GetSignals().SetMotorOffFlushCallback ([&]
        {
            saves++;

            for (int track : kTracks)
            {
                for (Byte value : image->GetTrackBits (track))
                {
                    ones += std::popcount (value);
                }
            }
        });

        disk->Read (s_kMotorOn);
        StepOutward (*disk, kHalfSteps);
        disk->Read (s_kQ7On);
        disk->Tick (kWriteCycles);
        disk->Read (s_kMotorOff);
        disk->Tick (kPastSpin);

        Assert::AreEqual (1, saves, L"the disks are saved once");
        Assert::AreEqual (2 * (512 - 64), ones, L"the 1 cells on tracks 2 and 3 at the save, less the 64 cells written");
    }

    //  The IWM status register's enable bit is set through the spin-down
    //  after $C0E8, and a mode written in it goes to the write buffer: the
    //  mode register takes a write only with the drive not enabled. The //c
    //  ROM waits for the bit to clear, and writes the mode until the status
    //  register returns it.
    TEST_METHOD (IwmStatusMotorFlagStaysOnThroughTheSpinDown)
    {
        constexpr uint32_t  kPastTheTimer = 1'300'000;

        unique_ptr<Disk2Controller>   disk = make_unique<Disk2Controller> (6);

        disk->SetIwmMode (true);
        disk->Read (s_kMotorOn);
        disk->Read (s_kQ6On);

        Assert::AreEqual<Byte> (0x20, disk->Read (s_kQ7Off) & 0x20, L"motor on: status bit 5 set");

        disk->Read  (s_kMotorOff);
        disk->Write (s_kQ7On, 0x1B);

        Assert::AreEqual<Byte> (0x20, disk->Read (s_kQ7Off) & 0x3F, L"in the spin-down: bit 5 set, the mode not written");
        Assert::IsTrue (disk->GetLines().IsMotorOn(), L"the disk turns through the spin-down");

        disk->Tick (kPastTheTimer);

        Assert::IsFalse (disk->GetLines().IsMotorOn(), L"and stops when the timer runs out");

        disk->Write (s_kQ7On, 0x1B);

        Assert::AreEqual<Byte> (0x1B, disk->Read (s_kQ7Off) & 0x3F, L"bit 5 clear, the mode written");
    }

    //  The //c writes the IWM mode register with the motor commanded off and
    //  Q6 and Q7 both high, and that write goes to the IWM, not to the disk.
    //  The disk is still spinning down, so the drive must not take the cells
    //  the data latch shifts out meanwhile. ProDOS does this after it reads a
    //  drive, which put zero bits on whichever disk was selected.
    TEST_METHOD (IwmModeWriteInTheSpinDownLeavesEitherDiskAlone)
    {
        for (int drive : { 0, 1 })
        {
            unique_ptr<Disk2Controller>   disk    = make_unique<Disk2Controller> (6);
            DiskImage                   * image   = disk->GetDrive (drive).GetDisk();
            size_t                        cleared = 0;
            size_t                        i       = 0;



            disk->SetIwmMode (true);
            FillTrackWithOnes (*image);

            disk->Read (drive == 0 ? s_kDrive1 : s_kDrive2);
            disk->Read (s_kMotorOn);
            disk->Tick (Disk2CardSequencer::kMotorSpinupCycles);
            disk->Read (s_kMotorOff);

            disk->Read  (s_kQ6On);
            disk->Write (s_kQ7On, 0x0F);
            disk->Tick  (Disk2NibbleEngine::kCyclesPerBit * s_kBitsPerNibble);
            disk->Read  (s_kQ7Off);

            for (i = 0; i < image->GetTrackBitCount (0); i++)
            {
                cleared += (image->ReadBit (0, i) == 0) ? 1 : 0;
            }

            Assert::AreEqual<size_t> (0, cleared, std::format (L"drive {}: no bit on the disk changed", drive + 1).c_str());
            Assert::IsFalse (image->IsTrackDirty (0), std::format (L"drive {}: the track has nothing to save", drive + 1).c_str());
        }
    }


    //  The //c's SmartPort firmware enables a UniDisk 3.5 with phases 1 and 3,
    //  turned on with drive 1 selected and its motor off. A drive that isn't
    //  enabled has no power to its stepper, so its head doesn't move, not even
    //  when the motor comes on with a phase already on.
    TEST_METHOD (IwmPhasesWithTheMotorOffLeaveTheHeadInPlace)
    {
        constexpr Word  kPhases[] = { s_kPhase1On, s_kPhase3On };
        constexpr int   kSteps    = 4;

        unique_ptr<Disk2Controller>   disk   = make_unique<Disk2Controller> (6);
        int                           before = 0;



        disk->SetIwmMode (true);
        disk->Read (s_kDrive1);
        disk->Read (s_kMotorOn);

        for (int step = 1; step <= kSteps; step++)
        {
            disk->Read ((Word) (s_kPhase0On + 2 * (step & 3)));
            disk->Read ((Word) (s_kPhase0Off + 2 * ((step - 1) & 3)));
        }

        disk->Read (s_kPhase0Off);
        before = disk->GetLines().GetQuarterTrack();
        Assert::AreEqual (2 * kSteps, before, L"with the motor on, each phase steps the head");

        disk->Read (s_kMotorOff);
        disk->Tick (2'000'000);
        Assert::IsFalse (disk->GetLines().IsMotorOn(), L"the motor is off");

        for (Word phase : kPhases)
        {
            disk->Read (phase);
        }

        Assert::AreEqual (before, disk->GetLines().GetQuarterTrack(), L"with the motor off, no phase steps the head");

        disk->Read (s_kMotorOn);
        Assert::AreEqual (before, disk->GetLines().GetQuarterTrack(), L"nor does a phase already on when the motor starts");

        disk->Read ((Word) (s_kPhase1On - 1));
        Assert::AreEqual (before - 2, disk->GetLines().GetQuarterTrack(), L"with the motor on, the phase left on pulls the head");
    }

    //  With the motor commanded on, the same switches are the //c's write of
    //  a data field, and the disk takes it.
    TEST_METHOD (IwmWriteWithTheMotorOnReachesTheDisk)
    {
        unique_ptr<Disk2Controller>   disk    = make_unique<Disk2Controller> (6);
        DiskImage                   * image   = disk->GetDrive (1).GetDisk();
        size_t                        cleared = 0;
        size_t                        i       = 0;



        disk->SetIwmMode (true);
        FillTrackWithOnes (*image);

        disk->Read (s_kDrive2);
        disk->Read (s_kMotorOn);
        disk->Tick (Disk2CardSequencer::kMotorSpinupCycles);

        disk->Read  (s_kQ6On);
        disk->Write (s_kQ7On, 0x00);
        disk->Tick  (Disk2NibbleEngine::kCyclesPerBit * s_kBitsPerNibble);
        disk->Read  (s_kQ7Off);

        for (i = 0; i < image->GetTrackBitCount (0); i++)
        {
            cleared += (image->ReadBit (0, i) == 0) ? 1 : 0;
        }

        Assert::IsTrue (cleared > 0, L"the zeros written reached the disk");
    }


    //  Between the switch to write mode and the switch back, on a Disk II card
    //  and on an IWM, and only for the selected drive.
    TEST_METHOD (IsWritingFollowsTheWriteModeOfTheSelectedDrive)
    {
        for (bool isIwm : { false, true })
        {
            unique_ptr<Disk2Controller>  disk = make_unique<Disk2Controller> (6);



            disk->SetIwmMode (isIwm);

            for (int drive = 0; drive < Disk2Controller::kDriveCount; drive++)
            {
                disk->GetDrive (drive).GetDisk()->LoadFromBytes (DiskFormat::Dsk, vector<Byte> (NibbleFormat::kImageByteSize, 0), "a.dsk");
            }

            disk->Read (s_kDrive2);
            disk->Read (s_kMotorOn);
            disk->Tick (Disk2CardSequencer::kMotorSpinupCycles);

            Assert::IsFalse (disk->IsWriting (1), L"a read");

            disk->Read  (s_kQ6On);
            disk->Write (s_kQ7On, 0xFF);

            Assert::IsTrue  (disk->IsWriting (1), L"before the first cell");
            Assert::IsFalse (disk->IsWriting (0), L"the other drive");

            disk->Tick (Disk2NibbleEngine::kCyclesPerBit * s_kBitsPerNibble);
            Assert::IsTrue (disk->IsWriting (1), L"in the cells");

            disk->Read (s_kQ7Off);
            disk->Tick (Disk2NibbleEngine::kCyclesPerBit * s_kBitsPerNibble);
            Assert::IsFalse (disk->IsWriting (1), L"after the write");

            disk->GetDrive (1).GetDisk()->SetUserWriteProtected (true);
            disk->Write (s_kQ7On, 0xFF);

            Assert::IsFalse (disk->IsWriting (1), L"a write-protected disk");
        }
    }


    //  In write mode the IWM's HANDSHAKE register, read with Q6 low, has bit 7
    //  clear while the CPU's byte waits in the write buffer and set a byte
    //  time later. Bit 6 is set until the shift register runs dry a byte time
    //  after that with no byte loaded. The //c ROM's SmartPort probe polls
    //  both at power-on with drive 2 selected.
    TEST_METHOD (IwmHandshakeReportsTheWriteBufferReadyThenAnUnderrun)
    {
        unique_ptr<Disk2Controller>   disk = make_unique<Disk2Controller> (6);



        disk->SetIwmMode (true);
        disk->Read (s_kDrive2);
        disk->Read (s_kMotorOn);
        disk->Tick (Disk2CardSequencer::kMotorSpinupCycles);

        disk->Read  (s_kQ6On);
        disk->Write (s_kQ7On, 0xFF);

        Assert::AreEqual<Byte> (0x7F, disk->Read (s_kQ6Off), L"just after the load: buffer full, no underrun");

        disk->Tick (Disk2NibbleEngine::kCyclesPerBit * s_kBitsPerNibble);

        Assert::AreEqual<Byte> (0xFF, disk->Read (s_kQ6Off), L"a byte time later: buffer ready");

        disk->Tick (Disk2NibbleEngine::kCyclesPerBit * s_kBitsPerNibble);

        Assert::AreEqual<Byte> (0xBF, disk->Read (s_kQ6Off), L"another byte time with no load: an underrun");
    }


    static void FillTrackWithOnes (DiskImage & image)
    {
        size_t  i = 0;



        image.ResizeTrack (0, s_kSyntheticTrackBytes * s_kBitsPerNibble);

        for (i = 0; i < image.GetTrackBitCount (0); i++)
        {
            image.WriteBit (0, i, 1);
        }

        image.ClearDirty();
    }

    TEST_METHOD (DriveSelectViaC0EAC0EB)
    {
        unique_ptr<Disk2Controller>   disk = make_unique<Disk2Controller> (6);

        disk->Read (s_kDrive2);
        Assert::AreEqual (1, disk->GetLines().GetActiveDrive(), L"$C0EB selects drive 2");

        disk->Read (s_kDrive1);
        Assert::AreEqual (0, disk->GetLines().GetActiveDrive(), L"$C0EA selects drive 1");
    }

    ////////////////////////////////////////////////////////////////////////
    //  Each Disk II drive has its own stepper and head. Phase changes move
    //  only the selected drive, and selecting a drive restores that
    //  drive's own position rather than the other drive's.
    ////////////////////////////////////////////////////////////////////////

    TEST_METHOD (DriveSelectKeepsEachDrivesHeadPosition)
    {
        constexpr int   kTrack20QuarterTrack = 80;
        constexpr int   kTrack5QuarterTrack  = 20;
        constexpr int   kTrack20HalfTracks   = 40;
        constexpr int   kTrack5HalfTracks    = 10;
        constexpr int   kTrack20             = 20;
        constexpr int   kTrack5              = 5;

        unique_ptr<Disk2Controller>   disk = make_unique<Disk2Controller> (6);



        disk->Read (s_kMotorOn);
        disk->Read (s_kDrive1);
        StepOutward (*disk, kTrack20HalfTracks);
        Assert::AreEqual (kTrack20, disk->GetLines().GetCurrentTrack(),
            L"Drive 1 must seek to track 20");

        disk->Read (s_kDrive2);
        Assert::AreEqual (0, disk->GetLines().GetQuarterTrack(),
            L"Selecting drive 2 must not move its head to drive 1's track");

        StepOutward (*disk, kTrack5HalfTracks);
        Assert::AreEqual (kTrack5, disk->GetLines().GetCurrentTrack(),
            L"Drive 2 must seek to track 5");

        disk->Read (s_kDrive1);
        Assert::AreEqual (kTrack20, disk->GetLines().GetCurrentTrack(),
            L"Drive 1's head must still be on track 20 after drive 2 seeks");
        Assert::AreEqual (kTrack20QuarterTrack, disk->GetDrive (0).GetEngine().GetCurrentTrack(),
            L"Drive 1's engine must read from track 20");
        Assert::AreEqual (kTrack5QuarterTrack, disk->GetDrive (1).GetEngine().GetCurrentTrack(),
            L"Drive 2's engine must stay on track 5 while drive 1 is selected");

        StepOutward (*disk, 1);
        disk->Read (s_kDrive2);
        Assert::AreEqual (kTrack5QuarterTrack, disk->GetLines().GetQuarterTrack(),
            L"A step on drive 1 must not move drive 2's head");
    }

    TEST_METHOD (Q7ClearQ6ClearReadsNibble)
    {
        unique_ptr<Disk2Controller>  disk = make_unique<Disk2Controller> (6);
        Byte                         v    = 0;

        disk->Read (s_kQ7Off);
        disk->Read (s_kQ6Off);

        v = disk->Read (s_kQ6Off);

        Assert::AreEqual (static_cast<Byte> (0), v,
            L"Q7=Q6=0 with no disk: read latch returns 0");
    }

    TEST_METHOD (Q7ClearQ6SetReadsWriteProtect)
    {
        unique_ptr<Disk2Controller>  disk = make_unique<Disk2Controller> (6);
        Byte                         v    = 0;

        disk->GetDrive (0).GetDisk()->SetWriteProtected (true);

        disk->Read (s_kQ7Off);
        v = disk->Read (s_kQ6On);

        Assert::AreEqual (static_cast<Byte> (0x80), v,
            L"Q7=0,Q6=1 with WP disk: bit 7 set");
    }

    TEST_METHOD (Q7SetQ6ClearShiftLoad)
    {
        unique_ptr<Disk2Controller>   disk = make_unique<Disk2Controller> (6);

        disk->Read (s_kQ7On);
        disk->Read (s_kQ6Off);

        Assert::IsTrue  (disk->GetLines().IsQ7(), L"$C0EF sets Q7");
        Assert::IsFalse (disk->GetLines().IsQ6(), L"$C0EC clears Q6");
    }

    TEST_METHOD (Q7SetQ6SetWritesNibble)
    {
        unique_ptr<Disk2Controller>    disk      = make_unique<Disk2Controller> (6);
        size_t                         bitOffset = 0;

        // Provide a writable track so the engine has somewhere to push bits.
        disk->GetDrive (0).GetDisk()->ResizeTrack (0, s_kSyntheticTrackBytes * s_kBitsPerNibble);

        disk->Read  (s_kMotorOn);
        disk->Read  (s_kQ6On);
        disk->Read  (s_kQ7On);

        disk->Write (s_kQ7On, 0xFF);
        disk->Tick (Disk2NibbleEngine::kCyclesPerBit * s_kBitsPerNibble);

        Assert::IsTrue (disk->GetLines().IsQ7() && disk->GetLines().IsQ6(),
            L"Q7=Q6=1 must be set after $C0ED + $C0EF");

        UNREFERENCED_PARAMETER (bitOffset);
    }

    TEST_METHOD (NibbleStreamAdvancesAtCorrectBitTime)
    {
        unique_ptr<Disk2Controller>  disk      = make_unique<Disk2Controller> (6);
        size_t                       posBefore = 0;
        size_t                       posAfter  = 0;

        disk->GetDrive (0).GetDisk()->ResizeTrack (0, 64);

        disk->Read (s_kMotorOn);
        disk->Read (s_kQ7Off);
        disk->Read (s_kQ6Off);

        posBefore = disk->GetDrive (0).GetEngine().GetBitPosition();

        disk->Tick (Disk2NibbleEngine::kCyclesPerBit * 4);

        posAfter = disk->GetDrive (0).GetEngine().GetBitPosition();

        Assert::AreEqual (size_t (4), posAfter - posBefore,
            L"4 bits should advance per 16 CPU cycles (4 cycles/bit)");
    }

    TEST_METHOD (RotationalPosition_TwoReadsSeparatedByCyclesSeeAdvanceBits)
    {
        unique_ptr<Disk2Controller>   disk       = make_unique<Disk2Controller> (6);
        size_t                        posFirst   = 0;
        size_t                        posSecond  = 0;
        size_t                        advanced   = 0;
        constexpr uint32_t            kGap       = 1000;
        constexpr size_t              kExpect    = kGap / Disk2NibbleEngine::kCyclesPerBit;
        constexpr size_t              kTrackBits = 8192;



        // The test counts exact cycles at the nominal cell.
        disk->SetDriveLag (false);
        disk->GetDrive (0).GetDisk()->ResizeTrack (0, kTrackBits);

        disk->Read (s_kMotorOn);
        disk->Read (s_kQ7Off);
        disk->Read (s_kQ6Off);

        // Drain the spin-up window so the bit cursor is the only
        // thing advancing under us.
        disk->Tick (Disk2CardSequencer::kMotorSpinupCycles);

        disk->Read (s_kQ6Off);
        posFirst  = disk->GetDrive (0).GetEngine().GetBitPosition();

        disk->Tick (kGap);

        disk->Read (s_kQ6Off);
        posSecond = disk->GetDrive (0).GetEngine().GetBitPosition();

        advanced  = (posSecond + kTrackBits - posFirst) % kTrackBits;

        Assert::AreEqual (kExpect, advanced,
            L"Two reads N cycles apart must see N / kCyclesPerBit bits advance");
    }

    TEST_METHOD (DriveLag_ReadsTurnSlowerByDefault)
    {
        unique_ptr<Disk2Controller>   disk       = make_unique<Disk2Controller> (6);
        size_t                        posFirst   = 0;
        size_t                        advanced   = 0;
        constexpr uint32_t            kGap       = 6200;
        constexpr size_t              kNominal   = kGap / Disk2NibbleEngine::kCyclesPerBit;
        constexpr size_t              kTrackBits = 8192;



        disk->GetDrive (0).GetDisk()->ResizeTrack (0, kTrackBits);

        Assert::IsTrue (disk->IsDriveLagOn(), L"A controller's drives must lag by default");

        disk->Read (s_kMotorOn);
        disk->Read (s_kQ7Off);
        disk->Read (s_kQ6Off);
        disk->Tick (Disk2CardSequencer::kMotorSpinupCycles);

        posFirst = disk->GetDrive (0).GetEngine().GetBitPosition();
        disk->Tick (kGap);
        advanced = (disk->GetDrive (0).GetEngine().GetBitPosition() + kTrackBits - posFirst) % kTrackBits;

        // About 0.2% of 1,550 cells.
        Assert::IsTrue (advanced < kNominal && advanced + 5 > kNominal,
            L"A read through the controller must turn about 0.2% slow");
    }

    TEST_METHOD (DriveLag_OffReadsAtTheNominalCell)
    {
        unique_ptr<Disk2Controller>   disk       = make_unique<Disk2Controller> (6);
        size_t                        posFirst   = 0;
        size_t                        advanced   = 0;
        constexpr uint32_t            kGap       = 6200;
        constexpr size_t              kNominal   = kGap / Disk2NibbleEngine::kCyclesPerBit;
        constexpr size_t              kTrackBits = 8192;



        disk->GetDrive (0).GetDisk()->ResizeTrack (0, kTrackBits);
        disk->SetDriveLag (false);

        disk->Read (s_kMotorOn);
        disk->Read (s_kQ7Off);
        disk->Read (s_kQ6Off);
        disk->Tick (Disk2CardSequencer::kMotorSpinupCycles);

        posFirst = disk->GetDrive (0).GetEngine().GetBitPosition();
        disk->Tick (kGap);
        advanced = (disk->GetDrive (0).GetEngine().GetBitPosition() + kTrackBits - posFirst) % kTrackBits;

        Assert::AreEqual (kNominal, advanced, L"With the lag off a read must use the nominal cell");
        Assert::AreEqual (0, disk->GetDrive (1).GetEngine().GetReadLagCells(), L"SetDriveLag must set both drives");
    }

    TEST_METHOD (DriveLag_IwmCellIsLongerOnlyWhileReading)
    {
        unique_ptr<Disk2Controller>   disk     = make_unique<Disk2Controller> (6);
        uint32_t                      readNs   = 0;
        uint32_t                      writeNs  = 0;
        uint32_t                      offNs    = 0;



        disk->SetIwmMode (true);
        readNs = disk->GetIwmCellNs();

        disk->Read (s_kQ7On);
        writeNs = disk->GetIwmCellNs();

        disk->Read (s_kQ7Off);
        disk->SetDriveLag (false);
        offNs = disk->GetIwmCellNs();

        Assert::AreEqual (offNs, writeNs, L"An IWM write must use the nominal cell");
        Assert::IsTrue   (readNs > offNs, L"An IWM read must use a longer cell");
    }

    TEST_METHOD (WriteProtectedDiskRejectsWrite)
    {
        unique_ptr<Disk2Controller>   disk = make_unique<Disk2Controller> (6);

        disk->GetDrive (0).GetDisk()->ResizeTrack    (0, 8);
        disk->GetDrive (0).GetDisk()->SetWriteProtected (true);
        disk->GetDrive (0).GetDisk()->WriteBit       (0, 0, 1);

        Assert::AreEqual (static_cast<uint8_t> (0), disk->GetDrive (0).GetDisk()->ReadBit (0, 0),
            L"Write-protected disk must ignore WriteBit");
    }

    TEST_METHOD (HeadStepWrapsAtTrackBoundaries)
    {
        unique_ptr<Disk2Controller>    disk = make_unique<Disk2Controller> (6);
        int                            i    = 0;

        disk->Read (s_kMotorOn);

        // Walk the head forward; it stops at the outer stop, quarter-track 158.
        for (i = 0; i < 300; i++)
        {
            int    p   = i & 3;
            Word   on  = static_cast<Word> (s_kSlot6Base + 1 + p * 2);
            Word   off = static_cast<Word> (s_kSlot6Base     + p * 2);

            disk->Read (on);
            disk->Read (off);
        }

        Assert::AreEqual (Disk2Drive::kMaxQuarterTrack, disk->GetLines().GetQuarterTrack(),
            L"Quarter-track must clamp to kMaxQuarterTrack");
        Assert::AreEqual (0, disk->GetLines().GetQuarterTrack() & 1,
            L"and the stop is a half-track detent");
    }


    //  The head steps out to track 39, the outermost track of the quarter-
    //  track map, and reads it.
    TEST_METHOD (HeadReachesTrack39AndReadsIt)
    {
        constexpr int   kTrack39             = 39;
        constexpr int   kTrack39QuarterTrack = 156;
        constexpr int   kTrack39HalfTracks   = 78;

        unique_ptr<Disk2Controller>    disk  = make_unique<Disk2Controller> (6);
        DiskImage *                    img   = disk->GetDrive (0).GetDisk();
        size_t                         off   = 0;
        Byte                           value = 0;
        int                            i     = 0;



        // The test counts exact cycles at the nominal cell.
        disk->SetDriveLag (false);
        img->EnsureTrackSlots (kTrack39 + 1);

        for (i = 0; i < 4; i++)
        {
            img->SetQuarterTrackSlot (kTrack39QuarterTrack + i, kTrack39);
        }

        img->ResizeTrack (kTrack39, s_kSyntheticTrackBytes * s_kBitsPerNibble);

        disk->Read (s_kMotorOn);
        StepOutward (*disk, kTrack39HalfTracks);

        Assert::AreEqual (kTrack39QuarterTrack, disk->GetLines().GetQuarterTrack(), L"the head is on track 39");
        Assert::AreEqual (kTrack39QuarterTrack, disk->GetDrive (0).GetEngine().GetCurrentTrack(), L"and the engine reads there");
        Assert::AreEqual (kTrack39, img->ResolveQuarterTrack (kTrack39QuarterTrack), L"from track 39's slot");

        disk->Read (s_kQ7Off);
        disk->Read (s_kQ6Off);
        disk->Tick (Disk2CardSequencer::kMotorSpinupCycles);

        off = disk->GetDrive (0).GetEngine().GetBitPosition();
        WriteNibbleToImage (*img, kTrack39, off, 0xD5);
        WriteNibbleToImage (*img, kTrack39, off, 0xAA);
        WriteNibbleToImage (*img, kTrack39, off, 0x96);

        for (i = 0; i < 9; i++)
        {
            disk->Tick (Disk2NibbleEngine::kCyclesPerBit);
        }

        value = disk->Read (s_kQ6Off);

        Assert::AreEqual (static_cast<Byte> (0xD5), value, L"the LSS reads track 39's first nibble");
    }


    //  The outer stop is the last half-track detent the quarter-track map
    //  has, so a step back in from it lands on a detent too.
    TEST_METHOD (HeadRestsOnAnEvenDetentAtTheOuterStop)
    {
        constexpr int   kStepsPastTheStop = 300;

        unique_ptr<Disk2Controller>    disk  = make_unique<Disk2Controller> (6);
        int                            phase = 0;



        disk->Read (s_kMotorOn);
        StepOutward (*disk, kStepsPastTheStop);

        Assert::AreEqual (DiskImage::kQuarterTrackCount - 2, disk->GetLines().GetQuarterTrack(), L"the head rests at the outer stop");
        Assert::AreEqual (0, disk->GetLines().GetQuarterTrack() & 1, L"on a detent");

        phase = ((disk->GetLines().GetQuarterTrack() / 2) - 1) & 3;
        disk->Read (static_cast<Word> (s_kSlot6Base + 1 + phase * 2));
        disk->Read (static_cast<Word> (s_kSlot6Base + phase * 2));

        Assert::AreEqual (DiskImage::kQuarterTrackCount - 4, disk->GetLines().GetQuarterTrack(), L"and one half-step in lands on the next detent");
    }

    TEST_METHOD (LSS_ReadsKnownNibblePattern)
    {
        unique_ptr<Disk2Controller>    disk  = make_unique<Disk2Controller> (6);
        DiskImage *                    img   = disk->GetDrive (0).GetDisk();
        size_t                         off   = 0;
        Byte                           value = 0;
        int                            i     = 0;

        // The test counts exact cycles at the nominal cell.
        disk->SetDriveLag (false);
        img->ResizeTrack (0, s_kSyntheticTrackBytes * s_kBitsPerNibble);

        disk->Read (s_kMotorOn);
        disk->Read (s_kQ7Off);
        disk->Read (s_kQ6Off);

        // Issue #67: drain the motor spin-up window before laying down
        // the test nibbles. The bit cursor advances during spin-up, so
        // we write the pattern at wherever the engine ends up so the LSS
        // sees the MSB-set nibble on the very next bit cells.
        disk->Tick (Disk2CardSequencer::kMotorSpinupCycles);

        off = disk->GetDrive (0).GetEngine().GetBitPosition();
        WriteNibbleToImage (*img, 0, off, 0xD5);
        WriteNibbleToImage (*img, 0, off, 0xAA);
        WriteNibbleToImage (*img, 0, off, 0x96);

        // Pump 8 bits per nibble × 3 nibbles, plus one extra cell to
        // drain the MC3470 head-amplifier's one-cell pipeline delay.
        // The latch reports the first nibble whose MSB is set: 0xD5.
        for (i = 0; i < 9; i++)
        {
            disk->Tick (Disk2NibbleEngine::kCyclesPerBit);
        }

        value = disk->Read (s_kQ6Off);

        Assert::AreEqual (static_cast<Byte> (0xD5), value,
            L"LSS must reassemble the first MSB-set nibble in the stream");
    }

    TEST_METHOD (LSS_WritesPatternRoundTrip)
    {
        unique_ptr<Disk2Controller>    disk = make_unique<Disk2Controller> (6);
        DiskImage *                    img  = disk->GetDrive (0).GetDisk();
        int                            i    = 0;

        img->ResizeTrack (0, s_kSyntheticTrackBytes * s_kBitsPerNibble);

        disk->Read  (s_kMotorOn);
        disk->Read  (s_kQ6On);
        disk->Read  (s_kQ7On);
        disk->Write (s_kQ7On, 0xAA);

        for (i = 0; i < 8; i++)
        {
            disk->Tick (Disk2NibbleEngine::kCyclesPerBit);
        }

        Assert::IsTrue (img->IsDirty(),
            L"Write through the LSS must mark the image dirty");
    }

    ////////////////////////////////////////////////////////////////////////////////
    //  Issue #67 deliverable 3: the LSS write path drives the track
    //
    //  Copy-protected titles write nibbles with non-standard sync timing. The
    //  real Logic State Sequencer latches the data byte only on its LD command,
    //  which fires at a sequencer phase that the CPU's ~32-cycle-per-byte write
    //  loop hits exactly -- manual bit-cell ticks cannot reproduce that phase,
    //  so data-dependent and bit-exact write fidelity can only be validated
    //  under real CPU timing (deferred to the CPU-driven boot tests). What we
    //  can assert at the controller level is that the write path mechanically
    //  drives the medium: it advances the head one cell per bit-cell tick and
    //  deposits flux that marks the image dirty.
    ////////////////////////////////////////////////////////////////////////////////

    TEST_METHOD (LSS_WriteAdvancesHeadAndDepositsFlux)
    {
        unique_ptr<Disk2Controller>    disk                    = make_unique<Disk2Controller> (6);
        DiskImage                    * img                     = disk->GetDrive (0).GetDisk();
        size_t                         startBit                = 0;
        size_t                         endBit                  = 0;
        size_t                         advanced                = 0;
        size_t                         trackBits               = 4096;
        int                            i                       = 0;
        bool                           allOnes                 = true;
        constexpr int                  kNibbleCount            = 6;
        constexpr int                  kRegionBits             = kNibbleCount * s_kBitsPerNibble;
        constexpr Byte                 kOnesData[kNibbleCount] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };

        img->ResizeTrack (0, trackBits);

        startBit = WriteBytesThroughLss (*disk, kOnesData, kNibbleCount);
        endBit   = disk->GetDrive (0).GetEngine().GetBitPosition();

        advanced = (endBit + trackBits - startBit) % trackBits;
        Assert::AreEqual (static_cast<size_t> (kRegionBits), advanced,
            L"LSS write must advance the head one cell per bit-cell tick");

        // GH #89: with the write bit now sourced from the shift-register
        // MSB, an all-0xFF write in load mode (Q6 held high, MSB constant 1)
        // must deposit a solid run of one-bits -- not the ~50%-density AA
        // garbage the old (state & 0x8) path produced.
        for (i = 0; i < kRegionBits; i++)
        {
            if (img->ReadBit (0, (startBit + i) % trackBits) == 0)
            {
                allOnes = false;
            }
        }

        Assert::IsTrue (allOnes,
            L"Writing 0xFF nibbles must deposit an unbroken run of one bits (GH #89)");
        Assert::IsTrue (img->IsDirty(),
            L"Write through the LSS must mark the image dirty");
    }

    TEST_METHOD (Reset_ClearsControllerState)
    {
        unique_ptr<Disk2Controller>   disk = make_unique<Disk2Controller> (6);

        disk->Read (s_kMotorOn);
        disk->Read (s_kPhase1On);
        disk->Reset();

        Assert::IsFalse (disk->GetLines().IsMotorOn(),
            L"Reset must clear the motor flag");
        Assert::AreEqual (0, disk->GetLines().GetActiveDrive(),
            L"Reset must select drive 0");
    }

    TEST_METHOD (GetDrive_ClampsTheIndex)
    {
        unique_ptr<Disk2Controller>   disk = make_unique<Disk2Controller> (6);

        Assert::IsNotNull (disk->GetDrive (0).GetDisk());
        Assert::IsNotNull (disk->GetDrive (1).GetDisk());
        Assert::IsTrue    (&disk->GetDrive (2)  == &disk->GetDrive (1), L"past the last drive is the last drive");
        Assert::IsTrue    (&disk->GetDrive (-1) == &disk->GetDrive (0), L"before the first drive is the first drive");
    }

    TEST_METHOD (MountDisk_InvalidDrive_ReturnsError)
    {
        unique_ptr<Disk2Controller>   disk = make_unique<Disk2Controller> (6);
        HRESULT                       hr   = S_OK;

        {
            // Drive 3 is out of range: a caller bug, so the guard asserts.
            UnitTestHelpers::ExpectedEhmAssert   expect;

            hr = disk->MountDisk (3, "nonexistent.dsk");
        }

        AssertFailed (hr);
    }

    TEST_METHOD (MountDisk_MissingFile_ReturnsError)
    {
        unique_ptr<Disk2Controller>   disk = make_unique<Disk2Controller> (6);

        HRESULT   hr = disk->MountDisk (0, "this_file_does_not_exist.dsk");

        AssertFailed (hr);
    }

    ////////////////////////////////////////////////////////////////////////////////
    //  Issue #67 deliverable 1: motor spin-up window
    ////////////////////////////////////////////////////////////////////////////////

    TEST_METHOD (Spinup_MotorOnArmsSpinupWindow)
    {
        unique_ptr<Disk2Controller>   disk = make_unique<Disk2Controller> (6);

        Assert::AreEqual (uint32_t (0), disk->GetCard().GetMotorSpinupRemaining(),
            L"Cold controller must not have a pending spin-up");

        disk->Read (s_kMotorOn);

        Assert::IsTrue  (disk->GetLines().IsMotorOn(),
            L"Motor flag must be true immediately on $C0E9");
        Assert::IsFalse (disk->GetCard().IsMotorAtSpeed(),
            L"Motor must NOT be at speed inside the spin-up window");
        Assert::AreEqual (Disk2CardSequencer::kMotorSpinupCycles,
            disk->GetCard().GetMotorSpinupRemaining(),
            L"Spin-up cycle counter must equal the full window on motor-on edge");
    }

    TEST_METHOD (Spinup_ReadsReturn80InsideWindow)
    {
        unique_ptr<Disk2Controller>    disk  = make_unique<Disk2Controller> (6);
        DiskImage *                    img   = disk->GetDrive (0).GetDisk();
        size_t                         off   = 0;
        Byte                           value = 0;
        int                            i     = 0;

        img->ResizeTrack (0, s_kSyntheticTrackBytes * s_kBitsPerNibble);

        WriteNibbleToImage (*img, 0, off, 0xD5);
        WriteNibbleToImage (*img, 0, off, 0xAA);
        WriteNibbleToImage (*img, 0, off, 0x96);

        disk->Read (s_kMotorOn);
        disk->Read (s_kQ7Off);
        disk->Read (s_kQ6Off);

        // Tick a handful of bit cells -- well inside the LSS-stable
        // window (0x2EC cycles). The latch must keep returning 0x80
        // (MSB set, but data garbage); copy-protection schemes rely
        // on the absence of real sync nibbles during this window.
        // Matches AppleWin's GH#864 behavior.
        for (i = 0; i < 8; i++)
        {
            disk->Tick (Disk2NibbleEngine::kCyclesPerBit);
        }

        value = disk->Read (s_kQ6Off);

        Assert::AreEqual (static_cast<Byte> (0x80), value,
            L"Reads inside the LSS-stability window must return 0x80");
        Assert::IsFalse (disk->GetCard().IsMotorAtSpeed(),
            L"Motor must still report not-at-speed after 32 cycles");
    }

    TEST_METHOD (Spinup_RealDataAfterWindowExpires)
    {
        unique_ptr<Disk2Controller>    disk    = make_unique<Disk2Controller> (6);
        DiskImage                    * img     = disk->GetDrive (0).GetDisk();
        size_t                         off     = 0;
        Byte                           value   = 0;
        uint64_t                       i       = 0;
        const uint64_t                 kBudget = 600'000ULL;

        img->ResizeTrack (0, s_kSyntheticTrackBytes * s_kBitsPerNibble);

        WriteNibbleToImage (*img, 0, off, 0xD5);
        WriteNibbleToImage (*img, 0, off, 0xAA);
        WriteNibbleToImage (*img, 0, off, 0x96);

        disk->Read (s_kMotorOn);
        disk->Read (s_kQ7Off);
        disk->Read (s_kQ6Off);

        // Drain the spin-up window in a single big tick, then poll
        // until the latch produces an MSB-set nibble.
        disk->Tick (Disk2CardSequencer::kMotorSpinupCycles);

        Assert::IsTrue (disk->GetCard().IsMotorAtSpeed(),
            L"Motor must be at speed once the spin-up counter drains");

        for (i = 0; i < kBudget; i += Disk2NibbleEngine::kCyclesPerBit)
        {
            disk->Tick (Disk2NibbleEngine::kCyclesPerBit);
            value = disk->Read (s_kQ6Off);

            if (value & 0x80)
            {
                break;
            }
        }

        Assert::IsTrue ((value & 0x80) != 0,
            L"Latch must produce a real MSB-set nibble after spin-up");
    }

    TEST_METHOD (Spinup_MotorOnDuringSpindownDoesNotRearm)
    {
        unique_ptr<Disk2Controller>   disk = make_unique<Disk2Controller> (6);

        disk->Read (s_kMotorOn);
        disk->Tick (Disk2CardSequencer::kMotorSpinupCycles);

        Assert::IsTrue (disk->GetCard().IsMotorAtSpeed(),
            L"Precondition: motor reached speed");

        // Issue motor-off; this only arms the spindown timer -- the
        // physical disk keeps spinning at 300 RPM.
        disk->Read (s_kMotorOff);

        Assert::IsTrue (disk->GetLines().IsMotorOn(),
            L"Motor flag stays true during spindown window");
        Assert::IsTrue (disk->GetCard().IsMotorAtSpeed(),
            L"Disk is still at speed during the spindown window");

        // Motor-on inside the spindown window: cancels the spindown
        // and must NOT re-arm spin-up (the disk never lost speed).
        disk->Read (s_kMotorOn);

        Assert::AreEqual (uint32_t (0), disk->GetCard().GetMotorSpinupRemaining(),
            L"Motor-on inside spindown must not re-arm the spin-up window");
        Assert::IsTrue (disk->GetCard().IsMotorAtSpeed(),
            L"Reads must remain at-speed across an intra-spindown motor toggle");
    }

    TEST_METHOD (Spinup_ResetClearsSpinupCounter)
    {
        unique_ptr<Disk2Controller>   disk = make_unique<Disk2Controller> (6);

        disk->Read (s_kMotorOn);

        Assert::AreNotEqual (uint32_t (0), disk->GetCard().GetMotorSpinupRemaining(),
            L"Precondition: spin-up armed");

        disk->Reset();

        Assert::AreEqual (uint32_t (0), disk->GetCard().GetMotorSpinupRemaining(),
            L"Reset must clear the spin-up counter");
    }
};
