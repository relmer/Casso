#include "Pch.h"

#include "EhmTestHelper.h"
#include "GuestSession.h"
#include "TestMachine.h"
#include "Core/TextEncoding.h"
#include "DiskCheck/BootProbe.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ProtectedDiskBootScenarioTests
//
//  Copy-protected disks booted on each machine that boots them on real
//  hardware.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ProtectedDiskBootScenarioTests)
{
public:

    //  The probe's default limits run a minute of the Apple's time past the
    //  end of the boot, for a loader that pauses. The disks here load without
    //  a pause.
    static constexpr int  kSettledSlices = 4;
    static constexpr int  kBootedSlices  = 2;


    static void  AssertBoots (const char * machineId, const wchar_t * name)
    {
        TestMachine        machine (machineId);
        BootReport         report;
        BootProbe::Limits  limits;
        std::vector<Byte>  image = GuestSession::FindGameImage (name);



        limits.settledSlices = kSettledSlices;
        limits.bootedSlices  = kBootedSlices;

        Assert::IsFalse (image.empty(), (std::wstring (name) + L" is in the game images").c_str());

        AssertSucceeded (BootProbe::Probe (machine, machine.GetBuilder(), image, DiskFormat::Woz, limits, report));

        Assert::IsTrue (report.verdict == BootVerdict::Booted, TextEncoding::NarrowToWide (report.reason).c_str());
    }


    //  Rocky's Boots reads the status switch after three E7 bytes on track
    //  34 to slip the byte framing, then compares the bytes the timing bits
    //  make. The //c's IWM clears its shift register on that switch.
    TEST_METHOD (RockysBoots_BootsOnTheApple2c)
    {
        AssertBoots ("Apple2c", L"RockysBoots.woz");
    }


    TEST_METHOD (RockysBoots_BootsOnTheEnhancedApple2e)
    {
        AssertBoots ("Apple2eEnhanced", L"RockysBoots.woz");
    }
};
