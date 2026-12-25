#include "Pch.h"

#include "../EmuTests/GuestProgramRig.h"
#include "SscLinkRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  OldAppleResetTests
//
//  Control-Reset during a link on the emulated Apple ][ plus and the original
//  Apple ][ with DOS 3.3 booted: 48K, no language card, a Super Serial Card in
//  slot 2 and a Disk II in slot 6. The link starts from the typed bootstrap,
//  through Apple's firmware for the card. DOS is the one on the committed
//  Merlin Pro disk, and its CATALOG has to work after the reset. The ][ has
//  Integer BASIC, with its > prompt, and the old monitor, which ignores the
//  Control-Reset vector.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (OldAppleResetTests)
{
public:

    static constexpr int           kSlot       = 2;
    static constexpr Byte          kTrack      = 17;
    static constexpr Byte          kSector     = 0;
    static constexpr const char *  kFile       = "HELLO";
    static constexpr const char *  kGreeting   = "DOS IS UP";
    static constexpr const char *  kNoLanguage = "LANGUAGE NOT AVAILABLE";


    //  A DOS 3.3 disk with a greeting in Applesoft, which the ][ doesn't have.
    static std::vector<Byte>  MakeDisk()
    {
        std::vector<Byte>  disk = GuestProgramRig::MakeDos33Disk();



        GuestProgramRig::WriteDos33Basic (disk, kFile, std::format ("10 PRINT \"{}\"\n", kGreeting));

        return disk;
    }


    static SscLinkRig::Setup  MakeSetup (const char * machineId)
    {
        SscLinkRig::Setup  setup;



        setup.machineId       = machineId;
        setup.slot            = kSlot;
        setup.firmware        = SscFirmware::Require();
        setup.hasLanguageCard = false;

        return setup;
    }


    static void  RunUntilPrompt (SscLinkRig & rig, char glyph, const wchar_t * what)
    {
        rig.RunUntil ([&rig, glyph] () { return rig.IsAtPrompt (glyph); }, SscLinkRig::kMostCycles, what);
        rig.machine.GetRunner().RunCycles (SscLinkRig::kStepCycles);
    }


    //  On the ][ plus, the autostart ROM jumps through the vector at $03F2, and
    //  CassoLink ends at Applesoft's prompt. The ][ stops at the monitor's *
    //  prompt; 3D0G, DOS's warm start, returns to Integer BASIC.
    static void  RunControlReset (const char * machineId)
    {
        SscLinkRig    rig (MakeSetup (machineId));
        const char *  booted = rig.IsIntegerBasic() ? kNoLanguage : kGreeting;



        rig.machine.GetCpu()->EnableTrace (0);
        AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (SscLinkRig::kDiskSlot, 0, "", DiskFormat::Dsk, MakeDisk()));
        GuestSession::StartFromPowerOn (rig.machine);
        rig.RunUntil ([&rig, booted] () { return rig.Screen().contains (booted); }, SscLinkRig::kMostCycles, L"DOS runs the greeting");
        RunUntilPrompt (rig, rig.GetPrompt(), L"the prompt after DOS boots");

        rig.Type ("IN#2\r");
        rig.RunUntilPrompt (L"the prompt after IN#2");
        rig.Bootstrap();
        rig.StartProgram();
        rig.AssertReads (kTrack, kSector, L"a sector over the link");
        Assert::IsFalse (rig.IsAtPrompt (rig.GetPrompt()), rig.Widen ("CassoLink's screen: " + rig.Screen()).c_str());

        rig.machine.SoftReset();

        if (rig.IsIntegerBasic())
        {
            RunUntilPrompt (rig, '*', L"the monitor's prompt after Control-Reset");
            rig.Type ("3D0G\r");
        }

        RunUntilPrompt (rig, rig.GetPrompt(), L"BASIC's prompt after Control-Reset");

        rig.Type ("CATALOG\r");
        rig.RunUntil ([&rig] () { return rig.Screen().contains (kFile); }, SscLinkRig::kMostCycles, L"DOS's CATALOG lists the file");
        RunUntilPrompt (rig, rig.GetPrompt(), L"the prompt after CATALOG");
        Assert::AreEqual (std::string::npos, rig.Screen().find ("ERROR"), rig.Widen (rig.Screen()).c_str());
    }


    TEST_METHOD (ControlReset_DuringALink_EndsAtApplesoft_OnAnApple2Plus)   { RunControlReset ("Apple2Plus"); }
    TEST_METHOD (ControlReset_DuringALink_EndsAtTheOldMonitor_OnAnApple2)   { RunControlReset ("Apple2");     }
};
