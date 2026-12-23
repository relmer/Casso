#include "Pch.h"

#include "EhmTestHelper.h"
#include "EmulatorLink.h"
#include "CassoLink/BlockLinkRig.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockScenarioTests
//
//  Blocks read and written, verified on the Apple, through the block module
//  on an emulated //c with a UniDisk 3.5 on its disk port. The disk is
//  UniDiskLinkRig's, a ProDOS volume with random bytes in its free blocks.
//  Each test's seeks and transfers take over a second in a Debug build;
//  UnitTest's UniDiskLinkTests has the shorter ones.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkBlockScenarioTests)
{
public:

    static constexpr size_t    kBlock  = BlockLinkRig::kBlock;
    static constexpr uint32_t  kBlocks = BlockLinkRig::kBlocks800K;



    static std::vector<Byte>  MakeDisk() { return BlockLinkRig::MakeVolume ("LINKDISK", true); }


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
