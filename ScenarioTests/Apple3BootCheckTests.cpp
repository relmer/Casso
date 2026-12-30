#include "Pch.h"

#include "Apple3Guest.h"
#include "ParallelRun.h"

#include "EmuTests/GuestSession.h"
#include "EmuTests/TestMachine.h"
#include "HResultAssert.h"
#include "Core/MachineConfig.h"
#include "Core/TextEncoding.h"
#include "DiskCheck/BootCheck.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3BootCheckTests
//
//  The boot check on SOS disks, with the limits Casso Explorer uses: the
//  stock disks, which boot, and disks made from them that fail in each way
//  SOS has a message for. The System Demo is copy protected: its WOZ boots,
//  and its DSK, without what the protection checks, stops in system failure
//  $06 on Casso and on MAME alike. The disks are fetched by
//  scripts/FetchStockDisks.ps1.
//
//  All of the disks are checked at once, and a failure lists every wrong
//  verdict with the screen.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple3BootCheckTests)
{
public:

    using Guest = Apple3Guest;

    struct Case
    {
        std::string        name;
        std::vector<Byte>  disk;
        BootVerdict        expected = BootVerdict::Booted;
        std::string        reason;                             // empty for any
        DiskFormat         format   = DiskFormat::Dsk;
        BootReport         report;
        std::string        machine;
        HRESULT            hr       = E_FAIL;
        double             seconds  = 0;
    };


    //  As BootMachine builds it, with the fixtures' ROM.
    static HRESULT BuildFromFixtures (const std::string & machineId, BootCheck::Built & outBuilt, std::string & outError)
    {
        std::shared_ptr<TestMachine>  machine = std::make_shared<TestMachine> (machineId, [] (MachineConfig & config)
        {
            config.memoryK = 256;
            config.slots.clear();
        });



        outError.clear();

        outBuilt.builder = &machine->GetBuilder();
        outBuilt.host    = machine;

        return S_OK;
    }


    static std::vector<Byte> Fill (std::vector<Byte> disk, size_t first, size_t count, Byte value)
    {
        std::fill_n (disk.begin() + (ptrdiff_t) first, count, value);

        return disk;
    }


    static std::string Describe (const Case & each)
    {
        std::string  text = std::format ("{}: {} on \"{}\" in {:.1f} s: {}\n", each.name, BootProbe::GetVerdictName (each.report.verdict),
                                         each.machine, each.seconds, each.report.reason);



        for (const std::string & row : each.report.rows)
        {
            text += row.empty() ? std::string() : "    |" + row + "\n";
        }

        return text;
    }


    static void CheckAll (std::vector<Case> & cases)
    {
        std::string  log;
        std::string  wrong;



        ParallelRun::ForEach (cases.size(), [&cases] (size_t at)
        {
            Case                    & each    = cases[at];
            BootProbe::Limits         limits;
            std::vector<std::string>  missing;
            auto                      start   = std::chrono::steady_clock::now();

            each.hr      = BootCheck::Run (each.disk, each.format, "", limits, BuildFromFixtures, each.report, each.machine, missing);
            each.seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        });

        for (const Case & each : cases)
        {
            bool  isExpected = SUCCEEDED (each.hr) && each.report.verdict == each.expected && each.machine == BootCheck::kApple3 &&
                               (each.reason.empty() || each.reason == each.report.reason);

            wrong += isExpected ? std::string() : Describe (each);
            log   += Describe (each);
        }

        Logger::WriteMessage (log.c_str());
        Assert::IsTrue (wrong.empty(), TextEncoding::NarrowToWide (wrong).c_str());
    }


    TEST_METHOD (TheStockSosDisks_Boot)
    {
        std::vector<Case>  cases;



        for (const char * name : { "Apple/apple3-business-basic.dsk", "Apple/apple3-confidence-test.dsk", "Apple/apple3-system-utilities.dsk",
                                   "Apple/sos-utilities.dsk" })
        {
            cases.push_back ({ name, GuestSession::RequireRepoImage ((std::string ("Disks/") + name).c_str()) });
        }

        cases.push_back ({ "Business BASIC with no startup program", Guest::MakeBasicWithNoStartup() });
        cases.push_back ({ "The System Demo's WOZ", GuestSession::RequireRepoImage ("Disks/Apple/apple3-system-demo.woz"), BootVerdict::Booted, "", DiskFormat::Woz });

        CheckAll (cases);
    }


    //  A disk with no file system whose boot code sets the environment register
    //  and reads two blocks with the ROM is booted on an Apple /// alone.
    TEST_METHOD (AppleIIICodeWithNoFileSystem_IsCheckedOnTheAppleIII)
    {
        const Byte         kCode[] = { 0x78, 0xD8, 0xA9, 0x77, 0x8D, 0xDF, 0xFF, 0xA9, 0x00, 0x85, 0x85, 0xA9, 0x04, 0x85, 0x86, 0xA9, 0x01, 0xA2, 0x00, 0x20, 0x79, 0xF4,
                                       0xE6, 0x86, 0xE6, 0x86, 0xA9, 0x02, 0xA2, 0x00, 0x20, 0x79, 0xF4, 0xAD, 0x40, 0xC0 };
        std::vector<Byte>  disk    (Guest::kDiskBytes);
        std::vector<Case>  cases;



        std::copy (std::begin (kCode), std::end (kCode), disk.begin());
        cases.push_back ({ "The Confidence Program's test diskette", disk, BootVerdict::DidNotBoot });

        CheckAll (cases);
    }


    TEST_METHOD (SosDisksThatCantStart_DoNotBoot)
    {
        constexpr size_t   kTrackBytes = NibbleFormat::kSectorsPerTrack * NibbleFormat::kSectorByteSize;
        std::vector<Byte>  basic       = GuestSession::RequireRepoImage (Guest::kpszBusinessBasic);
        std::vector<Case>  cases;



        cases.push_back ({ "No SOS.KERNEL", Guest::RemoveFile (basic, "SOS.KERNEL"), BootVerdict::NotBootable, "The disk has a SOS file system but no SOS.KERNEL file." });
        cases.push_back ({ "No SOS.INTERP", Guest::RemoveFile (basic, "SOS.INTERP"), BootVerdict::NotBootable, "The disk has SOS but no SOS.INTERP file." });
        cases.push_back ({ "No SOS.DRIVER", Guest::RemoveFile (basic, "SOS.DRIVER"), BootVerdict::NotBootable, "The disk has SOS but no SOS.DRIVER file." });
        cases.push_back ({ "The System Demo's DSK", GuestSession::RequireSosDemoDisk(), BootVerdict::DidNotBoot, "SOS stopped with a system failure." });
        cases.push_back ({ "The WAP driver disk, a data disk", GuestSession::RequireRepoImage ("Disks/ThirdParty/apple3-wap-drivers.dsk"),
                           BootVerdict::NotBootable, "The disk has a SOS file system but no SOS.KERNEL file." });
        cases.push_back ({ "Tracks 1 to 8 zeroed", Fill (basic, kTrackBytes, kTrackBytes * 8, 0), BootVerdict::DidNotBoot });

        CheckAll (cases);
    }
};
