#include "Pch.h"

#include "EhmTestHelper.h"
#include "EmulatorLink.h"
#include "CassoLink/BlockLinkRig.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Floppy35/Apple2cSmartPort.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "Devices/Floppy35/UniDisk35Drive.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Shell/MachineRefs.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockScenarioTests
//
//  The block module on an emulated //c with a UniDisk 3.5 on its disk port:
//  the unit listed with its size and volume, its blocks read, written and
//  verified on the Apple, and its disk ejected and inserted. The disk is
//  UniDiskLinkRig's, a ProDOS volume with random bytes in its free blocks.
//  One test has nothing on the disk port, right after a floppy read. Each
//  test takes about a second or more in a Debug build, so none is in
//  UnitTest.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkBlockScenarioTests)
{
public:

    static constexpr size_t        kBlock      = BlockLinkRig::kBlock;
    static constexpr uint32_t      kBlocks     = BlockLinkRig::kBlocks800K;
    static constexpr const char *  kVolume     = "LINKDISK";
    static constexpr Byte          kKind35Disk = 1;



    static std::vector<Byte>  MakeDisk() { return BlockLinkRig::MakeVolume (kVolume, true); }



    static Sony35Drive &  GetMechanism (UniDiskLinkRig & rig)
    {
        return rig.machine->GetRefs().apple2cSmartPort->GetPort().GetDrive (0).GetMechanism();
    }



    //  The disk ejected, and the machine run until the mechanism has no disk.
    static void  Eject (UniDiskLinkRig & rig, const CassoLinkBlockDevice & device)
    {
        CassoLinkStatus  status;



        AssertSucceeded (rig.host->EjectDisk (device, status));
        Assert::AreEqual ((Byte) 0, status.error);

        for (int i = 0; i < 100 && GetMechanism (rig).HasDisk(); i++)
        {
            rig.machine->GetRunner().RunCycles (SteppedByteStream::kStepCycles);
        }

        Assert::IsFalse (GetMechanism (rig).HasDisk(), L"The CONTROL call ejects the disk");
    }



    //  fn once the machine has run `steps` frames into the next request.
    static void  After (UniDiskLinkRig & rig, int steps, std::function<void()> fn)
    {
        auto  left = std::make_shared<int> (steps);



        rig.stream->SetStepHook ([left, fn] () { if (*left > 0 && --*left == 0) { fn(); } });
    }



    TEST_METHOD (TheUniDisk_IsListedWithItsSizeAndVolume)
    {
        UniDiskLinkRig        rig (MakeDisk());
        CassoLinkBlockDevice  device = BlockLinkRig::ListOne (*rig.host);



        Assert::AreEqual ((Byte) BlockLinkRig::kUniDiskSlot, device.slot);
        Assert::AreEqual ((Byte) 1, device.unit);
        Assert::IsTrue   (device.isSmartPort);
        Assert::AreEqual (kBlocks, device.blocks);
        Assert::AreEqual (kKind35Disk, device.kind);
        Assert::AreEqual (std::string (kVolume), device.volume);
        Assert::AreEqual ((Byte) 19, device.runBlocks);
    }



    TEST_METHOD (Eject_EjectsTheDisk_AndItsReadsFailWithNoDisk)
    {
        UniDiskLinkRig        rig (MakeDisk());
        CassoLinkBlockDevice  device = BlockLinkRig::ListOne (*rig.host);
        std::vector<Byte>     data;
        CassoLinkStatus       status;



        Eject (rig, device);

        AssertSucceeded (rig.host->ReadBlocks (device, 0, 1, false, data, status));
        Assert::AreEqual (CassoLinkHost::kBlockOffline, status.error);
    }



    //  The first unit is one the SmartPort doesn't have, whose STATUS fails,
    //  and the second is the UniDisk, empty until its disk is inserted.
    TEST_METHOD (WaitForADiskOrAKey_EndsWhenADiskIsInsertedInTheSecondUnit)
    {
        UniDiskLinkRig        rig (MakeDisk());
        CassoLinkBlockDevice  device = BlockLinkRig::ListOne (*rig.host);
        CassoLinkBlockDevice  absent = device;
        Byte                  key    = 0;
        Byte                  unit   = 0;



        absent.unit = 2;
        Eject (rig, device);

        After (rig, 5, [&rig] ()
        {
            std::wstring  error;

            AssertSucceeded (GetMechanism (rig).Insert (rig.io, BlockLinkRig::kDiskPath, {}, error));
        });

        AssertSucceeded (rig.host->WaitForDiskOrKey ({ absent, device }, { "Put in a disk" }, key, unit));

        Assert::AreEqual ((Byte) 2, unit);
        Assert::AreEqual (CassoLinkCodec::kKeyNone, key);
    }



    //  A request longer than the module's run is read in runs, each verified
    //  on the Apple, and its blocks are the disk's, in order.
    TEST_METHOD (ARequestOfSeveralRuns_IsReadAsTheDiskHasIt)
    {
        static constexpr uint32_t  kFirst = 740;     // across track 31's end into track 32
        static constexpr Byte      kCount = 21;

        std::vector<Byte>      disk   = MakeDisk();
        UniDiskLinkRig         rig (disk);
        CassoLinkBlockDevice   device = BlockLinkRig::ListOne (*rig.host);
        std::vector<Byte>      data;
        CassoLinkStatus        status;



        Assert::IsTrue (kCount > device.runBlocks, L"the request is longer than a run");

        for (bool verify : { false, true })
        {
            AssertSucceeded (rig.host->ReadBlocks (device, kFirst, kCount, verify, data, status));

            Assert::AreEqual ((Byte) 0, status.error);
            Assert::AreEqual (kCount, status.done);
            Assert::IsTrue   (data.size() == kCount * kBlock && std::equal (data.begin(), data.end(), disk.begin() + (ptrdiff_t) (kFirst * kBlock)));
        }
    }



    //  A read past the disk's end fails at its first block past the end,
    //  after the blocks before it in the run are sent.
    TEST_METHOD (ABlockThatFailsInARun_EndsTheReadAfterTheBlocksBeforeIt)
    {
        static constexpr uint32_t  kFirst = kBlocks - 1;
        static constexpr Byte      kCount = 2;

        std::vector<Byte>      disk   = MakeDisk();
        UniDiskLinkRig         rig (disk);
        CassoLinkBlockDevice   device = BlockLinkRig::ListOne (*rig.host);
        std::vector<Byte>      data;
        CassoLinkStatus        status;



        AssertSucceeded (rig.host->ReadBlocks (device, kFirst, kCount, false, data, status));

        Assert::AreNotEqual ((Byte) 0, status.error);
        Assert::AreEqual    ((Byte) 1, status.done);
        Assert::IsTrue      (data.size() == kBlock && std::equal (data.begin(), data.end(), disk.begin() + (ptrdiff_t) (kFirst * kBlock)));
    }



    //  A //c with no memory card, right after a floppy read, as a session
    //  lists its block devices: the list is empty, and the RAM disk firmware
    //  in slot 4 isn't called. The floppy's motor runs on after the read,
    //  and the SmartPort firmware in slot 5 loops until it stops. The RAM
    //  disk firmware's first call formats the RAM disk, and with no card the
    //  format loops on the card's registers, which read as the screen's
    //  bytes, so whether it ends depends on the cycle it starts on.
    TEST_METHOD (AfterAFloppyRead_TheBlockDevicesAreListed_AndTheRamDiskIsPassedOver)
    {
        static constexpr Byte  kSectors[]    = { 0 };
        static constexpr Byte  kVolumeNumber = 254;
        static constexpr Word  kRamReady     = 0x077C;
        static constexpr Byte  kSetUp        = 0xA5;

        UniDiskLinkRig                     rig;
        std::vector<Byte>                  floppy (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>                  data;
        std::vector<CassoLinkBlockDevice>  devices;
        CassoLinkStatus                    status;



        AssertSucceeded (Dos33Skeleton::Write (floppy, kVolumeNumber));
        AssertSucceeded (rig.machine->GetDiskStore().MountFromBytes (6, 0, "floppy.dsk", DiskFormat::Dsk, floppy));
        AssertSucceeded (rig.host->ReadSectors (1, 0, kSectors, data, status));
        Assert::AreEqual ((Byte) 0, status.error);

        devices = BlockLinkRig::ListDevices (*rig.host);

        Assert::AreEqual    ((size_t) 0, devices.size());
        Assert::AreNotEqual (kSetUp, rig.machine->GetCpu()->ReadByte (kRamReady), L"The RAM disk firmware was called");
    }



    //  Where the Apple's cycles go while it reads blocks, by routine, for
    //  work on the read's speed. It measures rather than checks, so it runs
    //  only with CASSO_PROFILE_BLOCKS set. The profile is written to the
    //  test's output and to CassoBlockProfile.txt in the temporary folder.
    TEST_METHOD (BlockReads_AreProfiled)
    {
        static constexpr Byte      kRun   = 32;
        static constexpr uint32_t  kRuns  = 4;
        static constexpr size_t    kShown = 30;

        std::vector<Byte>                              disk;
        std::unique_ptr<UniDiskLinkRig>                rig;
        CassoLinkBlockDevice                           device;
        std::unordered_map<Word, uint64_t>             profile;
        std::unordered_map<std::string, Word>          programSymbols;
        std::unordered_map<std::string, Word>          moduleSymbols;
        std::map<Word, std::string>                    names;
        std::map<std::string, uint64_t>                byRoutine;
        std::vector<std::pair<uint64_t, std::string>>  ranked;
        uint64_t                                       total          = 0;
        uint32_t                                       blocks         = kRun * kRuns;
        std::string                                    report;



        if (EmulatorLink::GetSetting ("CASSO_PROFILE_BLOCKS").empty())
        {
            Logger::WriteMessage ("NOT RUN: set CASSO_PROFILE_BLOCKS to profile block reads\n");
            return;
        }

        disk   = MakeDisk();
        rig    = std::make_unique<UniDiskLinkRig> (disk);
        device = BlockLinkRig::ListOne (*rig->host);

        AssertSucceeded (LinkProgram::GetProgramSymbols (LinkChip::Acia, programSymbols));
        AssertSucceeded (LinkProgram::GetBlockModuleSymbols (LinkChip::Acia, moduleSymbols));

        for (const auto & [name, address] : programSymbols)
        {
            if (address >= LinkProgram::kProgramAddress && address < LinkProgram::kZeroPageSave)
            {
                names[address] = name;
            }
        }

        for (const auto & [name, address] : moduleSymbols)
        {
            if (!name.starts_with ("p_") && address >= LinkProgram::kModuleAddress && address < LinkProgram::kModuleAddress + LinkProgram::kModuleLimit)
            {
                names[address] = "module " + name;
            }
        }

        rig->stream->SetProfile (&profile);

        for (uint32_t run = 0; run < kRuns; run++)
        {
            std::vector<Byte>  data;
            CassoLinkStatus    status;

            AssertSucceeded (rig->host->ReadBlocks (device, BlockLinkRig::kFirstFree + run * kRun, kRun, false, data, status));
            Assert::AreEqual (kRun, status.done);
        }

        rig->stream->SetProfile (nullptr);

        for (const auto & [pc, cycles] : profile)
        {
            std::string  routine;
            bool         named = (pc >= LinkProgram::kProgramAddress && pc < LinkProgram::kZeroPageSave)
                              || (pc >= LinkProgram::kModuleAddress && pc < LinkProgram::kModuleAddress + LinkProgram::kModuleLimit);
            auto         at    = names.upper_bound (pc);

            if (named && at != names.begin())
            {
                routine = std::prev (at)->second;
            }
            else if (pc >= LinkProgram::kShimAddress && pc < LinkProgram::kShimAddress + LinkProgram::kShimLimit)
            {
                routine = "shim";
            }
            else if (pc >= 0xC100 && pc < 0xD000)
            {
                routine = "slot firmware";
            }
            else if (pc >= 0xD000)
            {
                routine = "ROM";
            }
            else
            {
                routine = std::format ("page ${:02X}", pc >> 8);
            }

            byRoutine[routine] += cycles;
            total              += cycles;
        }

        for (const auto & [routine, cycles] : byRoutine)
        {
            ranked.emplace_back (cycles, routine);
        }

        std::sort (ranked.rbegin(), ranked.rend());

        report = std::format ("{} blocks, {} cycles, {} cycles a block\n", blocks, total, total / blocks);

        for (size_t i = 0; i < ranked.size() && i < kShown; i++)
        {
            report += std::format ("{:>9} a block  {:5.1f}%  {}\n", ranked[i].first / blocks, 100.0 * (double) ranked[i].first / (double) total, ranked[i].second);
        }

        Logger::WriteMessage (report.c_str());
        std::ofstream (std::filesystem::temp_directory_path() / "CassoBlockProfile.txt") << report;
    }



    TEST_METHOD (Blocks_AreWrittenVerified_AndReadBack)
    {
        static constexpr uint32_t  kFirst = BlockLinkRig::kFirstFree;
        static constexpr size_t    kCount = 1;

        std::vector<Byte>      disk   = MakeDisk();
        UniDiskLinkRig         rig (disk);
        CassoLinkBlockDevice   device = BlockLinkRig::ListOne (*rig.host);
        std::vector<Byte>      written (kCount * kBlock);
        std::vector<Byte>      read;
        CassoLinkStatus        status;



        for (size_t at = 0; at < written.size(); at++)
        {
            written[at] = (Byte) (0xA5 ^ at ^ (at >> 9));
        }

        AssertSucceeded (rig.host->WriteBlocks (device, kFirst, written, true, status));
        Assert::AreEqual ((Byte) 0, status.error, TextEncoding::NarrowToWide (CassoLinkHost::DescribeBlockError (status.error, kFirst + status.done)).c_str());
        Assert::AreEqual ((Byte) kCount, status.done);

        AssertSucceeded (rig.host->ReadBlocks (device, kFirst, (Byte) kCount, false, read, status));
        Assert::IsTrue  (read == written, L"The blocks read back are those written");
    }
};
