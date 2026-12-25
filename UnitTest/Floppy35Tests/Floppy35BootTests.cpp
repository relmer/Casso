#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/DiskManagerRig.h"
#include "../EmuTests/GuestProgramRig.h"
#include "../EmuTests/GuestRun.h"
#include "../EmuTests/GuestSession.h"
#include "../EmuTests/TestMachine.h"
#include "../EmuTests/Woz35Builder.h"
#include "BootProgram.h"
#include "BootPayloadRig.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/Disk/Containers/DiskCopy42Container.h"
#include "Devices/Disk/IImageWatcher.h"
#include "Devices/Floppy35/Apple2cPlusDiskPort.h"
#include "Devices/Floppy35/Apple2cSmartPort.h"
#include "Devices/Floppy35/Apple35ControllerCard.h"
#include "Devices/Floppy35/Gcr35Track.h"
#include "Devices/Floppy35/LironCard.h"
#include "Machines/Apple2/Apple2cPlus/Apple2cPlusAccelerator.h"
#include "Machines/Apple2/Common/BlockBootBuilder.h"
#include "Machines/Apple2/Common/DirectBootBuilder.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/StockDisk800K.h"
#include "Shell/DiskManager.h"
#include "Shell/FloppyTurboGovernor.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Floppy35BootTests
//
//  Apple's firmware on the 3.5-inch controllers: the UniDisk 3.5 card, the
//  3.5 controller card, and the disk ports of the //c and the //c Plus. Each
//  disk has only a small program on it, which the firmware boots and which
//  reads, writes or ejects through that firmware. One test boots DOS 3.3.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Floppy35BootTests)
{
public:

    static constexpr int   kCardSlot   = 5;
    static constexpr int   kFloppySlot = 6;
    static constexpr Byte  kCardUnit   = 0x50;     // slot 5, drive 1
    static constexpr Word  kBootBlock  = 0x0800;   // where the firmware reads block 0

    //  Block 8 is on the boot block's track, so the head doesn't step to write it.
    static constexpr Word  kSpareBlock = 8;

    //  RAM address $0B of a UniDisk's processor has its bus ID.
    static constexpr Word  kUnitNumber = 0x000B;


    //  A disk whose program writes a copy of the boot block to the spare block.
    static std::vector<Byte>  MakeWritingDisk()
    {
        BootProgram  program;



        program.TransferBlocks (BootProgram::kWriteBlock, kCardSlot, kCardUnit, kSpareBlock, 1, kBootBlock);

        return BootProgram::MakeBootDisk (program.Finish(), BootPayloadRig::kBytes800K);
    }


    static void  AssertPrStartsTheUniDiskCard (const char * machineId)
    {
        BootPayloadRig  rig;
        std::string     disk = rig.AddDisk (BootPayloadRig::MakeMarkerDisk (BootPayloadRig::kBytes800K));



        rig.BuildWithCard    (machineId, kCardSlot, kpszLironCardDevice, { BootPayloadRig::MakeDrive (kpszUniDisk35Device, disk) });
        rig.PowerOnAndTypePr (kCardSlot);
        rig.RunUntilDone     (L"PR#5 boots the UniDisk");
    }


    //  THE CARD BOOTS on a ][+ and an unenhanced //e, whose ROMs don't start a
    //  SmartPort card at power on, so PR#5 starts it.
    TEST_METHOD (LironCard_BootsFromPrOnTheIIPlus) { AssertPrStartsTheUniDiskCard ("Apple2Plus"); }
    TEST_METHOD (LironCard_BootsFromPrOnTheIIe)    { AssertPrStartsTheUniDiskCard ("Apple2e");    }


    //  TWO CHAINED UNIDISKS both take unit numbers: the first passes the bus
    //  enable to the second once it has its number.
    TEST_METHOD (LironCard_TwoChainedUniDisksAreOnline)
    {
        BootPayloadRig     rig;
        std::vector<Byte>  image = BootPayloadRig::MakeMarkerDisk (BootPayloadRig::kBytes800K);
        std::string        one   = rig.AddDisk (image);
        std::string        two   = rig.AddDisk (image);
        TestMachine      & machine = rig.BuildWithCard ("Apple2eEnhanced", kCardSlot, kpszLironCardDevice,
                                                        { BootPayloadRig::MakeDrive (kpszUniDisk35Device, one), BootPayloadRig::MakeDrive (kpszUniDisk35Device, two) });
        LironCard        & card    = *machine.GetRefs().lironCards[0];



        Assert::AreEqual ((size_t) 2, card.GetDriveCount());

        rig.PowerOn();
        rig.RunUntilDone (L"the first UniDisk boots");

        Assert::AreEqual ((Byte) 0x81, card.GetDrive (0).Read (kUnitNumber), L"the first drive is unit 1, bus ID $81");
        Assert::AreEqual ((Byte) 0x82, card.GetDrive (1).Read (kUnitNumber), L"the second drive is unit 2, bus ID $82");
    }


    //  AN EMPTY UNIDISK AHEAD OF THE FLOPPY DOESN'T STOP it from booting: the
    //  card's boot code returns to the slot scan. The scan starts at slot 7,
    //  so the card is there, and the floppy is in slot 6.
    TEST_METHOD (LironCard_EmptyDrivePassesToTheFloppy)
    {
        constexpr int  kFirstSlot = 7;

        BootPayloadRig    rig;
        TestMachine     & machine = rig.BuildWithCard ("Apple2eEnhanced", kFirstSlot, kpszLironCardDevice, { BootPayloadRig::MakeDrive (kpszUniDisk35Device) }, true);



        rig.MountFloppy  (BootPayloadRig::MakeMarkerDisk (BootPayloadRig::kBytes140K));
        rig.PowerOn();
        rig.RunUntilDone (L"the floppy boots past the empty UniDisk");

        Assert::AreEqual ((Byte) 0x81, machine.GetRefs().lironCards[0]->GetDrive (0).Read (kUnitNumber), L"the card's boot code ran, and the drive is unit 1");
    }


    //  A BLOCK THE GUEST WRITES on a UniDisk is in the image once the drive's
    //  firmware deselects the mechanism, a timeout after its last command.
    TEST_METHOD (LironCard_GuestWriteReachesImage)
    {
        constexpr uint64_t  kDeselectCap = 1'500'000;

        BootPayloadRig     rig;
        std::string        disk    = rig.AddDisk (MakeWritingDisk());
        TestMachine      & machine = rig.BuildWithCard ("Apple2eEnhanced", kCardSlot, kpszLironCardDevice, { BootPayloadRig::MakeDrive (kpszUniDisk35Device, disk) });
        std::vector<Byte>  written;



        rig.PowerOn();
        rig.RunUntilDone (L"the program writes a block");
        written = GuestSession::GuestBytesAt (machine, kBootBlock, BootPayloadRig::kBlockBytes);

        GuestRun::RunUntil (machine, [&] () { return rig.GetBlock (disk, kSpareBlock) == written; }, kDeselectCap, L"the block the guest wrote is in the image");
    }


    //  A SMARTPORT CONTROL CALL with code 4 ejects the disk.
    TEST_METHOD (LironCard_ControlCallEjects)
    {
        constexpr uint64_t  kEjectCap  = 1'000'000;
        constexpr Byte      kFirstUnit = 1;

        BootPayloadRig   rig;
        BootProgram      program;
        std::string      disk;
        TestMachine    * machine = nullptr;
        Sony35Drive    * drive   = nullptr;



        program.Control (kCardSlot, kFirstUnit, BootProgram::kEjectCode);
        disk    = rig.AddDisk (BootProgram::MakeBootDisk (program.Finish(), BootPayloadRig::kBytes800K));
        machine = &rig.BuildWithCard ("Apple2eEnhanced", kCardSlot, kpszLironCardDevice, { BootPayloadRig::MakeDrive (kpszUniDisk35Device, disk) });
        drive   = &machine->GetRefs().lironCards[0]->GetDrive (0).GetMechanism();

        Assert::IsTrue (drive->HasDisk());

        rig.PowerOn();
        rig.RunUntilDone (L"the program makes the CONTROL call");
        GuestRun::RunUntil (*machine, [drive] () { return !drive->HasDisk(); }, kEjectCap, L"the CONTROL call ejects the disk");
    }


    //  A 5.25-INCH DRIVE AT THE END OF THE //C'S CHAIN, behind an empty UniDisk
    //  3.5, is drive 2 of port 6: a program booted from the built-in drive
    //  selects drive 2 and reads that drive's disk.
    TEST_METHOD (Apple2c_FloppyBehindAUniDiskIsDriveTwo)
    {
        constexpr int     kDriveTwo    = 1;
        constexpr Word    kBuffer      = 0x1000;
        constexpr size_t  kSectorBytes = NibbleFormat::kSectorByteSize;

        BootPayloadRig     rig;
        BootProgram        program;
        std::vector<Byte>  second  (BootPayloadRig::kBytes140K, 0);
        TestMachine      & machine = rig.BuildWithDiskPort ("Apple2c", {}, { BootPayloadRig::MakeDrive (kpszUniDisk35Device), BootPayloadRig::MakeDrive (kpszDiskIicDevice) });



        Assert::AreEqual ((size_t) 1, machine.GetRefs().apple2cSmartPort->GetPort().GetDriveCount(), L"the UniDisk is on the chain");

        for (size_t i = 0; i < kSectorBytes; i++)
        {
            second[i] = (Byte) (0xFF - i);
        }

        program.ReadDisk2Sector (kFloppySlot, kDriveTwo, 0, 0, kBuffer);
        rig.MountFloppy  (BootProgram::MakeBootDisk (program.Finish(), BootPayloadRig::kBytes140K));
        rig.MountFloppy  (second, kDriveTwo);
        rig.PowerOn();
        rig.RunUntilDone (L"the program reads a sector from drive 2");

        Assert::IsTrue (GuestSession::GuestBytesAt (machine, kBuffer, kSectorBytes) == std::vector<Byte> (second.begin(), second.begin() + kSectorBytes),
                        L"the sector is the second disk's");
    }


    //  THE 800K STOCK DISK BOOTS in the //c Plus's internal drive. It is a
    //  1,600-block volume built from a 140K ProDOS disk, here an empty volume
    //  with a loader in block 0 and its program in block 1.
    TEST_METHOD (StockDisk800K_Boots)
    {
        constexpr Word    kLoadAddress = 0x2000;
        constexpr size_t  kBootBlocks  = 2;

        BootPayloadRig     rig;
        BootProgram        program    (kLoadAddress);
        DirectBootSpec     spec;
        std::vector<Byte>  bootBlocks;
        std::vector<Byte>  dosOrder   (BootPayloadRig::kBytes140K, 0);
        std::vector<Byte>  blockOrder (BootPayloadRig::kBytes140K, 0);
        std::vector<Byte>  image;
        std::string        refusal;



        spec.loadAddress  = kLoadAddress;
        spec.entryAddress = kLoadAddress;
        AssertSucceeded (BlockBootBuilder::Build (program.Finish(), spec, kBootBlocks, bootBlocks, refusal));
        AssertSucceeded (ProDosSkeleton::Write (dosOrder, "STOCK"));

        for (size_t i = 0; i < blockOrder.size(); i++)
        {
            blockOrder[i] = dosOrder[ProDosSkeleton::GetBlockByteOffset ((int) (i / BootPayloadRig::kBlockBytes), i % BootPayloadRig::kBlockBytes)];
        }

        std::copy (bootBlocks.begin(), bootBlocks.end(), blockOrder.begin());
        AssertSucceeded (StockDisk800K::Build (blockOrder, image));

        rig.BuildWithDiskPort ("Apple2cPlus", rig.AddDisk (image), {});
        rig.PowerOn();
        rig.RunUntilDone      (L"the stock disk boots in the //c Plus's internal drive", BootProgram::kMarker, program.GetIdleAddress());
    }


    //  A fast load, slice by slice, as the shell runs it: the floppy activity
    //  is read, and Max is turned on or off, after each slice of at most
    //  1,023 cycles.
    struct FastLoadTrace
    {
        uint64_t  longestUncovered = 0;   // slices in a row slowed for a disk access while Max is off, once Max has started
        uint64_t  maxSlices        = 0;
        bool      isMax            = false;
        bool      isDone           = false;
    };


    static void TraceFastLoad (MachineHost & host, FloppyTurboGovernor & governor, FastLoadTrace & trace, const std::function<bool()> & isDone, uint64_t cycleCap)
    {
        constexpr uint64_t  kSlice = 1'023;

        MachineRefs  & refs      = host.GetRefs();
        double         clockHz   = (double) host.GetConfig().clockSpeed;
        uint64_t       spent     = 0;
        uint64_t       uncovered = 0;



        trace.isDone = false;

        while (spent < cycleCap && !trace.isDone)
        {
            uint64_t  ran    = host.GetRunner().RunCycles (kSlice);
            uint64_t  now    = *host.GetCpu()->GetCycleCounterPtr();
            bool      isSlow = false;



            governor.Observe (FloppyTurboGovernor::ConsumeActivity (refs.diskControllers, refs.floppy35Drives), now);
            trace.isMax = governor.ShouldRunAtMaximum (true, now, clockHz);
            isSlow      = host.GetAccelerator()->GetSlowdownReason() == SlowdownReason::Disk;

            uncovered               = (isSlow && !trace.isMax && trace.maxSlices > 0) ? uncovered + 1 : 0;
            trace.longestUncovered  = std::max (trace.longestUncovered, uncovered);
            trace.maxSlices        += trace.isMax ? 1 : 0;

            spent        += ran;
            trace.isDone  = isDone();
        }
    }


    //  Through the load until Max is off, then idle for longer than the
    //  governor's tenth of a second: Max doesn't start again.
    static void AssertFastLoadCoversTheSlowdown (MachineHost & host, Word idleAddress)
    {
        constexpr uint64_t  kFrameSlices = 16;
        constexpr uint64_t  kQuietCap    = 250'000;
        constexpr uint64_t  kIdleCycles  = 120'000;

        FloppyTurboGovernor  governor;
        FastLoadTrace        load;
        FastLoadTrace        idle;



        host.GetCpu()->EnableTrace (0);

        TraceFastLoad (host, governor, load, [&] () { return BootProgram::IsIdleAt (host.GetCpu()->GetPC(), idleAddress); }, BootPayloadRig::kBootCap);
        Assert::IsTrue (load.isDone, L"the load finishes");
        Assert::AreEqual (BootProgram::kMarker, host.GetMemoryBus().ReadByte (BootProgram::kMarkerAddress), L"with every block read");

        TraceFastLoad (host, governor, load, [&load] () { return !load.isMax; }, kQuietCap);
        Assert::IsTrue (load.isDone, L"the drive goes quiet after the load");

        Assert::IsTrue (load.maxSlices > 0, L"the load runs at Max");
        Assert::IsTrue (load.longestUncovered < kFrameSlices, std::format (L"slowed for the disk with Max off for {} slices in a row", load.longestUncovered).c_str());

        TraceFastLoad (host, governor, idle, [] () { return false; }, kIdleCycles);
        Assert::AreEqual<uint64_t> (0, idle.maxSlices, L"Max stays off while the program is idle");
    }


    //  ON THE //C PLUS, MAX COVERS EVERY SLOWDOWN FOR THE DISK during a fast
    //  load from the internal 3.5-inch drive: the accelerator slows for any
    //  access to the drive, and so Max starts on any access with the motor on.
    TEST_METHOD (Apple2cPlus_FastLoad_MaxCoversTheSlowdown_InternalDrive)
    {
        constexpr Byte  kBlocks = 5;
        constexpr Word  kBuffer = 0x1000;

        BootPayloadRig   rig;
        BootProgram      program;
        TestMachine    * machine = nullptr;



        program.TransferBlocks (BootProgram::kReadBlock, kCardSlot, kCardUnit, 0, kBlocks, kBuffer);
        machine = &rig.BuildWithDiskPort ("Apple2cPlus", rig.AddDisk (BootProgram::MakeBootDisk (program.Finish(), BootPayloadRig::kBytes800K)), {});

        rig.PowerOn();
        AssertFastLoadCoversTheSlowdown (*machine, program.GetIdleAddress());
    }


    //  The same from a 5.25-inch drive on the //c Plus's disk port. The
    //  program is padded to run past the end of a track.
    TEST_METHOD (Apple2cPlus_FastLoad_MaxCoversTheSlowdown_DiskPort525)
    {
        constexpr Word    kLoadAddress  = 0x2000;
        constexpr size_t  kPayloadBytes = 0x1200;

        BootPayloadRig     rig;
        BootProgram        program (kLoadAddress);
        DirectBootSpec     spec;
        std::vector<Byte>  code    = program.Finish();
        std::vector<Byte>  disk;
        std::string        refusal;
        TestMachine      & machine = rig.BuildWithDiskPort ("Apple2cPlus", {}, { BootPayloadRig::MakeDrive (kpszDiskIicDevice) });



        code.resize (kPayloadBytes, 0);
        spec.loadAddress  = kLoadAddress;
        spec.entryAddress = kLoadAddress;
        AssertSucceeded (DirectBootBuilder::Build (code, spec, disk, refusal));

        rig.MountFloppy (disk);
        rig.PowerOn();
        AssertFastLoadCoversTheSlowdown (machine, program.GetIdleAddress());
    }


    //  Runs until the program ends, when the motor is on, and then until the
    //  motor stops.
    static void  AssertMotorStops (BootPayloadRig & rig, TestMachine & machine, Sony35Drive & drive, uint64_t cycleCap)
    {
        rig.PowerOn();
        rig.RunUntilDone (L"the disk boots");
        Assert::IsTrue (drive.IsMotorOn(), L"the motor turns while the firmware reads the disk");

        GuestRun::RunUntil (machine, [&drive] () { return !drive.IsMotorOn(); }, cycleCap, L"the motor stops");
    }


    //  EACH 3.5-INCH DRIVE'S MOTOR STOPS once the disk is booted and the drive
    //  is idle: the //c Plus's ROM 05 and the 3.5 controller card's firmware
    //  disable the drive after each access, and the motor stops a second
    //  after that.
    TEST_METHOD (Apple2cPlus_InternalMotorStopsWhenIdle)
    {
        constexpr uint64_t  kStopCap = 1'500'000;

        BootPayloadRig    rig;
        std::string       disk    = rig.AddDisk (BootPayloadRig::MakeMarkerDisk (BootPayloadRig::kBytes800K));
        TestMachine     & machine = rig.BuildWithDiskPort ("Apple2cPlus", disk, {});



        AssertMotorStops (rig, machine, machine.GetRefs().apple2cPlusDiskPort->GetInternalDrive(), kStopCap);
    }


    TEST_METHOD (Apple35Card_MotorStopsWhenIdle)
    {
        constexpr uint64_t  kStopCap = 2'000'000;

        BootPayloadRig    rig;
        std::string       disk    = rig.AddDisk (BootPayloadRig::MakeMarkerDisk (BootPayloadRig::kBytes800K));
        TestMachine     & machine = rig.BuildWithCard ("Apple2eEnhanced", kCardSlot, kpszApple35CardDevice, { BootPayloadRig::MakeDrive (kpszApple35DriveDevice, disk) });



        AssertMotorStops (rig, machine, machine.GetRefs().apple35Cards[0]->GetCardMemory().GetDrive (0), kStopCap);
    }


    //  The UniDisk 3.5's firmware deselects its mechanism after a timeout, and
    //  the motor stops a second after that.
    TEST_METHOD (LironCard_MotorStopsWhenIdle)
    {
        constexpr uint64_t  kStopCap = 3'000'000;

        BootPayloadRig    rig;
        std::string       disk    = rig.AddDisk (BootPayloadRig::MakeMarkerDisk (BootPayloadRig::kBytes800K));
        TestMachine     & machine = rig.BuildWithCard ("Apple2eEnhanced", kCardSlot, kpszLironCardDevice, { BootPayloadRig::MakeDrive (kpszUniDisk35Device, disk) });



        AssertMotorStops (rig, machine, machine.GetRefs().lironCards[0]->GetDrive (0).GetMechanism(), kStopCap);
    }


    //  Boots a 140K disk on a //c Plus with an empty internal drive and
    //  `chain` on its disk port.
    static void  AssertPortFloppyBoots (const std::vector<PortConfig> & chain, bool isWriteProtected, const std::wstring & what)
    {
        BootPayloadRig    rig;
        TestMachine     & machine = rig.BuildWithDiskPort ("Apple2cPlus", {}, chain);



        rig.MountFloppy (BootPayloadRig::MakeMarkerDisk (BootPayloadRig::kBytes140K));
        machine.GetRefs().diskController->GetDrive (0).GetDisk()->SetUserWriteProtected (isWriteProtected);
        rig.PowerOn();
        rig.RunUntilDone (what);
    }


    //  A 140K DISK IN A 5.25-INCH DRIVE at the end of the //c Plus's disk port
    //  chain boots with the internal drive empty: drive 1 returns nibbles
    //  with 3.5 select off, so ROM 05 runs the slot 6 firmware. The drive is
    //  the disk port's device, as on the //c.
    TEST_METHOD (Apple2cPlus_BootsFromAnExternalFloppy)
    {
        BootPayloadRig           rig;
        std::vector<PortConfig>  ports (2);



        ports[0]      = BootPayloadRig::MakeDrive (kpszApple35DriveDevice);
        ports[0].name = "internal";
        ports[1]      = BootPayloadRig::MakeDrive (kpszDiskIicDevice);
        ports[1].name = "disk";

        Assert::IsNotNull (rig.BuildWithPorts ("Apple2cPlus", ports).GetRefs().diskController, L"the 5.25-inch drive has a controller");
        rig.MountFloppy   (BootPayloadRig::MakeMarkerDisk (BootPayloadRig::kBytes140K));
        rig.PowerOn();
        rig.RunUntilDone  (L"the external 5.25-inch drive boots");
    }


    //  DOS 3.3 SAVES A PROGRAM to the //c Plus's external 5.25-inch drive and
    //  catalogs it: the accelerator runs the machine at 1 MHz around the
    //  slot 6 accesses, so the write's timing is the //c's.
    TEST_METHOD (Apple2cPlus_SavesToTheExternalFloppy)
    {
        constexpr const char *  kSaved = "CPLUS";

        BootPayloadRig           rig;
        std::vector<Byte>        disk    = GuestProgramRig::MakeDos33Disk();
        std::vector<Byte>        after;
        FilePayload              saved;
        SectorDecodeReport       report;
        TestMachine            & machine = rig.BuildWithDiskPort ("Apple2cPlus", {}, { BootPayloadRig::MakeDrive (kpszDiskIicDevice) });
        const std::string        listing = std::format ("10 PRINT CHR$(4)\"SAVE {}\"\n"
                                                        "20 PRINT CHR$(4)\"CATALOG\"\n"
                                                        "30 {}\n", kSaved, GuestProgramRig::kSign);



        GuestProgramRig::WriteDos33Basic (disk, "HELLO", listing);
        rig.MountFloppy (disk);
        rig.PowerOn();
        GuestProgramRig::RunUntilSigned (machine, L"DOS runs the greeting, which saves itself and catalogs the disk");
        Assert::IsTrue (GuestRun::IsOnScreen (machine, std::string (" ") + kSaved), L"the catalog lists the program DOS saved");

        after = GuestSession::DecodeThroughTheDrive (*machine.GetDiskStore().GetImage (kFloppySlot, 0), report);
        AssertSucceeded (Dos33Volume (after).Read (FilePath::Parse (kSaved), saved));
        Assert::IsTrue  (saved.bytes == GuestProgramRig::Tokenize (listing), L"the file on the disk is the program");
    }


    //  A WRITE-PROTECTED FLOPPY in the //c Plus's external drive boots: the
    //  drive's sense line is high through ROM 05's reset, which writes the
    //  IWM's mode and reads it back.
    TEST_METHOD (Apple2cPlus_BootsAWriteProtectedFloppy)
    {
        AssertPortFloppyBoots ({ BootPayloadRig::MakeDrive (kpszDiskIicDevice) }, true, L"the write-protected floppy boots");
    }


    //  AN EMPTY UNIDISK 3.5 AHEAD OF A 5.25-INCH DRIVE on the //c Plus's port
    //  passes the port through: with no disk on the SmartPort bus, the floppy
    //  boots.
    TEST_METHOD (Apple2cPlus_BootsAFloppyBehindAnEmptyUniDisk)
    {
        AssertPortFloppyBoots ({ BootPayloadRig::MakeDrive (kpszUniDisk35Device), BootPayloadRig::MakeDrive (kpszDiskIicDevice) }, false,
                               L"the 5.25-inch drive behind the UniDisk boots");
    }


    //  A 5.25-INCH DRIVE BEHIND AN EMPTY EXTERNAL APPLE 3.5 DRIVE boots: the
    //  Apple 3.5 Drive is drive 1 with 3.5 select on, and the floppy is
    //  drive 1 with it off.
    TEST_METHOD (Apple2cPlus_BootsAFloppyBehindAnEmptyApple35Drive)
    {
        AssertPortFloppyBoots ({ BootPayloadRig::MakeDrive (kpszApple35DriveDevice), BootPayloadRig::MakeDrive (kpszDiskIicDevice) }, false,
                               L"the 5.25-inch drive behind the Apple 3.5 Drive boots");
    }


    //  A //C PLUS WRITES BLOCKS IN A ROW to its internal drive, and the image
    //  has every one. ROM 05 writes at 1 MHz and starts each data field's
    //  write well after the address field, so a write can run into the next
    //  sector's address field. The blocks the program reads afterward are the
    //  sectors that follow the written ones on the track.
    TEST_METHOD (Apple2cPlus_WritesBlocksInARowToTheInternalDrive)
    {
        constexpr Byte    kBlocks     = 3;
        constexpr Word    kBuffer     = 0x2000;
        constexpr Word    kNextBlock  = 3;        // the sector after block 8, by the 2:1 interleave
        constexpr Word    kReadBuffer = 0x4000;
        constexpr size_t  kStride     = 13;

        BootPayloadRig     rig;
        BootProgram        program;
        std::vector<Byte>  written;
        TestMachine      * machine = nullptr;
        std::string        disk;



        program.TransferBlocks (BootProgram::kWriteBlock, kCardSlot, kCardUnit, kSpareBlock, kBlocks, kBuffer);
        program.TransferBlocks (BootProgram::kReadBlock,  kCardSlot, kCardUnit, kNextBlock,  kBlocks, kReadBuffer);
        disk    = rig.AddDisk (BootProgram::MakeBootDisk (program.Finish(), BootPayloadRig::kBytes800K));
        machine = &rig.BuildWithDiskPort ("Apple2cPlus", disk, {});
        rig.PowerOn();

        //  Different bytes in each block. The ROM's reset changes two bytes of
        //  each page, so the comparison is with memory after the write.
        for (size_t i = 0; i < kBlocks * BootPayloadRig::kBlockBytes; i++)
        {
            machine->GetMemoryBus().WriteByte ((Word) (kBuffer + i), (Byte) (i * kStride + i / BootPayloadRig::kBlockBytes));
        }

        rig.RunUntilDone (L"the program writes the blocks and reads the ones after them");
        AssertSucceeded  (machine->GetRefs().apple2cPlusDiskPort->GetInternalDrive().Flush());

        for (size_t block = 0; block < kBlocks; block++)
        {
            written = GuestSession::GuestBytesAt (*machine, (Word) (kBuffer + block * BootPayloadRig::kBlockBytes), BootPayloadRig::kBlockBytes);

            Assert::IsTrue (rig.GetBlock (disk, kSpareBlock + block) == written, std::format (L"block {} is in the image as the guest wrote it", kSpareBlock + block).c_str());
        }
    }


    //  WITH A DISK IN BOTH, the //c Plus boots from its internal drive: ROM
    //  05's startup order has the internal drive ahead of port 6.
    TEST_METHOD (Apple2cPlus_BootsTheInternalDriveAheadOfTheFloppy)
    {
        constexpr Byte  kInternal = 0x35;
        constexpr Byte  kFloppy   = 0x52;

        BootPayloadRig  rig;
        std::string     disk = rig.AddDisk (BootPayloadRig::MakeMarkerDisk (BootPayloadRig::kBytes800K, kInternal));



        rig.BuildWithDiskPort ("Apple2cPlus", disk, { BootPayloadRig::MakeDrive (kpszDiskIicDevice) });
        rig.MountFloppy       (BootPayloadRig::MakeMarkerDisk (BootPayloadRig::kBytes140K, kFloppy));
        rig.PowerOn();
        rig.RunUntilDone      (L"the internal drive's disk boots", kInternal);
    }


    //  AN 800K DISK IN AN EXTERNAL APPLE 3.5 DRIVE, first on the //c Plus's
    //  disk port chain, boots with the internal drive empty: the drive is
    //  IWM drive 1 with the MIG's 3.5 select on.
    TEST_METHOD (Apple2cPlus_BootsFromAnExternalApple35Drive)
    {
        BootPayloadRig         rig;
        std::string            disk    = rig.AddDisk (BootPayloadRig::MakeMarkerDisk (BootPayloadRig::kBytes800K));
        TestMachine          & machine = rig.BuildWithDiskPort ("Apple2cPlus", {}, { BootPayloadRig::MakeDrive (kpszApple35DriveDevice, disk) });
        Apple2cPlusDiskPort  & port    = *machine.GetRefs().apple2cPlusDiskPort;



        Assert::AreEqual (1, port.GetExternalCount());
        Assert::IsTrue   (port.GetExternalDrive (0).HasDisk());

        rig.PowerOn();
        rig.RunUntilDone (L"the external Apple 3.5 Drive boots");
    }


    //  A UNIDISK 3.5 BEHIND AN EXTERNAL APPLE 3.5 DRIVE is on the SmartPort
    //  bus with 3.5 select off, and takes its unit number at startup: ROM 05
    //  numbers the internal drive 1 and the Apple 3.5 Drive 2. ROM 05 boots
    //  from the Apple 3.5 Drive.
    TEST_METHOD (Apple2cPlus_UniDiskBehindAnApple35DriveIsOnline)
    {
        constexpr Byte  kFirst  = 0x35;
        constexpr Byte  kSecond = 0x52;

        BootPayloadRig    rig;
        std::string       one     = rig.AddDisk (BootPayloadRig::MakeMarkerDisk (BootPayloadRig::kBytes800K, kFirst));
        std::string       two     = rig.AddDisk (BootPayloadRig::MakeMarkerDisk (BootPayloadRig::kBytes800K, kSecond));
        TestMachine     & machine = rig.BuildWithDiskPort ("Apple2cPlus", {}, { BootPayloadRig::MakeDrive (kpszApple35DriveDevice, one), BootPayloadRig::MakeDrive (kpszUniDisk35Device, two) });
        SmartPortHost   & port    = machine.GetRefs().apple2cPlusDiskPort->GetPort();



        Assert::AreEqual ((size_t) 1, port.GetDriveCount(), L"the UniDisk is on the chain");

        rig.PowerOn();
        rig.RunUntilDone (L"the Apple 3.5 Drive boots", kFirst);
        Assert::AreEqual ((Byte) 0x83, port.GetDrive (0).Read (kUnitNumber), L"the UniDisk is unit 3, after the internal drive and the Apple 3.5 Drive");
    }


    //  A BLOCK THE GUEST WRITES through the 3.5 controller card is in the
    //  image once the drive flushes: GCR written through the card's SWIM
    //  decodes back to the block.
    TEST_METHOD (Apple35Card_GuestWriteReachesImage)
    {
        BootPayloadRig           rig;
        std::string              disk    = rig.AddDisk (MakeWritingDisk());
        TestMachine            & machine = rig.BuildWithCard ("Apple2eEnhanced", kCardSlot, kpszApple35CardDevice, { BootPayloadRig::MakeDrive (kpszApple35DriveDevice, disk) });
        Apple35ControllerCard  & card    = *machine.GetRefs().apple35Cards[0];



        Assert::IsTrue (card.HasFirmware(), L"the card's ROM is in the fixtures");

        rig.PowerOn();
        rig.RunUntilDone (L"the program writes a block");
        AssertSucceeded  (card.GetCardMemory().GetDrive (0).Flush());

        Assert::IsTrue (rig.GetBlock (disk, kSpareBlock) == GuestSession::GuestBytesAt (machine, kBootBlock, BootPayloadRig::kBlockBytes),
                        L"the image has the block the guest wrote");
    }


    //  `act` takes the disk out of its drive, or saves it for the last time, in
    //  the middle of the guest's write. The image must have the whole block.
    static void  CheckWholeBlockIsSaved (const char * device, const char * driveDevice, const std::function<void (TestMachine & machine, DiskManager & manager, const std::string & other)> & act)
    {
        constexpr uint64_t  kWriteCap = 40'000'000;

        BootPayloadRig     rig;
        DiskManagerRig     shell;
        std::string        disk    = rig.AddDisk (MakeWritingDisk());
        std::string        other   = rig.AddDisk (BootPayloadRig::MakeMarkerDisk (BootPayloadRig::kBytes800K));
        TestMachine      & machine = rig.BuildWithCard ("Apple2eEnhanced", kCardSlot, device, { BootPayloadRig::MakeDrive (driveDevice, disk) });
        DiskManager        manager (machine, machine.GetDiskStore(), shell.audioSources, shell.audio, shell.widgets, shell.widgetState, shell.chrome,
                                    shell.cpuManager, shell.machineName, shell.config, shell.fs, shell.writeProtect, shell.workingDirectory);
        Sony35Drive      & drive   = *machine.GetRefs().floppy35Drives[0];
        std::vector<Byte>  written;



        rig.PowerOn();
        GuestRun::RunUntil (machine, [&drive] () { return drive.IsWriting(); }, kWriteCap, L"the guest starts to write the block");
        written = GuestSession::GuestBytesAt (machine, kBootBlock, BootPayloadRig::kBlockBytes);

        act (machine, manager, other);

        Assert::IsTrue (rig.GetBlock (disk, kSpareBlock) == written, L"the image has the whole block");
    }


    static void  EjectInTheMiddle (TestMachine & machine, DiskManager & manager, const std::string & other)
    {
        UNREFERENCED_PARAMETER (other);

        AssertSucceeded (manager.EjectFloppy35 (kCardSlot, 0));
        Assert::IsFalse (machine.GetRefs().floppy35Drives[0]->HasDisk());
    }


    static void  InsertInTheMiddle (TestMachine & machine, DiskManager & manager, const std::string & other)
    {
        AssertSucceeded  (manager.InsertFloppy35 (kCardSlot, 0, other));
        Assert::AreEqual (other, machine.GetRefs().floppy35Drives[0]->GetImagePath());
    }


    static void  ExitInTheMiddle (TestMachine & machine, DiskManager & manager, const std::string & other)
    {
        UNREFERENCED_PARAMETER (manager);
        UNREFERENCED_PARAMETER (other);

        Assert::IsTrue  (machine.FinishDiskWrites());
        AssertSucceeded (machine.GetRefs().floppy35Drives[0]->Flush());
    }


    TEST_METHOD (Apple35Card_AnEjectDuringAGuestWriteSavesTheWholeBlock)
    {
        CheckWholeBlockIsSaved (kpszApple35CardDevice, kpszApple35DriveDevice, EjectInTheMiddle);
    }


    TEST_METHOD (Apple35Card_AnInsertDuringAGuestWriteSavesTheWholeBlock)
    {
        CheckWholeBlockIsSaved (kpszApple35CardDevice, kpszApple35DriveDevice, InsertInTheMiddle);
    }


    TEST_METHOD (Apple35Card_AnExitDuringAGuestWriteSavesTheWholeBlock)
    {
        CheckWholeBlockIsSaved (kpszApple35CardDevice, kpszApple35DriveDevice, ExitInTheMiddle);
    }


    //  The UniDisk's processor writes the block, so the machine has to run its
    //  card too.
    TEST_METHOD (LironCard_AnEjectDuringAGuestWriteSavesTheWholeBlock)
    {
        CheckWholeBlockIsSaved (kpszLironCardDevice, kpszUniDisk35Device, EjectInTheMiddle);
    }


    //  A WOZ 2 3.5-INCH IMAGE BOOTS through the card's firmware, its tracks
    //  read from the WOZ bit streams. Only the first track is in the image.
    TEST_METHOD (Apple35Card_BootsAWoz35Image)
    {
        BootPayloadRig  rig;
        std::set<int>   omitted;
        std::string     disk;
        TestMachine   * machine = nullptr;



        for (int entry = 1; entry < Gcr35Track::kTracks * 2; entry++)
        {
            omitted.insert (entry);
        }

        disk    = rig.AddDisk (Woz35Builder::Build (BootPayloadRig::MakeMarkerDisk (BootPayloadRig::kBytes800K), omitted));
        machine = &rig.BuildWithCard ("Apple2eEnhanced", kCardSlot, kpszApple35CardDevice, { BootPayloadRig::MakeDrive (kpszApple35DriveDevice, disk) });
        Assert::IsTrue (machine->GetRefs().apple35Cards[0]->GetCardMemory().GetDrive (0).IsWoz());

        rig.PowerOn();
        rig.RunUntilDone (L"the WOZ image boots");
    }


    //  A DISKCOPY 4.2 IMAGE BOOTS on an unenhanced //e, whose ROM doesn't
    //  start a SmartPort card at power on, so PR#5 starts it. A guest write
    //  updates the image's data checksum.
    TEST_METHOD (Apple35Card_DiskCopy42OnAnUnenhancedIIe)
    {
        BootPayloadRig      rig;
        std::vector<Byte>   blocks  = MakeWritingDisk();
        std::vector<Byte>   image;
        std::vector<Byte>   after;
        std::vector<Byte>   written;
        std::string         disk;
        std::string         parseError;
        DiskCopy42Header    header;
        TestMachine       * machine = nullptr;



        header.name     = "Boot";
        header.dataSize = (uint32_t) blocks.size();
        DiskCopy42Container::Build (header, blocks, image);

        disk    = rig.AddDisk (image);
        machine = &rig.BuildWithCard ("Apple2e", kCardSlot, kpszApple35CardDevice, { BootPayloadRig::MakeDrive (kpszApple35DriveDevice, disk) });

        rig.PowerOnAndTypePr (kCardSlot);
        rig.RunUntilDone     (L"PR#5 boots the image, and the program writes a block");
        AssertSucceeded      (machine->GetRefs().apple35Cards[0]->GetCardMemory().GetDrive (0).Flush());

        AssertSucceeded (DiskCopy42Container::Parse (rig.GetFile (disk), header, after, parseError));
        Assert::IsFalse (header.isDataChecksumBad, L"the data checksum matches the written data");

        written = GuestSession::GuestBytesAt (*machine, kBootBlock, BootPayloadRig::kBlockBytes);
        Assert::IsTrue  (std::equal (written.begin(), written.end(), after.begin() + kSpareBlock * BootPayloadRig::kBlockBytes), L"the guest's write is in the image");
    }
};
