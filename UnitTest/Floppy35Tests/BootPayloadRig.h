#pragma once

#include "Pch.h"

#include "BootProgram.h"
#include "../EhmTestHelper.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/GuestRun.h"
#include "../EmuTests/KeystrokeInjector.h"
#include "../EmuTests/TestMachine.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Machines/Apple2/Common/NibbleFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BootPayloadRig
//
//  A machine with in-memory disks, for a test that boots a BootProgram
//  program: a card and its drives in a slot, or the drives on the //c's or
//  the //c Plus's disk port, and a 5.25-inch disk in slot 6.
//
//  Add the disks, build the machine, start it, and run it until the program
//  ends.
//
////////////////////////////////////////////////////////////////////////////////

class BootPayloadRig
{
public:

    static constexpr size_t    kBlockBytes = BlockDeviceMedia::kBlockBytes;
    static constexpr size_t    kBytes800K  = 1600 * kBlockBytes;
    static constexpr size_t    kBytes140K  = NibbleFormat::kImageByteSize;
    static constexpr uint64_t  kBootCap    = 10'000'000ULL;


    //  An 800K or 140K disk whose program only writes a marker.
    static std::vector<Byte>  MakeMarkerDisk (size_t bytes, Byte marker = BootProgram::kMarker)
    {
        return BootProgram::MakeBootDisk (BootProgram().Finish (marker), bytes);
    }


    //  Adds a disk's file, and returns its path.
    std::string  AddDisk (const std::vector<Byte> & image)
    {
        std::string  path = std::format ("C:\\disks\\{}.po", m_io.files.size() + 1);



        m_io.files[path]  = image;
        m_io.stamps[path] = FileStamp { image.size(), 1 };

        return path;
    }


    const std::vector<Byte> &  GetFile (const std::string & path) { return m_io.files[path]; }


    std::vector<Byte>  GetBlock (const std::string & path, size_t block)
    {
        const std::vector<Byte>  & file = m_io.files[path];



        return std::vector<Byte> (file.begin() + (ptrdiff_t) (block * kBlockBytes), file.begin() + (ptrdiff_t) ((block + 1) * kBlockBytes));
    }


    static PortConfig  MakeDrive (const char * device, const std::string & image = {})
    {
        PortConfig  drive;



        drive.device = device;
        drive.image  = image;

        return drive;
    }


    //  A slotted machine with a card in `slot` and nothing else, or nothing
    //  else but the Disk II.
    TestMachine &  BuildWithCard (const char * machineId, int slot, const char * card, const std::vector<PortConfig> & drives, bool hasDisk2 = false)
    {
        std::vector<TestMachine::BlockCard>  cards = { { slot, card, drives } };



        m_machine = std::make_unique<TestMachine> (machineId, hasDisk2 ? TestMachine::Slots::DiskOnly : TestMachine::Slots::Empty, cards, m_io);
        AssertDisksAttached();

        return *m_machine;
    }


    //  A //c with `chain` on its disk port, or a //c Plus with it and
    //  `internalImage` in the internal drive.
    TestMachine &  BuildWithDiskPort (const char * machineId, const std::string & internalImage, const std::vector<PortConfig> & chain)
    {
        std::vector<PortConfig>  ports (2);



        ports[0]       = MakeDrive (kpszApple35DriveDevice, internalImage);
        ports[0].name  = "internal";
        ports[1].name  = "disk";
        ports[1].chain = chain;

        return BuildWithPorts (machineId, ports);
    }


    TestMachine &  BuildWithPorts (const char * machineId, const std::vector<PortConfig> & ports)
    {
        m_machine = std::make_unique<TestMachine> (machineId, ports, m_io);
        AssertDisksAttached();

        return *m_machine;
    }


    void  MountFloppy (const std::vector<Byte> & image, int drive = 0)
    {
        AssertSucceeded (m_machine->GetDiskStore().MountFromBytes (6, drive, std::format ("{}.dsk", drive + 1), DiskFormat::Dsk, image));
    }


    void  PowerOn()
    {
        m_machine->PowerCycle();
    }


    //  Power on to BASIC, then PR#slot: how a card starts on a ][+ or an
    //  unenhanced //e, whose ROMs don't start a SmartPort card at power on.
    void  PowerOnAndTypePr (int slot)
    {
        constexpr uint64_t  kNoSettling = 1;

        std::string  line  = std::format ("PR#{}", slot);
        size_t       typed = 0;



        PowerOn();
        GuestRun::RunUntilText (*m_machine, "]", kBootCap, L"the machine stops at BASIC");
        typed = KeystrokeInjector::InjectLine (*m_machine, line, kNoSettling);

        Assert::AreEqual (line.size() + 1, typed, L"BASIC reads the line and the Return");
    }


    //  Runs until the program ends, with its marker in memory.
    uint64_t  RunUntilDone (const std::wstring & what, Byte marker = BootProgram::kMarker, Word idleAddress = BootProgram().GetIdleAddress())
    {
        MemoryBus  & bus   = m_machine->GetMemoryBus();
        uint64_t     spent = GuestRun::RunUntil (*m_machine, [this, idleAddress] () { return BootProgram::IsIdleAt (m_machine->GetCpu()->GetPC(), idleAddress); }, kBootCap, what);
        Byte         error = bus.ReadByte (BootProgram::kErrorAddress);



        Assert::AreEqual<int> (0,      bus.ReadByte (BootProgram::kFailureAddress), std::format (L"{}: a call returns error ${:02X}", what, error).c_str());
        Assert::AreEqual      (marker, bus.ReadByte (BootProgram::kMarkerAddress),  what.c_str());

        return spent;
    }


private:

    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;


    void  AssertDisksAttached()
    {
        Assert::IsTrue (m_machine->GetStorage().GetBlockMediaProblems().empty(), L"every disk is in its drive");
    }


    //  The machine is destroyed first, while the files its disks are written
    //  to exist.
    FakeDiskFileIo                m_io;
    std::unique_ptr<TestMachine>  m_machine;
};
