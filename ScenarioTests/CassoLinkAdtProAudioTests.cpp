#include "Pch.h"

#include "EhmTestHelper.h"
#include "FixtureProvider.h"
#include "GuestWait.h"
#include "TestMachine.h"
#include "TextScreenScraper.h"
#include "CassoLink/EmulatedCassetteAudio.h"
#include "CassoLink/InMemoryCassoLinkFolder.h"
#include "CassoLink/Audio/DualCassetteByteStream.h"
#include "CassoLink/CassoLinkHost.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkAdtProAudioScenarioTests
//
//  ADTPro 2.1.0's audio client, booted from ADTPro's disk in an emulated //e
//  and started with its menu's Audio choice, served by CassoLinkHost over a
//  DualCassetteByteStream wired to the machine's cassette ports. The client
//  sends a disk to the PC.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkAdtProAudioScenarioTests)
{
public:
    static constexpr uint64_t  kClockHz      = 1'020'484;
    static constexpr int       kDiskSlot     = 6;
    static constexpr uint64_t  kBootCap      = 25 * kClockHz;
    static constexpr uint64_t  kMenuCap      = 6 * kClockHz;
    static constexpr uint64_t  kMenuQuiet    = 1'000'000;
    static constexpr double    kPromptSecond = 8.0;
    static constexpr double    kDiskSeconds  = 1200.0;
    static constexpr DWORD     kServeMs      = 1000;

    struct Rig
    {
        TestMachine                               machine;
        std::shared_ptr<EmulatedCassetteAudio>    audio;
        std::shared_ptr<IByteStream>              stream;
        InMemoryCassoLinkFolder                   folder;
        std::unique_ptr<CassoLinkHost>            host;
        std::vector<Byte>                         adtPro;
        std::vector<Byte>                         data;

        //  ADTPro's disk in drive 1, a disk with data at its start and end in
        //  drive 2, and the link over a DualCassetteByteStream, as a cassette
        //  connection opens. ADTPro sends a page of zeros in a few bytes, so
        //  the rest of the disk takes little time.
        Rig() :
            machine ("Apple2e", TestMachine::Slots::DiskOnly)
        {
            FixtureProvider       fixtures;
            std::vector<uint8_t>  bytes;



            AssertSucceeded (fixtures.OpenFixture ("CassoLink/ADTPRO-2.1.0.DSK", bytes));
            adtPro.assign (bytes.begin(), bytes.end());
            data = MakeDisk();

            machine.SetVideoTiming (std::make_unique<VideoTiming>());
            machine.GetCpu()->SetVideoTiming (machine.GetVideoTiming());
            AssertSucceeded (machine.GetDiskStore().MountFromBytes (kDiskSlot, 0, "", DiskFormat::Dsk, adtPro));
            AssertSucceeded (machine.GetDiskStore().MountFromBytes (kDiskSlot, 1, "", DiskFormat::Dsk, data));

            machine.PowerCycle();
            GuestWait::RunUntilText (machine, "(A)UDIO", kBootCap, L"ADTPro's boot menu");

            Type ("A");
            GuestWait::RunUntilText (machine, "(S)END", kMenuCap, L"the client's menu");

            audio  = std::make_shared<EmulatedCassetteAudio> (machine);
            stream = std::make_shared<DualCassetteByteStream> (audio);
            host   = std::make_unique<CassoLinkHost> (stream, folder, [] () { return std::array<Byte, 4> {}; });
        }

        //  Data in the first two sectors and the last one of a 140K disk.
        static std::vector<Byte>  MakeDisk()
        {
            static constexpr size_t  kFirstBytes = 0x200;
            static constexpr size_t  kLastBytes  = 0x100;

            std::vector<Byte>  disk (NibbleFormat::kImageByteSize);



            for (size_t at = 0; at < disk.size(); at++)
            {
                bool  isData = at < kFirstBytes || at >= disk.size() - kLastBytes;

                disk[at] = isData ? (Byte) (at * 7 + at / 256 + 5) : (Byte) 0;
            }

            return disk;
        }

        void  Type (const char * text)
        {
            for (size_t i = 0; text[i] != '\0'; i++)
            {
                machine.GetRefs().iieKeyboard->PressKey ((Byte) text[i]);
                machine.RunCycles (200'000ULL);
            }
        }

        std::string  Screen()
        {
            std::string  text;



            for (const std::string & row : TextScreenScraper::Scrape40 (machine.GetMemoryBus(), 0x0400))
            {
                text += row + "\n";
            }

            return text;
        }

        //  The client served until `done`, for at most `seconds` of the
        //  machine's time.
        bool  ServeUntil (const std::function<bool()> & done, double seconds)
        {
            uint64_t  start = *machine.GetCpu()->GetBusCyclePtr();



            while (!done())
            {
                if ((double) (*machine.GetCpu()->GetBusCyclePtr() - start) > seconds * kClockHz)
                {
                    return false;
                }

                AssertSucceeded (host->ServeOne (kServeMs));
            }

            return true;
        }

        //  The client's answer to its first request, then its volume list,
        //  where slot 6, drive 2 is two rows below the RAM disk it starts on.
        void  PickDrive2()
        {
            ServeUntil ([this] () { return Screen().find ("VOLUMES CURRENTLY ON-LINE") != std::string::npos; }, kPromptSecond);
            Assert::IsTrue (Screen().find ("VOLUMES CURRENTLY ON-LINE") != std::string::npos, TextEncoding::NarrowToWide (Screen()).c_str());

            //  The list is drawn as the drives are scanned, and keys are
            //  read once it is whole.
            GuestWait::RunUntilScreenStill (machine, kMenuCap, L"the volume list", kMenuQuiet);
            Type ("\n\n\r");
        }
    };


    //  Send: the client reads drive 2 and sends it as OUT, which is written
    //  in DOS order as OUT.dsk.
    TEST_METHOD (OnDemand_TheAudioClient_SendsADisk_OverTheDualStream)
    {
        Rig   rig;
        bool  done = false;



        rig.Type ("S");
        rig.Type ("OUT\r");
        rig.PickDrive2();

        done = rig.ServeUntil ([&rig] () { return rig.folder.files.contains ("OUT.dsk"); }, kDiskSeconds);
        Assert::IsTrue (done, TextEncoding::NarrowToWide (rig.Screen()).c_str());
        Assert::IsTrue (rig.folder.files["OUT.dsk"] == rig.data, L"the image is drive 2's disk");
        Assert::IsTrue (rig.Screen().find ("COMPLETE") != std::string::npos, TextEncoding::NarrowToWide (rig.Screen()).c_str());
    }
};
