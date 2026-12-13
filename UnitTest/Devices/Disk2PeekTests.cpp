#include "Pch.h"

#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/Disk2NibbleEngine.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2PeekTests
//
//  A peek at the Disk II's data latch is worked out on a copy of the drive,
//  run on from the last access. The controller stores the copy between peeks
//  and runs it on by the cycles since the last peek, so the debugger's peek
//  every frame costs one frame of the drive, not every frame since the guest
//  last read the disk. Stored or taken again, the copy has the latch a copy
//  run on from the access in one go has.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Disk2PeekTests)
{
public:

    static constexpr size_t  s_kTrackBits = 51200;



    //  One track laid out as a disk is: runs of bytes from a fixed generator,
    //  so the latch moves through every value as the drive turns, each after
    //  a gap of sync bytes the sequencer frames the bytes by.
    static void MakeDisk (DiskImage & disk)
    {
        constexpr int      kSyncBytes = 20;
        constexpr int      kDataBytes = 116;
        uint32_t           state      = 12345;
        size_t             bit        = 0;
        std::span<Byte>    bits;

        auto  put = [&] (uint32_t value, int count)
        {
            for (int i = count - 1; i >= 0 && bit < s_kTrackBits; i--, bit++)
            {
                if ((value >> i) & 1)
                {
                    bits[bit / 8] = (Byte) (bits[bit / 8] | (0x80 >> (bit % 8)));
                }
            }
        };



        disk.EnsureTrackSlots (1);
        disk.ClearQuarterTrackMap();
        disk.ResizeTrack (0, s_kTrackBits);

        bits = disk.GetTrackBitsForWrite (0);
        std::ranges::fill (bits, (Byte) 0);

        while (bit < s_kTrackBits)
        {
            for (int i = 0; i < kSyncBytes; i++)
            {
                put (0xFF << 2, 10);
            }

            for (int i = 0; i < kDataBytes; i++)
            {
                state = state * 1664525u + 1013904223u;
                put ((state >> 24) | 0x88, 8);
            }
        }

        disk.SetQuarterTrackSlot (0, 0);
    }



    TEST_METHOD (ACopyRunOnTwiceIsWhereOneRunOnByTheSumIs)
    {
        DiskImage          disk;
        Disk2NibbleEngine  engine;



        MakeDisk (disk);
        engine.SetDiskImage    (&disk);
        engine.SetCurrentTrack (0);
        engine.SetMotorOn      (true);

        for (uint32_t first : { 1u, 17u, 1000u, 17030u })
        {
            Disk2NibbleEngine  split = engine.MakePeekCopy();
            Disk2NibbleEngine  whole = engine.MakePeekCopy();

            split.AdvancePeekCopy (first);
            split.AdvancePeekCopy (54321);
            whole.AdvancePeekCopy (first + 54321);

            Assert::IsTrue   (split.IsSameReadState (whole), std::format (L"run on by {} and then 54321", first).c_str());
            Assert::AreEqual ((int) whole.PeekReadLatch(), (int) split.PeekReadLatch());
        }
    }



    TEST_METHOD (ADriveThatMovedIsNotInTheSameReadState)
    {
        DiskImage          disk;
        Disk2NibbleEngine  engine;
        Disk2NibbleEngine  copy;



        MakeDisk (disk);
        engine.SetDiskImage    (&disk);
        engine.SetCurrentTrack (0);
        engine.SetMotorOn      (true);

        copy = engine.MakePeekCopy();
        Assert::IsTrue (engine.IsSameReadState (copy), L"a copy is in the drive's state");

        engine.Tick (8);
        Assert::IsFalse (engine.IsSameReadState (copy), L"a turned drive is not");

        copy = engine.MakePeekCopy();
        engine.SetMotorOn (false);
        Assert::IsFalse (engine.IsSameReadState (copy), L"nor is a stopped one");
    }



    //  Peeks at later and later cycles, with no access between them, as the
    //  debugger peeks once a frame, and then after an access: each has the
    //  latch a copy run on from the last access in one go has.
    TEST_METHOD (EachPeekHasTheLatchOfACopyRunOnFromTheLastAccess)
    {
        DiskImage                           disk;
        std::unique_ptr<Disk2Controller>    ctrlOwner = std::make_unique<Disk2Controller> (6);   // heap: the controller overflows the frame (C6262)
        Disk2Controller                   & ctrl      = *ctrlOwner;
        uint64_t                            now       = 1000;
        Byte                                peeked    = 0;



        MakeDisk (disk);
        ctrl.SetExternalDisk   (0, &disk);
        ctrl.GetClock().SetSource (&now);

        //  The motor on, and its spin-up, which the machine's tick drains,
        //  over before the first peek.
        (void) ctrl.Read (0xC0E9);
        now += Disk2CardSequencer::kMotorSpinupCycles + 10;
        ctrl.Tick (Disk2CardSequencer::kMotorSpinupCycles + 10);
        (void) ctrl.Read (0xC0EC);

        for (int frame = 1; frame <= 40; frame++)
        {
            uint64_t  delta = (uint64_t) frame * 17030;

            now = 1000 + Disk2CardSequencer::kMotorSpinupCycles + 10 + delta;

            for (int each = 0; each < 16; each++)
            {
                Assert::IsTrue (ctrl.TryPeekIo (0xC0EC, peeked));
            }

            Assert::AreEqual ((int) ctrl.GetDrive (0).GetEngine().PeekLatchAfter ((uint32_t) delta), (int) peeked, std::format (L"frame {}", frame).c_str());
        }

        (void) ctrl.Read (0xC0EC);
        now += 777;

        Assert::IsTrue   (ctrl.TryPeekIo (0xC0EC, peeked));
        Assert::AreEqual ((int) ctrl.GetDrive (0).GetEngine().PeekLatchAfter (777), (int) peeked, L"after an access, from that access");

        ctrl.SetExternalDisk (0, nullptr);
    }


    //  The memory image peeks every switch of the card each frame, $C0EA and
    //  $C0EB among them, which are for drive 1 and drive 2. The copies run
    //  one frame of the drive per sweep, not every cycle since the access.
    TEST_METHOD (ASweepOfEverySwitchRunsOneFrameOfTheDrive)
    {
        constexpr uint64_t                  kFrame    = 17030;
        DiskImage                           disk;
        std::unique_ptr<Disk2Controller>    ctrlOwner = std::make_unique<Disk2Controller> (6);   // heap: the controller overflows the frame (C6262)
        Disk2Controller                   & ctrl      = *ctrlOwner;
        uint64_t                            now       = 1000;
        uint64_t                            ran       = 0;
        Byte                                peeked    = 0;



        MakeDisk (disk);
        ctrl.SetExternalDisk   (0, &disk);
        ctrl.GetClock().SetSource (&now);

        (void) ctrl.Read (0xC0E9);
        now += Disk2CardSequencer::kMotorSpinupCycles + 10;
        ctrl.Tick (Disk2CardSequencer::kMotorSpinupCycles + 10);
        (void) ctrl.Read (0xC0EC);

        for (int frame = 1; frame <= 40; frame++)
        {
            now += kFrame;
            ran  = ctrl.GetCard().GetPeekCyclesRun();

            for (Word address = 0xC0E0; address <= 0xC0EF; address++)
            {
                (void) ctrl.TryPeekIo (address, peeked);
            }

            if (frame > 1)
            {
                Assert::IsTrue (ctrl.GetCard().GetPeekCyclesRun() - ran <= kFrame, std::format (L"frame {} ran {} cycles", frame, ctrl.GetCard().GetPeekCyclesRun() - ran).c_str());
            }
        }

        ctrl.SetExternalDisk (0, nullptr);
    }


    //  A first peek fifty turns after the last access, with the drive lag
    //  on, moves the copy's head on and runs only the last cycles, and has
    //  the latch of a copy run all the way.
    TEST_METHOD (APeekLongAfterTheAccessRunsOnlyTheLastCycles)
    {
        constexpr uint64_t                  kTurn     = s_kTrackBits * Disk2NibbleEngine::kCyclesPerBit;
        constexpr uint64_t                  kLate     = 50 * kTurn + 12345;
        DiskImage                           disk;
        std::unique_ptr<Disk2Controller>    ctrlOwner = std::make_unique<Disk2Controller> (6);   // heap: the controller overflows the frame (C6262)
        Disk2Controller                   & ctrl      = *ctrlOwner;
        uint64_t                            now       = 1000;
        Byte                                peeked    = 0;



        MakeDisk (disk);
        ctrl.SetExternalDisk   (0, &disk);
        ctrl.GetClock().SetSource (&now);

        (void) ctrl.Read (0xC0E9);
        now += Disk2CardSequencer::kMotorSpinupCycles + 10;
        ctrl.Tick (Disk2CardSequencer::kMotorSpinupCycles + 10);
        (void) ctrl.Read (0xC0EC);

        now = 1000 + Disk2CardSequencer::kMotorSpinupCycles + 10 + kLate;

        Assert::IsTrue   (ctrl.TryPeekIo (0xC0EC, peeked));
        Assert::IsTrue   (ctrl.GetCard().GetPeekCyclesRun() <= 10000, std::format (L"ran {} cycles", ctrl.GetCard().GetPeekCyclesRun()).c_str());
        Assert::AreEqual ((int) ctrl.GetDrive (0).GetEngine().PeekLatchAfter ((uint32_t) kLate), (int) peeked);

        ctrl.SetExternalDisk (0, nullptr);
    }
};
