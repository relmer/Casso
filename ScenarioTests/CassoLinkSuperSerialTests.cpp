#include "Pch.h"

#include "CassoLink/SscLinkRig.h"
#include "CassoLink/LinkAudioBootstrap.h"
#include "CassoLink/LinkFault.h"
#include "Devices/Tape/ITapeAudioDecoder.h"
#include "Devices/Tape/TapeImageLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSuperSerialScenarioTests
//
//  The cassette bootstrap on a //e with Apple's Super Serial Card in slot 5,
//  and an older link disk at 19,200 baud, over the in-process bridge to the
//  card's 6551. The host runs on the test's thread, so nothing waits on the
//  PC's clock.
//
//  These are scenario tests because of the machine's time they take: the
//  audio is about 17 seconds and is sent twice, and the whole program at
//  19,200 baud is over 6, which is seconds in a Debug build. Apple's firmware
//  for the bootstrap's card is read from
//  <data folder>\Devices\SuperSerialCard\SSC.rom, which
//  scripts/FetchRoms.ps1 fetches; that test fails without it.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkSuperSerialScenarioTests)
{
public:

    static constexpr Byte  kTrack  = 17;
    static constexpr Byte  kSector = 0;


    //  The bootstrap's audio fed to the cassette input, with the
    //  monitor's read command typed first when `typeCommand` is true.
    static void  PlayCassette (SscLinkRig & rig, bool typeCommand)
    {
        std::vector<Byte>     wav;
        std::string           command;
        LinkShimOptions       options;
        NullTapeAudioDecoder  mp3;
        TapeImage             image;
        std::string           error;
        double                seconds = 0.0;



        AssertSucceeded (LinkAudioBootstrap::BuildWav (options, wav, command));
        Assert::AreEqual (std::string ("39A0.40FCR 39A0G\r"), command, L"the slot finder ahead of the shim");
        Assert::AreEqual (S_OK, TapeImageLoader::Load (wav, "bootstrap.wav", false, mp3, image, error), TextEncoding::NarrowToWide (error).c_str());

        seconds = (double) image.signal.lengthSamples / image.signal.sampleRate;

        if (typeCommand)
        {
            rig.Type (command);
        }

        rig.machine.GetTape().GetDeck().Insert (std::move (image));
        rig.machine.GetTape().GetDeck().Play (*rig.machine.GetCpu()->GetBusCyclePtr());
        rig.machine.GetRunner().RunCycles ((uint64_t) ((seconds + 1.0) * rig.machine.GetConfig().clockSpeed));
        rig.machine.GetTape().GetDeck().Update (*rig.machine.GetCpu()->GetBusCyclePtr());
    }

    //  Faults on for the test, and off with none left armed after it.
    struct FaultsEnabled
    {
        FaultsEnabled()  { LinkFaults::Enable(); }
        ~FaultsEnabled() { LinkFaults::Disable(); }
    };


    //  A byte of the cassette audio's data flipped: the monitor's checksum
    //  fails and it reports ERR, the shim doesn't start, and the slot finder
    //  has the monitor read the tape again. The audio sent again, with
    //  nothing typed, starts the shim, and the program reads a disk over the
    //  link.
    TEST_METHOD (ACassetteFlip_FailsTheMonitorsCheck_AndTheAudioSentAgainLoads_AndReadsADisk)
    {
        FaultsEnabled             enabled;
        SscLinkRig                rig ({ .firmware = SscFirmware::Require() });
        std::vector<std::string>  reports;
        std::vector<LinkFault>    faults;
        std::string               screen;



        LinkFaults::SetReporter ([&reports] (const std::string & text) { reports.push_back (text); });
        AssertSucceeded (LinkFault::Parse ("cassette:flip@100", faults));
        LinkFaults::Arm (faults);

        rig.StartAtPrompt();
        rig.Type ("CALL -151\r");
        rig.RunUntil ([&rig] () { return rig.IsAtPrompt ('*'); }, SscLinkRig::kMostCycles, L"the monitor's prompt");
        PlayCassette (rig, true);

        screen = rig.Screen();
        LinkFaults::SetReporter (nullptr);

        Assert::AreEqual ((size_t) 1, reports.size(), L"the fault was injected");
        Assert::IsTrue (screen.find ("ERR") != std::string::npos, rig.Widen (screen).c_str());
        Assert::IsTrue (screen.find ("SSC, SLOT 5") == std::string::npos, L"the shim didn't start");

        PlayCassette (rig, false);
        Assert::IsTrue (rig.Row (4).starts_with ("SSC, SLOT 5, 115200"), rig.Widen (rig.Screen()).c_str());

        rig.StartProgram();
        rig.AssertReads (kTrack, kSector, L"drive 2's catalog over the link the cassette started");
    }


    //  A link disk whose shim is older than the current one is sent the
    //  current shim, then the program, and a disk is read.
    TEST_METHOD (ALinkDiskWithAnOlderShim_Links_AndReadsADisk)
    {
        static constexpr int  kDisksSlot = 2;

        SscLinkRig  rig ({ .slot = kDisksSlot });



        rig.BootToWaiting (SscLinkRig::ReadLinkDisk ("link-shim11-19200.dsk"));
        rig.AssertReadsWithTheCurrentProgram (kTrack, kSector);
    }
};
