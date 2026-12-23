#include "Pch.h"

#include "SscLinkRig.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Session/CassoLinkConnector.h"
#include "CassoLink/Session/RawWriteStream.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkOldApplesTests
//
//  CassoLink on the emulated Apple ][ plus and the original Apple ][: 48K,
//  no language card, a Super Serial Card in slot 2 and a Disk II in slot 6.
//  The probe and the bootstrap start at BASIC's prompt with IN#2 typed, and
//  run through Apple's firmware for the card. The ][ has Integer BASIC, with
//  its > prompt and the old monitor. The capture and the raw write start with
//  the shim in memory.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkOldApplesTests)
{
public:

    static constexpr uint64_t  kProbeWait  = (uint64_t) CassoLinkConnector::kPromptProbeWaitMs * SscLinkRig::kClockHz / 1'000;
    static constexpr int       kSlot       = 2;
    static constexpr Byte      kDrive      = 2;
    static constexpr Byte      kTrack      = 17;
    static constexpr Byte      kSector     = 0;


    static SscLinkRig::Setup  MakeSetup (const char * machineId, const std::vector<Byte> & firmware)
    {
        SscLinkRig::Setup  setup;



        setup.machineId       = machineId;
        setup.slot            = kSlot;
        setup.firmware        = firmware;
        setup.hasLanguageCard = false;

        return setup;
    }


    //  The shim in memory and running at the link's speed, and the program
    //  started by it.
    static void  StartLink (SscLinkRig & rig)
    {
        LinkShimOptions    options;
        std::vector<Byte>  shim;
        Word               at = LinkProgram::kShimAddress;



        options.slot = kSlot;
        AssertSucceeded (LinkProgram::BuildShim (options, shim));

        for (Byte b : shim)
        {
            rig.machine.GetCpu()->WriteByte (at++, b);
        }

        rig.machine.GetCpu()->SetPC (LinkProgram::kShimAddress);
        rig.StartProgram();
    }


    //  The PC's prompt probe, at Applesoft's ] prompt and at Integer BASIC's
    //  >, with IN#2 typed, sends $A5 within the probe's wait.
    static void  RunProbe (const char * machineId)
    {
        SscLinkRig                rig   (MakeSetup (machineId, SscFirmware::Require()));
        std::vector<std::string>  lines (std::begin (CassoLinkConnector::kPromptProbe), std::end (CassoLinkConnector::kPromptProbe));



        rig.StartAtPrompt();
        rig.Type ("IN#2\r");
        rig.RunUntilPrompt (L"the prompt after IN#2");

        lines.insert (lines.begin(), LinkBootstrap::kCancelLine);
        rig.Send (lines);

        Assert::IsTrue (rig.IsReadySent (kProbeWait), rig.Widen ("the probe's $A5: " + rig.Screen()).c_str());
    }


    //  The typed bootstrap, then a sector read, written and read back over
    //  the link. The PC's Exit returns to the machine's BASIC at its prompt,
    //  with no program in memory.
    static void  RunBootstrap (const char * machineId)
    {
        SscLinkRig         rig (MakeSetup (machineId, SscFirmware::Require()));
        std::vector<Byte>  pattern (256, 0x5A);
        std::vector<Byte>  data;
        CassoLinkStatus    status;
        const Byte         sector[] = { kSector };
        std::string        listed;



        rig.StartAtPrompt();
        rig.Type ("IN#2\r");
        rig.RunUntilPrompt (L"the prompt after IN#2");
        rig.Bootstrap();
        rig.StartProgram();

        rig.AssertReads (kTrack, kSector, L"drive 2's catalog");

        AssertSucceeded (rig.host->WriteSectors (kDrive, kTrack, sector, pattern, status));
        Assert::AreEqual<int> (CassoLinkHost::kErrorNone, status.error, rig.Widen ("the write").c_str());
        AssertSucceeded (rig.host->ReadSectors (kDrive, kTrack, sector, data, status));
        Assert::IsTrue (data == pattern, rig.Widen ("the sector written reads back").c_str());

        AssertSucceeded (rig.host->Exit());
        rig.RunUntil ([&rig] () { return rig.IsAtPrompt (rig.GetPrompt()); }, SscLinkRig::kMostCycles, L"BASIC's prompt after Exit");

        //  BASIC's program is empty: the prompt follows LIST.
        rig.Type ("LIST\r");
        rig.RunUntil ([&rig] () { return rig.IsAtPrompt (rig.GetPrompt()); }, SscLinkRig::kMostCycles, L"the prompt after LIST");

        listed = rig.Screen();
        listed.erase (std::remove (listed.begin(), listed.end(), '|'), listed.end());
        Assert::IsTrue (listed.find (std::string (1, rig.GetPrompt()) + "LIST" + rig.GetPrompt()) != std::string::npos, rig.Widen ("LIST after Exit: " + rig.Screen()).c_str());
    }


    //  A raw capture of a track: more than a revolution of nibbles.
    static void  RunCapture (const char * machineId)
    {
        SscLinkRig         rig (MakeSetup (machineId, {}));
        std::vector<Byte>  module;
        std::vector<Byte>  bytes;
        CassoLinkStatus    status;
        CaptureTiming      timing;



        StartLink (rig);

        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));
        AssertSucceeded (rig.host->CaptureQuarterTrack (kDrive, 0, 0, 0, 100, CassoLinkHost::kNoSync, {}, bytes, status, timing));

        Assert::AreEqual<int> (CassoLinkHost::kErrorNone, status.error, rig.Widen ("the raw capture").c_str());
        Assert::IsTrue (bytes.size() > 6000, rig.Widen (std::format ("the capture's {} bytes", bytes.size())).c_str());
    }


    //  A raw write of a track, a sync run and then bytes: the bytes are on the
    //  emulated disk's track.
    static void  RunRawWrite (const char * machineId)
    {
        static constexpr Byte  kRawTrack = 1;
        static constexpr int   kBytes    = 5000;

        SscLinkRig            rig (MakeSetup (machineId, {}));
        std::vector<Byte>     module;
        std::vector<uint8_t>  bits (400, 0);
        RawWriteStream        stream;
        CassoLinkStatus       status;



        for (int i = 0; i < kBytes; i++)
        {
            Byte  value = (Byte) ((0x96 + (i % 0x69)) | 0x80);

            for (int bit = 7; bit >= 0; bit--)
            {
                bits.push_back ((uint8_t) ((value >> bit) & 1));
            }
        }

        StartLink (rig);
        RawWriteStream::FromBits (bits, stream);

        AssertSucceeded (LinkProgram::BuildRawWriteModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));
        AssertSucceeded (rig.host->WriteRawTrack (kDrive, kRawTrack * 4, stream, CassoLinkHost::GetTrackPercents (kRawTrack), status));
        Assert::AreEqual<int> (CassoLinkHost::kErrorNone, status.error, rig.Widen ("the raw write").c_str());

        Assert::IsTrue (HasBits (rig, kRawTrack, std::span (bits).last (8 * 256)), rig.Widen ("the last bytes are on the track").c_str());
    }


    //  Whether drive 2's track, which repeats, has the bits `run` in it.
    static bool  HasBits (SscLinkRig & rig, int track, std::span<const uint8_t> run)
    {
        DiskImage             * image = rig.machine.GetDiskStore().GetImage (SscLinkRig::kDiskSlot, 1);
        int                     slot  = image->ResolveQuarterTrack (track * 4);
        size_t                  count = slot >= 0 ? image->GetTrackBitCount (slot) : 0;
        std::vector<uint8_t>    bits;



        for (size_t at = 0; at < count + run.size(); at++)
        {
            bits.push_back (image->ReadBit (slot, at % count));
        }

        return std::search (bits.begin(), bits.end(), run.begin(), run.end()) != bits.end();
    }


    TEST_METHOD (TheProbe_AtApplesoftsPrompt_SendsA5_OnAnApple2Plus)          { RunProbe     ("Apple2Plus"); }
    TEST_METHOD (TheProbe_AtIntegerBasicsPrompt_SendsA5_OnAnApple2)           { RunProbe     ("Apple2"); }
    TEST_METHOD (TheBootstrap_AndALink_ReadAndWrite_AndExit_OnAnApple2Plus)   { RunBootstrap ("Apple2Plus"); }
    TEST_METHOD (TheBootstrap_AndALink_ReadAndWrite_AndExit_OnAnApple2)       { RunBootstrap ("Apple2"); }
    TEST_METHOD (ARawCapture_OnAnApple2Plus)                                  { RunCapture   ("Apple2Plus"); }
    TEST_METHOD (ARawCapture_OnAnApple2)                                      { RunCapture   ("Apple2"); }
    TEST_METHOD (ARawWrite_OnAnApple2Plus)                                    { RunRawWrite  ("Apple2Plus"); }
    TEST_METHOD (ARawWrite_OnAnApple2)                                        { RunRawWrite  ("Apple2"); }
};
