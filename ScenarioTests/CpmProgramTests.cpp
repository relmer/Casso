#include "Pch.h"

#include "../UnitTest/EhmTestHelper.h"
#include "../UnitTest/EmuTests/GuestProgramRig.h"
#include "GuestWait.h"
#include "Devices/Disk/FilePath.h"
#include "Machines/Apple2/Apple2c/ZRam.h"
#include "Machines/Apple2/Common/CpmVolume.h"
#include "Debugger/CpmSymbols.h"
#include "Debugger/MachineDebugTarget.h"
#include "Debugger/SymbolTable.h"
#include "Shell/MachineZ80Calls.h"





using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CpmProgramTests
//
//  Programs from the stock CP/M disks, run on the Z80 cards. The disks aren't
//  part of the build, so these tests are run on demand.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CpmProgramTests)
{
public:

    TEST_METHOD (SoftCard_PipCopiesAFileToAnotherDisk)
    {
        TestMachine  machine ("Apple2e", WithSoftCard);



        CopyAndCompare (machine, kSoftCardDisk, "MBASIC.COM");
    }

    TEST_METHOD (ZRam_PipCopiesAFileToAnotherDisk)
    {
        TestMachine  machine ("Apple2c", WithZRam);



        CopyAndCompare (machine, kZRamDisk, "CPAM60US.COM");
    }





    //  The debugger finds the BIOS in the CP/M on each disk while it waits for a
    //  key.
    TEST_METHOD (TheBiosIsFoundOnEachCard)
    {
        for (bool isZRam : { false, true })
        {
            TestMachine          machine (isZRam ? "Apple2c" : "Apple2e", isZRam ? WithZRam : WithSoftCard);
            MachineDebugTarget   target  (machine);
            SymbolTable          symbols;
            std::optional<Word>  bios;
            SymbolInfo           entry;



            Boot (machine, isZRam ? kZRamDisk : kSoftCardDisk);
            bios = CpmSymbols::FindBios ([&target] (Word address, Byte & value) { return target.TryPeekZ80 (address, value); });
            Assert::IsTrue (bios.has_value());

            CpmSymbols::Fill (symbols, bios);
            Assert::IsTrue   (symbols.TryFindSymbolIn (SymbolTableId::Main, "CONOUT", entry));
            Assert::AreEqual ((int) (*bios + 0x0C), (int) entry.address);
            Assert::AreEqual (isZRam ? 0xDB00 : 0xDA00, (int) *bios);
        }
    }





    //  At the prompt, CP/M's command processor has called the BDOS for a line, and
    //  the BDOS has changed to another stack and called the BIOS for a key.
    TEST_METHOD (TheCallsWhileCpmWaitsForAKey)
    {
        static constexpr Word    kBdos  = 0x0005;
        static constexpr size_t  kMost  = 20;

        for (bool isZRam : { false, true })
        {
            TestMachine                             machine (isZRam ? "Apple2c" : "Apple2e", isZRam ? WithZRam : WithSoftCard);
            MachineZ80Calls                         calls;
            size_t                                  bdos  = 0;
            std::vector<CallStackFrame>             frames;
            std::vector<CallStackRecorder::Break>   breaks;
            const wchar_t                         * card  = isZRam ? L"Z-RAM" : L"SoftCard";



            calls.Attach (machine);
            calls.Begin  (machine, CallBreakKind::PowerOn);
            Boot (machine, isZRam ? kZRamDisk : kSoftCardDisk);
            machine.GetRunner().RunCycles (kCyclesPerSecond);
            calls.Settle (machine);

            frames = calls.GetRecord().frames;
            breaks = calls.GetRecord().breaks;
            bdos   = (size_t) (std::ranges::find (frames, kBdos, &CallStackFrame::target) - frames.begin());

            Assert::IsTrue (frames.size() < kMost,     card);
            Assert::IsTrue (bdos + 1 < frames.size(),  card);
            Assert::IsTrue (bdos > 0,                  card);
            Assert::IsTrue (std::ranges::any_of (breaks, [bdos] (const CallStackRecorder::Break & each) { return each.info.kind == CallBreakKind::Txs && each.depth == bdos + 1; }), card);
            Assert::IsTrue (frames[bdos + 1].stackLevel > frames[0].stackLevel, card);
        }
    }





    TEST_METHOD (SoftCard_MBasicAdds)
    {
        TestMachine  machine ("Apple2e", WithSoftCard);



        Boot (machine, kSoftCardDisk);

        GuestProgramRig::Type (machine, "MBASIC\r");
        GuestWait::RunUntilText (machine, "Ok", kCommandCycles, L"MBASIC starts");

        GuestProgramRig::Type (machine, "PRINT 2+2\r");
        GuestWait::RunUntil (machine, [&machine] ()
        {
            return GuestSession::AnyRowContains (GuestProgramRig::GetRows (machine), " 4");
        }, kCommandCycles, L"MBASIC prints the sum");

        // A stored program, with floating point and a loop.
        GuestProgramRig::Type (machine, "10 S=0:FOR I=1 TO 100:S=S+SQR(I*I):NEXT:PRINT \"SUM\";S\rRUN\r");
        GuestWait::RunUntilText (machine, "SUM 5050", kCommandCycles, L"the program runs");
    }





    TEST_METHOD (SoftCard_PipPrintsATextFile)
    {
        TestMachine  machine ("Apple2e", WithSoftCard);



        PrintAndCompare (machine, kSoftCardDisk, "DUMP.ASM");
    }

    TEST_METHOD (ZRam_PipPrintsATextFile)
    {
        TestMachine  machine ("Apple2c", WithZRam);



        PrintAndCompare (machine, kZRamDisk, "SAMPLE.SUB");
    }





    //  MEGDRIVE makes a drive from the 512 KB on the board and the 52 KB of the
    //  //c's auxiliary memory that CP/AM doesn't use.
    TEST_METHOD (ZRam_CopiesAFileToTheRamDriveAndBack)
    {
        TestMachine        machine  ("Apple2c", TestMachine::Video::Timed, WithZRam);
        const char       * name     = "CPAM60US.COM";
        std::vector<Byte>  original = ReadFile (GuestSession::RequireFetchedDisk (kZRamDisk), name);
        std::vector<Byte>  blank;
        std::vector<Byte>  copied;



        CpmVolume::WriteBlank (blank);

        Boot (machine, kZRamDisk);
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kDiskSlot, kDrive2, "copy.dsk", DiskFormat::Dsk, blank));

        GuestProgramRig::Type (machine, "MEGDRIVE\r");
        GuestWait::RunUntilText (machine, "Available storage space is 564k", kCommandCycles, L"MEGDRIVE finds the board's memory");

        RunPip (machine, std::string ("C:=A:") + name);
        RunPip (machine, std::string ("B:=C:") + name);

        AssertSucceeded (machine.GetDiskStore().GetImage (kDiskSlot, kDrive2)->Serialize (copied));
        Assert::IsTrue  (ReadFile (copied, name) == original, L"the copy is the same as the original");
    }

private:

    static constexpr const char  * kZRamDisk        = "cpam-5.1.dsk";
    static constexpr const char  * kSoftCardDisk    = "cpm-2.23-softcard.dsk";
    static constexpr uint64_t      kCyclesPerSecond = 1'020'484;
    static constexpr uint64_t      kBootCycles      = 30 * kCyclesPerSecond;
    static constexpr uint64_t      kCommandCycles   = 120 * kCyclesPerSecond;
    static constexpr int           kDiskSlot        = 6;
    static constexpr int           kDrive2          = 1;





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  WithSoftCard
    //
    //  The //e's Disk II controller and printer card, and a SoftCard in slot 4.
    //
    ////////////////////////////////////////////////////////////////////////////////

    static void WithSoftCard (MachineConfig & config)
    {
        SlotConfig  card;



        card.slot   = 4;
        card.device = kpszSoftCardDevice;

        std::erase_if (config.slots, [] (const SlotConfig & slot) { return slot.device != kpszDiskIiDevice && slot.device != kpszParallelPrinterDevice; });
        config.slots.push_back (std::move (card));
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  WithZRam
    //
    //  A Z-RAM Ultra 3, the printer on serial port 1, and a second 5.25-inch
    //  drive.
    //
    ////////////////////////////////////////////////////////////////////////////////

    static void WithZRam (MachineConfig & config)
    {
        config.zramModel = (int) ZRam::Model::kUltra3;
        config.zramKB    = 512;

        for (PortConfig & port : config.ports)
        {
            port.device = (port.name == "serial1") ? std::string (kpszImageWriterDevice) : port.device;

            if (port.name == "disk")
            {
                port.chain.resize (1);
                port.chain[0].device = kpszDiskIicDevice;
            }
        }
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Boot
    //
    ////////////////////////////////////////////////////////////////////////////////

    static void Boot (TestMachine & machine, const char * disk)
    {
        GuestSession::Mount (machine, GuestSession::RequireFetchedDisk (disk));
        GuestWait::RunUntilText (machine, "A>", kBootCycles, L"CP/M boots");
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  ReadFile
    //
    ////////////////////////////////////////////////////////////////////////////////

    static std::vector<Byte> ReadFile (const std::vector<Byte> & disk, const std::string & name)
    {
        CpmVolume    volume (disk);
        FilePayload  payload;



        AssertSucceeded  (volume.Read (FilePath::Parse (name), payload), TextEncoding::NarrowToWide (name).c_str());
        Assert::IsFalse  (payload.bytes.empty());

        return payload.bytes;
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  RunPip
    //
    //  Runs one PIP command from A>, and returns at the next prompt. The last
    //  cell of the prompt's row is the cursor.
    //
    ////////////////////////////////////////////////////////////////////////////////

    static void RunPip (TestMachine & machine, const std::string & command)
    {
        GuestProgramRig::Type (machine, "PIP " + command + "\r");

        GuestWait::RunUntil (machine, [&machine] ()
        {
            std::vector<std::string>  rows = GuestProgramRig::GetRows (machine);



            return !rows.empty() && rows.back().starts_with ("A>") && rows.back().size() <= 3;
        }, kCommandCycles, L"PIP ends");
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  CopyAndCompare
    //
    ////////////////////////////////////////////////////////////////////////////////

    static void CopyAndCompare (TestMachine & machine, const char * disk, const std::string & name)
    {
        std::vector<Byte>  original = ReadFile (GuestSession::RequireFetchedDisk (disk), name);
        std::vector<Byte>  blank;
        std::vector<Byte>  copied;



        CpmVolume::WriteBlank (blank);

        Boot (machine, disk);
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kDiskSlot, kDrive2, "copy.dsk", DiskFormat::Dsk, blank));

        RunPip (machine, "B:=A:" + name);

        AssertSucceeded (machine.GetDiskStore().GetImage (kDiskSlot, kDrive2)->Serialize (copied));
        Assert::IsTrue  (ReadFile (copied, name) == original, L"the copy is the same as the original");
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  PrintAndCompare
    //
    ////////////////////////////////////////////////////////////////////////////////

    static void PrintAndCompare (TestMachine & machine, const char * disk, const std::string & name)
    {
        std::vector<Byte>  file    = ReadFile (GuestSession::RequireFetchedDisk (disk), name);
        std::string        text;
        std::string        printed;
        Byte               value   = 0;



        CpmVolume::DecodeText (file, text);

        Boot (machine, disk);
        RunPip (machine, "LST:=" + name);

        while (machine.GetPrinterRing().TryPop (value))
        {
            printed += (char) (value & 0x7F);
        }

        Assert::AreEqual (text, printed);
    }
};
