#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "ApplesoftTokenizer.h"
#include "CommandLineOptions.h"
#include "FakeDiskFileIo.h"
#include "FixtureProvider.h"
#include "GuestRun.h"
#include "GuestSession.h"
#include "TestMachine.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/BlockDevice/ProFileCard.h"
#include "Devices/Disk/DiskCommandRunner.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"





////////////////////////////////////////////////////////////////////////////////
//
//  GuestProgramRig
//
//  Small DOS 3.3 and ProDOS disks that boot into a test's Applesoft program.
//  The operating systems are the ones on the committed Merlin Pro disks. The
//  program ends by storing a signature in memory, so a test runs only as
//  long as its program does and types nothing.
//
////////////////////////////////////////////////////////////////////////////////

class GuestProgramRig
{
public:
    static constexpr const char *  kDos33Fixture  = "Disks/Merlin-proDos2.23.dsk";
    static constexpr const char *  kProDosFixture = "Disks/Merlin-proProdos2.33-b.dsk";
    static constexpr const char *  kVolumeName    = "GUEST";
    static constexpr const char *  kImagePath     = "C:\\disks\\guest.dsk";
    static constexpr const char *  kHostFile      = "C:\\build\\prog.bin";

    //  Applesoft that stores the signature, and the two bytes it stores.
    static constexpr const char *  kSign             = "POKE 768,90: POKE 769,165";
    static constexpr Word          kSignatureAddress = 0x0300;
    static constexpr Byte          kSignatureFirst   = 0x5A;
    static constexpr Byte          kSignatureSecond  = 0xA5;

    static constexpr uint64_t  kBootCap = 20'000'000ULL;


    static std::vector<Byte>  OpenFixture (const char * path)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  bytes;



        AssertSucceeded  (fixtures.OpenFixture (path, bytes));
        Assert::AreEqual (GuestSession::kImageBytes, bytes.size(), L"the fixture is a whole 5.25-inch image");

        return bytes;
    }


    //  A formatted disk with DOS 3.3 and no files. Its DOS runs HELLO.
    static std::vector<Byte>  MakeDos33Disk()
    {
        std::vector<Byte>  image (NibbleFormat::kImageByteSize);



        AssertSucceeded (Dos33Skeleton::Write      (image, NibbleFormat::kDefaultVolume));
        AssertSucceeded (Dos33Skeleton::InstallDos (image, OpenFixture (kDos33Fixture)));

        return image;
    }


    //  A formatted disk with PRODOS and BASIC.SYSTEM, which runs STARTUP.
    static std::vector<Byte>  MakeProDosDisk()
    {
        std::vector<Byte>  image (NibbleFormat::kImageByteSize);



        AssertSucceeded (ProDosSkeleton::Write       (image, kVolumeName));
        AssertSucceeded (ProDosSkeleton::InstallBoot (image, OpenFixture (kProDosFixture)));

        return image;
    }


    static std::vector<Byte>  Tokenize (const std::string & listing)
    {
        std::vector<Byte>      bytes;
        ApplesoftListingError  error;



        AssertSucceeded (ApplesoftTokenizer::Tokenize (listing, bytes, error), L"the listing tokenizes");

        return bytes;
    }


    static void  WriteDos33Basic (std::vector<Byte> & ioImage, const char * name, const std::string & listing)
    {
        FilePayload        payload;
        std::vector<Byte>  next;



        payload.bytes = Tokenize (listing);
        payload.type  = Dos33Volume::kTypeApplesoft;

        AssertSucceeded (Dos33Volume (ioImage).Write (FilePath::Parse (name), payload, next));
        ioImage = std::move (next);
    }


    static void  WriteProDosBasic (std::vector<Byte> & ioImage, const char * name, const std::string & listing)
    {
        constexpr Word  kProgramStart = 0x0801;

        FilePayload        payload;
        std::vector<Byte>  next;



        payload.bytes      = Tokenize (listing);
        payload.type       = ProDosVolume::kTypeBasic;
        payload.auxType    = kProgramStart;
        payload.hasAuxType = true;

        AssertSucceeded (ProDosVolume (ioImage).Write (FilePath::Parse (name), payload, next));
        ioImage = std::move (next);
    }


    //  Runs `disk put` over the image. The host file has no time, so the
    //  placed file has no date.
    static void  Put (std::vector<Byte> & ioImage, const std::vector<Byte> & hostBytes, const CommandLineOptions::DiskOptions & what)
    {
        FakeDiskFileIo     io;
        CommandLineOptions options;
        DiskCommandResult  result;



        options.subcommand     = CommandLineOptions::Subcommand::Disk;
        options.disk           = what;
        options.disk.command   = CommandLineOptions::DiskOptions::Command::Put;
        options.disk.imagePath = kImagePath;
        options.disk.hostFile  = kHostFile;

        io.files[kHostFile]  = hostBytes;
        io.stamps[kHostFile] = FileStamp { hostBytes.size(), 0 };

        result = RunCommand (io, options, ioImage);
        Assert::AreEqual (DiskCommandResult::kClean, result.exitStatus, TextEncoding::NarrowToWide (result.diagnostics).c_str());
        Assert::AreEqual (std::string(), result.diagnostics, L"with no complaint");
    }


    //  Runs `disk boot` over the image.
    static void  SetStartup (std::vector<Byte> & ioImage, const char * name)
    {
        FakeDiskFileIo      io;
        CommandLineOptions  options;
        DiskCommandResult   result;



        options.subcommand     = CommandLineOptions::Subcommand::Disk;
        options.disk.command   = CommandLineOptions::DiskOptions::Command::Boot;
        options.disk.imagePath = kImagePath;
        options.disk.path      = name;

        result = RunCommand (io, options, ioImage);
        Assert::AreEqual (DiskCommandResult::kClean, result.exitStatus, TextEncoding::NarrowToWide (result.diagnostics).c_str());
    }


    //  Mounts a DOS 3.3 disk and starts its DOS already in memory, at the
    //  point where the boot has read it, in half of the cycles a whole boot
    //  takes. DOS then sets itself up and runs the greeting off the disk. For
    //  a test whose subject is a command and not the boot.
    static void  StartDos33 (MachineHost & host, const std::vector<Byte> & image)
    {
        //  Track 0's sectors 0 to 9 are DOS's boot code and RWTS, and the rest
        //  of DOS follows the relocator from sector 12.
        constexpr Word    kBootPage      = 0xB600;
        constexpr size_t  kBootBytes     = 0x0A00;
        constexpr Word    kDosPage       = 0x9D00;
        constexpr size_t  kDosAt         = 0x0C00;

        //  The boot code's entry, its call that reads DOS, and the instruction
        //  after that call.
        constexpr Word    kBootEntry     = 0xB700;
        constexpr Word    kReadDos       = 0xB738;
        constexpr Word    kAfterReadDos  = 0xB73B;

        constexpr Word    kStub          = 0x0300;
        constexpr Byte    kStubCode[]    = { 0xA2, 0x60,                       //  LDX #$60, slot 6
                                             0x4C, 0x00, kBootEntry >> 8 };    //  JMP $B700



        GuestSession::Mount (host, image);
        RunToBootRom        (host);
        WriteMemory         (host, kBootPage, std::span<const Byte> (image).first (kBootBytes));
        WriteMemory         (host, kDosPage,  std::span<const Byte> (image).subspan (kDosAt, kBootPage - kDosPage));
        WriteMemory         (host, kStub,     kStubCode);

        host.GetCpu()->SetPC (kStub);
        StepUntil (host, [&host] () { return host.GetCpu()->GetPC() == kReadDos; }, L"DOS's boot code runs");
        host.GetCpu()->SetPC (kAfterReadDos);
    }


    //  The same for a ProDOS disk: PRODOS is in memory where the disk's boot
    //  block puts it, with the unit it was read from, and the kernel loads
    //  BASIC.SYSTEM off the disk.
    static void  StartProDos (MachineHost & host, const std::vector<Byte> & image)
    {
        constexpr Word  kKernel     = 0x2000;
        constexpr Word  kBootUnit   = 0x0043;
        constexpr Byte  kSlot6[]    = { 0x60 };

        FilePayload  kernel;



        AssertSucceeded (ProDosVolume (image).Read (FilePath::Parse ("PRODOS"), kernel));

        GuestSession::Mount (host, image);
        RunToBootRom        (host);
        WriteMemory         (host, kKernel,   kernel.bytes);
        WriteMemory         (host, kBootUnit, kSlot6);

        host.GetCpu()->SetPC (kKernel);
    }


    static bool  HasSignature (MachineHost & host)
    {
        std::vector<Byte>  bytes = GuestSession::GuestBytesAt (host, kSignatureAddress, 2);



        return bytes[0] == kSignatureFirst && bytes[1] == kSignatureSecond;
    }


    static uint64_t  RunUntilSigned (MachineHost & host, const std::wstring & what)
    {
        return GuestRun::RunUntil (host, [&host] () { return HasSignature (host); }, kBootCap, what);
    }


    //  Presses each key once the guest has read the one before.
    static void  Type (MachineHost & host, const std::string & keys)
    {
        constexpr uint64_t  kKeyCap   = 5'000'000ULL;
        constexpr uint64_t  kKeySlice = 1'000ULL;

        const auto  isRead = [&host] () { return host.GetRefs().keyboard->IsStrobeClear(); };



        for (char key : keys)
        {
            GuestRun::RunUntil (host, isRead, kKeyCap, L"the guest reads the last key", kKeySlice);
            host.GetRefs().keyboard->PressKey (static_cast<Byte> (key));
        }

        GuestRun::RunUntil (host, isRead, kKeyCap, L"the guest reads the last key", kKeySlice);
    }


    static std::vector<std::string>  GetRows (MachineHost & host)
    {
        std::vector<std::string>  rows;



        GuestSession::CollectRows (host, rows);

        return rows;
    }


private:
    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;


    static void  WriteMemory (MachineHost & host, Word address, std::span<const Byte> bytes)
    {
        for (Byte value : bytes)
        {
            host.GetMemoryBus().WriteByte (address++, value);
        }
    }


    //  Runs until the monitor's reset jumps to the disk controller's ROM, so
    //  the text screen and the soft switches are as a boot has them.
    static void  RunToBootRom (MachineHost & host)
    {
        constexpr Word  kPageMask    = 0xFF00;
        constexpr Word  kBootRomPage = 0xC600;



        StepUntil (host, [&host] () { return (host.GetCpu()->GetPC() & kPageMask) == kBootRomPage; }, L"the reset starts the disk in slot 6");
    }


    static void  StepUntil (MachineHost & host, const std::function<bool()> & isDone, const wchar_t * what)
    {
        constexpr uint64_t  kStepCap = 5'000'000ULL;

        uint64_t  spent = 0;
        bool      isMet = isDone();



        host.GetCpu()->EnableTrace (0);

        while (!isMet && spent < kStepCap)
        {
            spent += host.GetRunner().StepOne();
            isMet  = isDone();
        }

        Assert::IsTrue (isMet, what);
    }


    static DiskCommandResult  RunCommand (FakeDiskFileIo & io, const CommandLineOptions & options, std::vector<Byte> & ioImage)
    {
        DiskCommandResult  result;



        io.files[kImagePath]  = ioImage;
        io.stamps[kImagePath] = FileStamp { ioImage.size(), 1 };

        {
            DiskCommandRunner  runner (io);

            result = runner.Run (options);
        }

        Assert::IsTrue (io.HasNoTemporaryFiles(), L"a commit has no temporary file");
        ioImage = io.files[kImagePath];

        return result;
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  GuestHardDisk
//
//  An enhanced //e with a 140K ProDOS volume on a ProFile in slot 7. ProDOS
//  boots from it in a fifth of the cycles a Disk II takes, so it is for a test
//  whose subject is ProDOS and not the drive. A ProFile doesn't mount an image
//  the size of a floppy disk, so the image has one more block than the volume.
//
////////////////////////////////////////////////////////////////////////////////

class GuestHardDisk
{
public:
    explicit GuestHardDisk (const std::vector<Byte> & dosOrderImage)
    {
        constexpr int  kSlot = 7;

        std::vector<PortConfig>  ports  (1);
        std::vector<Byte>        blocks ((ProDosSkeleton::kTotalBlocks + 1) * BlockDeviceMedia::kBlockBytes);



        for (size_t at = 0; at < dosOrderImage.size(); at++)
        {
            blocks[at] = dosOrderImage[ProDosSkeleton::GetBlockByteOffset ((int) (at / BlockDeviceMedia::kBlockBytes), at % BlockDeviceMedia::kBlockBytes)];
        }

        m_io.files[kPath]  = blocks;
        m_io.stamps[kPath] = FileStamp { blocks.size(), 1 };

        ports[0].device = kpszProFile5Device;
        ports[0].image  = kPath;

        m_machine = std::make_unique<TestMachine> ("Apple2eEnhanced", TestMachine::Slots::Empty,
                                                   std::vector<TestMachine::BlockCard> { { kSlot, kpszProFileCardDevice, ports } }, m_io);
        m_machine->PowerCycle();
    }


    TestMachine & GetMachine() { return *m_machine; }


    //  The volume as it is on the drive now, in the DOS sector order that
    //  ProDosVolume reads a 140K image in.
    std::vector<Byte>  ReadVolume()
    {
        BlockDeviceMedia   & media = m_machine->GetRefs().proFileCards[0]->GetDrive().GetMedia();
        std::vector<Byte>    image (NibbleFormat::kImageByteSize);
        std::vector<Byte>    block (BlockDeviceMedia::kBlockBytes);



        for (int at = 0; at < ProDosSkeleton::kTotalBlocks; at++)
        {
            AssertSucceeded (media.ReadBlock ((uint32_t) at, block));

            for (size_t i = 0; i < block.size(); i++)
            {
                image[ProDosSkeleton::GetBlockByteOffset (at, i)] = block[i];
            }
        }

        return image;
    }


private:
    static constexpr const char *  kPath = "C:\\disks\\guest.hdv";

    FakeDiskFileIo                m_io;
    std::unique_ptr<TestMachine>  m_machine;
};
