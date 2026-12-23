#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/SiderImageBuilder.h"
#include "../EmuTests/TestMachine.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Seams/InProcessByteStream.h"
#include "InMemoryCassoLinkFolder.h"
#include "SteppedByteStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockLinkRig
//
//  An emulated machine with a block device, the shim, the program and the
//  block module started in memory on a 6551, and the host on the test's thread
//  through a SteppedByteStream. UniDiskLinkRig and SiderLinkRig build the
//  machines.
//
////////////////////////////////////////////////////////////////////////////////

struct BlockLinkRig
{
    static constexpr const char *  kDiskPath = "C:\\disks\\drive.po";

    static constexpr DWORD     kLinkBaud    = 115200;
    static constexpr int       kPort        = 2;
    static constexpr int       kUniDiskSlot = 5;
    static constexpr int       kCardSlot    = 7;
    static constexpr size_t    kBlock       = 512;
    static constexpr uint32_t  kBlocks800K  = 1600;
    static constexpr uint32_t  kBlocks20MB  = 40960;

    //  ProDosSkeleton's directories and bitmap are below this block.
    static constexpr uint32_t  kFirstFree   = 64;

    //  A slot's boot of the volume's block 0, which writes kBooted.
    static constexpr Word      kBootedAt    = 0x0300;
    static constexpr Byte      kBooted      = 0x5A;
    static constexpr uint64_t  kBootCycles  = 20'000'000;

    //  The ROM's reset. With less, the //c's SmartPort firmware doesn't list
    //  its unit.
    static constexpr uint64_t  kResetCycles = 300'000;

    FakeDiskFileIo                        io;
    std::unique_ptr<TestMachine>          machine;
    std::shared_ptr<InProcessByteStream>  machineEnd;
    std::shared_ptr<InProcessByteStream>  pcEnd;
    std::shared_ptr<SteppedByteStream>    stream;
    InMemoryCassoLinkFolder               folder;
    std::unique_ptr<CassoLinkHost>        host;


    //  An empty ProDOS volume. With `random`, its free blocks below
    //  kBlocks800K are pseudo-random bytes. Block 0 writes kBooted at
    //  kBootedAt and loops.
    static std::vector<Byte>  MakeVolume (const std::string & name, bool random, uint32_t blocks = kBlocks800K)
    {
        static constexpr Byte  kBootBlock[] = { 0x01, 0xA9, kBooted, 0x8D, (Byte) kBootedAt, (Byte) (kBootedAt >> 8), 0x4C, 0x06, 0x08 };

        std::vector<Byte>  volume ((size_t) blocks * kBlock, 0);
        uint32_t           seed = 0x2468ACE;



        AssertSucceeded (ProDosSkeleton::Write (volume, name));

        for (size_t at = kFirstFree * kBlock; random && at < kBlocks800K * kBlock; at++)
        {
            seed       = seed * 1664525 + 1013904223;
            volume[at] = (Byte) (seed >> 24);
        }

        std::copy (std::begin (kBootBlock), std::end (kBootBlock), volume.begin());
        return volume;
    }


    void  AddImage (const char * path, const std::vector<Byte> & image)
    {
        io.files[path]  = image;
        io.stamps[path] = FileStamp { image.size(), 1 };
    }


    //  The machine run from power on until the block 0 of MakeVolume, booted
    //  from its first slot, writes kBooted. A SmartPort card assigns its
    //  units their numbers when it boots.
    static void  Boot (TestMachine & machine)
    {
        uint64_t  spent = 0;



        machine.PowerCycle();
        machine.GetCpu()->WriteByte (kBootedAt, 0);

        while (machine.GetCpu()->ReadByte (kBootedAt) != kBooted && spent < kBootCycles)
        {
            machine.RunCycles (SteppedByteStream::kStepCycles);
            spent += SteppedByteStream::kStepCycles;
        }

        Microsoft::VisualStudio::CppUnitTestFramework::Assert::AreEqual (kBooted, machine.GetCpu()->ReadByte (kBootedAt), L"block 0 boots");
    }

    static void  AttachVideoTiming (TestMachine & machine)
    {
        machine.SetVideoTiming (std::make_unique<VideoTiming>());
        machine.GetCpu()->SetVideoTiming (machine.GetVideoTiming());
    }


    //  The shim in memory and started on kPort's 6551.
    void  StartShim()
    {
        std::vector<Byte>  shim;



        InProcessByteStream::CreateVirtualPair (machineEnd, pcEnd);
        AssertSucceeded (machine->AttachSerialStream (kPort, machineEnd));

        stream = std::make_shared<SteppedByteStream> (*machine, pcEnd);
        host   = std::make_unique<CassoLinkHost> (stream, folder, [] () { return std::array<Byte, 4> {}; });

        AssertSucceeded (LinkProgram::BuildShim (kLinkBaud, shim));
        Write (*machine, LinkProgram::kShimAddress, shim);
        machine->GetCpu()->SetPC (LinkProgram::kShimAddress);
    }


    //  The program and the block module built for `chip` in memory, and the
    //  program run to its Ready packet, for a machine whose shim has sent
    //  one. The host's requests then load neither. `runToAPacket` drops what
    //  the machine has sent and runs it to its next packet.
    static void  EnterProgram (TestMachine & machine, LinkChip chip, const std::function<void()> & runToAPacket)
    {
        std::vector<Byte>                      program;
        std::vector<Byte>                      module;
        std::unordered_map<std::string, Word>  symbols;
        std::string                            errors;



        AssertSucceeded (LinkProgram::AssembleProgram (program, errors, chip));
        AssertSucceeded (LinkProgram::BuildBlockModule (module, chip));
        AssertSucceeded (LinkProgram::GetProgramSymbols (chip, symbols));
        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (symbols.contains ("modok"), L"the program's flag for a loaded module");

        Write (machine, LinkProgram::kProgramAddress, program);
        machine.GetCpu()->SetPC (LinkProgram::kProgramAddress);
        runToAPacket();

        Write (machine, LinkProgram::kModuleAddress, module);
        machine.GetCpu()->WriteByte (symbols["modok"], 1);
    }


    static void  Write (TestMachine & machine, Word address, const std::vector<Byte> & bytes)
    {
        for (Byte b : bytes)
        {
            machine.GetCpu()->WriteByte (address++, b);
        }
    }


    //  What the machine has sent dropped, and the machine run to its next
    //  packet.
    static void  RunToAPacket (IByteStream & stream)
    {
        static constexpr DWORD  kTimeoutMs = 2'000;

        std::array<Byte, 256>  sent;
        size_t                 count = 0;



        if (stream.GetReadableCount() > 0)
        {
            AssertSucceeded (stream.Read (sent.data(), sent.size(), 0, count));
        }

        AssertSucceeded (stream.Read (nullptr, 0, kTimeoutMs, count));
        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (stream.GetReadableCount() > 0, L"the machine sends a packet");
    }


    //  The shim run to its Ready packet, and the program and the block
    //  module started in memory.
    void  StartProgram()
    {
        StartShim();
        RunToAPacket (*stream);
        EnterProgram (*machine, LinkChip::Acia, [this] () { RunToAPacket (*stream); });
    }


    //  The block devices listed through the block module built for `chip`.
    static std::vector<CassoLinkBlockDevice>  ListDevices (CassoLinkHost & host, LinkChip chip = LinkChip::Acia)
    {
        std::vector<Byte>                  module;
        std::vector<CassoLinkBlockDevice>  devices;



        AssertSucceeded (LinkProgram::BuildBlockModule (module, chip));
        AssertSucceeded (host.EnsureModule (module));
        AssertSucceeded (host.ListBlockDevices (devices));

        return devices;
    }


    //  The one block device listed.
    static CassoLinkBlockDevice  ListOne (CassoLinkHost & host, LinkChip chip = LinkChip::Acia)
    {
        std::vector<CassoLinkBlockDevice>  devices = ListDevices (host, chip);



        Microsoft::VisualStudio::CppUnitTestFramework::Assert::AreEqual ((size_t) 1, devices.size(), L"the drive is the one block device");

        return devices[0];
    }


    //  `card` in slot 7 with the image at kDiskPath in its `device`: an
    //  HD20SC is the SCSI card's last target.
    static TestMachine::BlockCard  MakeCard (const char * card, const char * device)
    {
        std::vector<PortConfig>  ports (std::string (card) == kpszAppleScsiCardDevice ? AppleScsiCard::kTargets : 1);



        ports.back().device = device;
        ports.back().image  = kDiskPath;

        return { kCardSlot, card, ports };
    }


    //  Whether `data` is the image's blocks from `first` on.
    static bool  IsImageAt (const std::vector<Byte> & image, uint32_t first, const std::vector<Byte> & data)
    {
        return (size_t) first * kBlock + data.size() <= image.size()
            && std::equal (data.begin(), data.end(), image.begin() + (ptrdiff_t) ((size_t) first * kBlock));
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  UniDiskLinkRig
//
//  A //c with an 800K disk in a UniDisk 3.5 on its disk port, and the shim on
//  port 2. The //c's ROM 4 SmartPort firmware in slot 5 runs the UniDisk.
//
////////////////////////////////////////////////////////////////////////////////

struct UniDiskLinkRig : BlockLinkRig
{
    explicit UniDiskLinkRig (const std::vector<Byte> & disk)
    {
        std::vector<PortConfig>  diskPort (1);



        AddImage (kDiskPath, disk);

        diskPort[0].name = "disk";
        diskPort[0].chain.resize (1);
        diskPort[0].chain[0].device = kpszUniDisk35Device;
        diskPort[0].chain[0].image  = kDiskPath;

        machine = std::make_unique<TestMachine> ("Apple2c", diskPort, io);
        AttachVideoTiming (*machine);
        machine->PowerCycle();
        machine->RunCycles (kResetCycles);
        StartProgram();
    }


    //  With nothing on the disk port, and nothing booted.
    UniDiskLinkRig()
    {
        machine = std::make_unique<TestMachine> ("Apple2c", std::vector<PortConfig>(), io);
        AttachVideoTiming (*machine);
        machine->PowerCycle();
        StartProgram();
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  SiderLinkRig
//
//  An enhanced //e with a hard disk card in slot 7 over an in-memory drive
//  image, and the shim on a Super Serial Card in slot 2. The card has no
//  firmware, since the shim drives its 6551 directly.
//
////////////////////////////////////////////////////////////////////////////////

struct SiderLinkRig : BlockLinkRig
{
    //  MakeDrive's partitions and alternate tracks.
    static constexpr size_t  kPartitions      = 5;
    static constexpr Byte    kAlternateTracks = 1;

    std::vector<CassoLinkBlockDevice>  devices;


    static void  EnableSerialCard (MachineConfig & config, MachineBuildServices &)
    {
        for (SlotConfig & slot : config.slots)
        {
            if (slot.device == kpszSuperSerialCardDevice)
            {
                slot.slot           = kPort;
                slot.enabled        = true;
                slot.firmwareStatus = SlotFirmwareStatus::Missing;
                slot.ports.clear();
            }
        }
    }


    //  A DOS 3.3 volume of each size, a CP/M volume of 1K blocks at track
    //  104, ProDOS drive 1 at track 110 and Pascal unit 1 at track 140.
    static std::vector<Byte>  MakeDrive()
    {
        SiderDriveDescription  drive;
        std::vector<Byte>      bytes;



        drive.alternateTracks     = kAlternateTracks;
        drive.smallDosVolumes     = 1;
        drive.largeDosVolumes     = 1;
        drive.prodosFirstTrack    = { 110, 0 };
        drive.prodosBlocks        = { 400, 0 };
        drive.pascalFirstTrack[0] = 140;
        drive.pascalBlocks[0]     = 200;

        drive.cpm[0].isPresent = true;
        drive.cpm[0].spt       = 64;
        drive.cpm[0].bsh       = 3;
        drive.cpm[0].blm       = 7;
        drive.cpm[0].exm       = 0;
        drive.cpm[0].dsm       = 31;
        drive.cpm[0].drm       = 63;
        drive.cpm[0].al0       = 0xC0;
        drive.cpm[0].off       = 104;

        AssertSucceeded (SiderImageBuilder::Build (drive, bytes));
        Microsoft::VisualStudio::CppUnitTestFramework::Assert::AreEqual ((size_t) BlockDeviceMedia::kSider20MbBlocks * kBlock, bytes.size());

        return bytes;
    }


    explicit SiderLinkRig (const std::vector<Byte> & drive, const char * card = kpszSiderCardDevice, const char * device = kpszSider20Device)
    {
        AddImage (kDiskPath, drive);

        machine = std::make_unique<TestMachine> ("Apple2eEnhanced", TestMachine::Slots::AsShipped, std::vector<TestMachine::BlockCard> { MakeCard (card, device) }, io, EnableSerialCard);
        AttachVideoTiming (*machine);

        if (std::string (card) == kpszAppleScsiCardDevice)
        {
            Boot (*machine);
        }
        else
        {
            machine->PowerCycle();
            machine->RunCycles (kResetCycles);
        }

        StartProgram();
        devices = ListDevices (*host);
    }


    std::vector<Byte> &  GetImage() { return io.files[kDiskPath]; }


    const CassoLinkBlockDevice &  GetWholeDrive()
    {
        auto  found = std::find_if (devices.begin(), devices.end(), [] (const CassoLinkBlockDevice & d) { return d.kind == CassoLinkBlockDevice::kWholeDriveKind; });



        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (found != devices.end(), L"the slot has a whole-drive unit");
        return *found;
    }


    //  Blocks of the whole drive.
    std::vector<Byte>  Read (uint32_t first, Byte count, bool verify = false)
    {
        std::vector<Byte>  data;
        CassoLinkStatus    status;



        AssertSucceeded (host->ReadBlocks (GetWholeDrive(), first, count, verify, data, status));
        Microsoft::VisualStudio::CppUnitTestFramework::Assert::AreEqual ((Byte) 0, status.error, TextEncoding::NarrowToWide (CassoLinkHost::DescribeBlockError (status.error, first + status.done)).c_str());
        Microsoft::VisualStudio::CppUnitTestFramework::Assert::AreEqual (count, status.done);
        return data;
    }
};