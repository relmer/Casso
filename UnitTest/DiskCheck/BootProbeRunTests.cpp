#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/TestMachine.h"
#include "Core/TextEncoding.h"
#include "DiskCheck/BootProbe.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbeRunTests
//
//  A disk image booted on a machine with no window, and the verdict on it.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BootProbeRunTests)
{
public:

    static constexpr size_t  k800KBytes = 1600 * 512;


    //  An image of one repeated byte has no boot sector the drive can read:
    //  the screen is as it was when the drive started.
    TEST_METHOD (Probe_OfAnImageOfOneByte_DidNotBoot)
    {
        TestMachine        machine ("Apple2eEnhanced");
        BootReport         report;
        std::vector<Byte>  image (NibbleFormat::kImageByteSize, 0xE5);
        BootProbe::Limits  limits;



        limits.slices = 30;

        AssertSucceeded (BootProbe::Probe (machine, machine.GetBuilder(), image, DiskFormat::Dsk, limits, report));

        Assert::IsTrue (report.verdict == BootVerdict::DidNotBoot, TextEncoding::NarrowToWide (report.reason).c_str());
    }


    //  A boot sector that runs a JAM halts the //e's 6502, and the probe ends
    //  in the first slice after it.
    TEST_METHOD (Probe_OfABootSectorThatJams_DidNotBoot)
    {
        TestMachine        machine ("Apple2e");
        BootReport         report;
        std::vector<Byte>  image (NibbleFormat::kImageByteSize, 0);
        BootProbe::Limits  limits;
        const Byte         code[] =
        {
            0x01,                   //  one sector to load
            0x02,                   //  $801  JAM
        };



        std::copy (std::begin (code), std::end (code), image.begin());

        AssertSucceeded (BootProbe::Probe (machine, machine.GetBuilder(), image, DiskFormat::Dsk, limits, report));

        Assert::IsTrue   (report.verdict == BootVerdict::DidNotBoot, TextEncoding::NarrowToWide (report.reason).c_str());
        Assert::AreEqual (std::string ("The CPU halted on an invalid instruction at $0801."), report.reason);
    }


    //  A boot sector that turns the motor off and runs a BRK stops at the
    //  monitor's prompt, and the run ends endedSlices later, well short of
    //  the limit.
    TEST_METHOD (Probe_ThatEndsAtTheMonitor_StopsEarly)
    {
        TestMachine        machine ("Apple2e");
        BootReport         report;
        std::vector<Byte>  image (NibbleFormat::kImageByteSize, 0);
        BootProbe::Limits  limits;
        int                slices = 0;
        const Byte         code[] =
        {
            0x01,                   //  one sector to load
            0xAD, 0xE8, 0xC0,       //  $801  LDA $C0E8, the slot 6 drive's motor off
            0x00,                   //  $804  BRK
        };



        std::copy (std::begin (code), std::end (code), image.begin());

        AssertSucceeded (BootProbe::Probe (machine, machine.GetBuilder(), image, DiskFormat::Dsk, limits, report, nullptr,
                                           [&slices] (MachineHost &, const BootProbe::Trace &, const std::vector<uint32_t> &) { slices++; }));

        Assert::IsTrue (report.verdict == BootVerdict::DidNotBoot, TextEncoding::NarrowToWide (report.reason).c_str());
        Assert::IsTrue (slices < limits.slices / 4, std::format (L"ran {} slices", slices).c_str());
    }


    //  A boot that clears the screen and waits for a key ends on a blank
    //  screen, which alone is unclear. The program reads the key typed at
    //  the end and fills the screen, so it booted, and the report's screen
    //  is the blank one from before the key.
    TEST_METHOD (Probe_ThatWaitsForAKey_BootsAndKeepsTheScreenBeforeIt)
    {
        TestMachine        machine ("Apple2eEnhanced");
        BootReport         report;
        std::vector<Byte>  image (NibbleFormat::kImageByteSize, 0);
        BootProbe::Limits  limits;
        const Byte         code[] =
        {
            0x01,                   //  one sector to load
            0xAD, 0xE8, 0xC0,       //  $801  LDA $C0E8, the slot 6 drive's motor off
            0xA9, 0xA0,             //  $804  LDA #' '
            0xA2, 0x00,             //  $806  LDX #0
            0x9D, 0x00, 0x04,       //  $808  STA $400,X
            0x9D, 0x00, 0x05,       //  $80B  STA $500,X
            0x9D, 0x00, 0x06,       //  $80E  STA $600,X
            0x9D, 0x00, 0x07,       //  $811  STA $700,X
            0xE8,                   //  $814  INX
            0xD0, 0xF1,             //  $815  BNE $808
            0xAD, 0x00, 0xC0,       //  $817  LDA $C000
            0x10, 0xFB,             //  $81A  BPL $817
            0x8D, 0x10, 0xC0,       //  $81C  STA $C010
            0xA9, 0xC1,             //  $81F  LDA #'A'
            0xA2, 0x00,             //  $821  LDX #0
            0x9D, 0x00, 0x04,       //  $823  STA $400,X
            0x9D, 0x00, 0x05,       //  $826  STA $500,X
            0x9D, 0x00, 0x06,       //  $829  STA $600,X
            0x9D, 0x00, 0x07,       //  $82C  STA $700,X
            0xE8,                   //  $82F  INX
            0xD0, 0xF1,             //  $830  BNE $823
            0x4C, 0x32, 0x08,       //  $832  JMP $832
        };



        std::copy (std::begin (code), std::end (code), image.begin());

        limits.slices = 40;

        AssertSucceeded (BootProbe::Probe (machine, machine.GetBuilder(), image, DiskFormat::Dsk, limits, report));

        Assert::IsTrue (report.verdict == BootVerdict::Booted, TextEncoding::NarrowToWide (report.reason).c_str());
        Assert::AreEqual (std::string ("The program responded to a key press."), report.reason);
        Assert::IsTrue (BootProbe::IsBlank (report.rows, report.isTextMode, report.frame), L"The screen from before the key");
    }


    //  A screen unchanged since the drive started reads like a long load
    //  behind a blank screen, so it doesn't end the run early.
    TEST_METHOD (Probe_WithNothingOnTheScreen_RunsToTheLimit)
    {
        TestMachine        machine ("Apple2eEnhanced");
        BootReport         report;
        std::vector<Byte>  image (NibbleFormat::kImageByteSize, 0xE5);
        BootProbe::Limits  limits;
        int                slices = 0;



        limits.slices = 30;

        AssertSucceeded (BootProbe::Probe (machine, machine.GetBuilder(), image, DiskFormat::Dsk, limits, report, nullptr,
                                           [&slices] (MachineHost &, const BootProbe::Trace &, const std::vector<uint32_t> &) { slices++; }));

        Assert::AreEqual (limits.slices, slices);
    }


    //  An 800K disk boots in the //c Plus's internal 3.5-inch drive: its
    //  block 0, loaded at $800 and run at $801, waits a moment as a loader
    //  does, puts a character on the screen and waits for a key.
    TEST_METHOD (Probe_OfAn800KBootBlock_BootsOnTheIIcPlus)
    {
        TestMachine        machine ("Apple2cPlus");
        BootReport         report;
        std::vector<Byte>  image (k800KBytes, 0);
        BootProbe::Limits  limits;
        const Byte         code[] =
        {
            0x01,                   //  one block to load
            0xA2, 0x20,             //  $801  LDX #$20
            0xA9, 0xFF,             //  $803  LDA #$FF
            0x20, 0xA8, 0xFC,       //  $805  JSR WAIT
            0xCA,                   //  $808  DEX
            0xD0, 0xF8,             //  $809  BNE $803
            0xA9, 0xC1,             //  $80B  LDA #'A'
            0x8D, 0x00, 0x04,       //  $80D  STA $0400
            0xAD, 0x00, 0xC0,       //  $810  LDA KBD
            0x10, 0xFB,             //  $813  BPL $810
            0x4C, 0x10, 0x08,       //  $815  JMP $0810
        };



        std::copy (std::begin (code), std::end (code), image.begin());

        limits.slices        = 20;
        limits.settledSlices = 10;

        AssertSucceeded (BootProbe::Probe (machine, machine.GetBuilder(), image, DiskFormat::Po, limits, report));

        Assert::IsTrue (report.verdict == BootVerdict::Booted, TextEncoding::NarrowToWide (report.reason).c_str());
    }


    //  An 800K disk with no boot code ends at the //c Plus ROM's message,
    //  not at a missing drive.
    TEST_METHOD (Probe_OfAnEmpty800KDisk_IsNotBootable)
    {
        TestMachine        machine ("Apple2cPlus");
        BootReport         report;
        std::vector<Byte>  image (k800KBytes, 0);
        BootProbe::Limits  limits;



        AssertSucceeded (BootProbe::Probe (machine, machine.GetBuilder(), image, DiskFormat::Po, limits, report));

        Assert::IsTrue (report.verdict != BootVerdict::Booted, TextEncoding::NarrowToWide (report.reason).c_str());
        Assert::IsTrue (report.reason.find ("never turned on") == std::string::npos, TextEncoding::NarrowToWide (report.reason).c_str());
    }
};
