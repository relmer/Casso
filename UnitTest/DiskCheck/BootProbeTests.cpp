#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/GuestSession.h"
#include "../EmuTests/TestMachine.h"
#include "Core/TextEncoding.h"
#include "DiskCheck/BootProbe.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbeTests
//
//  A disk image booted on a machine with no window, and the verdict from
//  its samples.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BootProbeTests)
{
public:

    static BootProbe::Trace  MakeTrace (int slices, int driveStarted, uint64_t firstHash, uint64_t lastHash, int movingUntil)
    {
        BootProbe::Trace  trace;



        for (int slice = 0; slice < slices; slice++)
        {
            BootProbe::Sample  sample;

            sample.frameHash    = slice <= driveStarted ? firstHash : lastHash;
            sample.quarterTrack = slice < movingUntil ? slice : movingUntil;
            sample.isMotorOn    = slice >= driveStarted && slice < movingUntil;

            trace.samples.push_back (sample);
        }

        trace.driveStarted = driveStarted;

        return trace;
    }

    //  The verdict from samples alone: a screen that changed with the drive
    //  stopped is a boot; a screen as it was when the drive started is not;
    //  a head moving at the limit is unclear, and one at rest with the motor
    //  on is a boot; and the text screen's prompts and the messages of ProDOS
    //  and of an Eamon data disk are read before any of those.
    TEST_METHOD (Judge_ReadsTheScreenTheHeadAndThePrompts)
    {
        BootProbe::Limits  limits;
        std::string        reason;
        BootProbe::Trace   booted  = MakeTrace (100, 1, 11, 22, 40);
        BootProbe::Trace   stuck   = MakeTrace (120, 1, 11, 11, 5);
        BootProbe::Trace   loading = MakeTrace (120, 1, 11, 22, 119);
        BootProbe::Trace   idle    = MakeTrace (120, -1, 11, 11, 0);
        BootProbe::Trace   monitor = booted;
        BootProbe::Trace   basic   = booted;
        BootProbe::Trace   prodos  = booted;
        BootProbe::Trace   data    = booted;
        BootProbe::Trace   eamon   = booted;
        BootProbe::Trace   running = MakeTrace (120, 1, 11, 22, 50);



        for (BootProbe::Sample & sample : running.samples)
        {
            sample.isMotorOn = true;
        }

        monitor.rows = { "", "*" };
        basic.rows   = { "?SYNTAX ERROR", "]" };
        prodos.rows  = { "*** UNABLE TO LOAD PRODOS ***" };
        data.rows    = { "This is a data disk, not a startup disk.", "", "]" };
        eamon.rows   = { "THIS DISK HAS NO DOS TO BOOT.", "INSERT ANOTHER DISK AND PRESS A KEY TO REBOOT." };

        Assert::IsTrue (BootProbe::Judge (booted, limits, reason) == BootVerdict::Booted, L"The screen changed and the drive stopped");

        //  The same boot, ended in a loop of disk nibbles, and in one that
        //  reads the keyboard or draws.
        booted.loopBytes = { 0xD5, 0xAA, 0xD5, 0xAA, 0xFF, 0xFF };
        Assert::IsTrue (BootProbe::Judge (booted, limits, reason) == BootVerdict::Unclear, L"A short loop with no I/O");
        Assert::AreEqual (std::string ("The program stopped in a short loop with no input or output, which often indicates a crash."), reason);

        booted.endIoAccesses = 1;
        Assert::IsTrue (BootProbe::Judge (booted, limits, reason) == BootVerdict::Booted, L"A loop that reads the keyboard");
        booted.endIoAccesses  = 0;
        booted.endVideoWrites = 1;
        Assert::IsTrue (BootProbe::Judge (booted, limits, reason) == BootVerdict::Booted, L"A loop that draws");
        booted.endVideoWrites = 0;

        //  A finished program's JMP to itself at $62A0, and BRA and BNE to
        //  itself.
        booted.endPcs    = { 0x62A0, 0x62A0 };
        booted.loopBytes = { 0x4C, 0xA0, 0x62 };
        Assert::IsTrue (BootProbe::Judge (booted, limits, reason) == BootVerdict::Booted, L"A JMP to itself");
        booted.loopBytes = { 0x80, 0xFE, 0x00 };
        Assert::IsTrue (BootProbe::Judge (booted, limits, reason) == BootVerdict::Booted, L"A BRA to itself");
        booted.loopBytes = { 0xD0, 0xFE, 0x00 };
        Assert::IsTrue (BootProbe::Judge (booted, limits, reason) == BootVerdict::Booted, L"A BNE to itself");
        booted.loopBytes = { 0xD0, 0xFC, 0x00 };
        Assert::IsTrue (BootProbe::Judge (booted, limits, reason) == BootVerdict::Unclear, L"A BNE elsewhere");
        booted.loopBytes = { 0x4C, 0xA3, 0x62 };
        Assert::IsTrue (BootProbe::Judge (booted, limits, reason) == BootVerdict::Unclear, L"A JMP elsewhere");
        booted.endPcs.clear();
        booted.loopBytes.clear();

        //  The monitor's ERR, alone on a row or over the start of one,
        //  and a program's ERROR message, which isn't it.
        {
            BootProbe::Trace  err      = booted;
            BootProbe::Trace  overlaid = booted;
            BootProbe::Trace  error    = booted;

            err.rows      = { "@P{I^PI-l@P{", "ERR" };
            overlaid.rows = { "ERR            APPLE ][" };
            error.rows    = { "ERROR ON DISK -----40" };

            Assert::IsTrue (BootProbe::Judge (err, limits, reason) == BootVerdict::DidNotBoot, L"The monitor's ERR");
            Assert::IsTrue (BootProbe::Judge (overlaid, limits, reason) == BootVerdict::DidNotBoot, L"ERR over the start of a row");
            Assert::IsTrue (BootProbe::Judge (error, limits, reason) == BootVerdict::Booted, L"A program's ERROR message");
        }

        //  A first sector of zeros, and a game's data disks.
        {
            BootProbe::Trace  zeros  = booted;
            BootProbe::Trace  wiz    = booted;
            BootProbe::Trace  player = booted;

            zeros.rows  = { "               Apple //e", "", "0803-    A=01 X=60 Y=00 P=35 S=F9", "*" };
            wiz.rows    = { "  BOOT FROM ANOTHER DISK" };
            player.rows = { "        THIS IS A PLAYER DISK.", "     PLEASE INSERT THE MASTER DISK" };

            Assert::IsTrue (BootProbe::Judge (zeros, limits, reason) == BootVerdict::NotBootable, L"A BRK in the first sector");
            Assert::IsTrue (BootProbe::Judge (wiz, limits, reason) == BootVerdict::NotBootable, L"Wizardry V's data disk");
            Assert::IsTrue (BootProbe::Judge (player, limits, reason) == BootVerdict::NotBootable, L"An Ultima III player disk");
        }

        //  The same boot, ended on a nearly blank screen.
        booted.isBlank = true;
        Assert::IsTrue (BootProbe::Judge (booted, limits, reason) == BootVerdict::Unclear, L"A nearly blank screen at the end");
        booted.isBlank = false;

        Assert::IsTrue (BootProbe::Judge (stuck, limits, reason) == BootVerdict::DidNotBoot, L"The screen never changed");
        Assert::IsTrue (BootProbe::Judge (loading, limits, reason) == BootVerdict::Unclear, L"The head was moving at the limit");

        //  The same, with the motor off for most of the end and on now and
        //  then, as Tapper's attract mode loads more of its title.
        for (size_t at = loading.samples.size() - 20; at < loading.samples.size(); at++)
        {
            loading.samples[at].isMotorOn = at % 4 == 0;
        }

        Assert::IsTrue (BootProbe::Judge (loading, limits, reason) == BootVerdict::Booted, L"The drive idle most of the time at the end");
        loading.isBlank = true;
        Assert::IsTrue (BootProbe::Judge (loading, limits, reason) == BootVerdict::Unclear, L"A blank screen with the drive idle most of the time");
        Assert::IsTrue (BootProbe::Judge (running, limits, reason) == BootVerdict::Booted, L"The motor on and the head at rest at the limit");
        Assert::IsTrue (BootProbe::Judge (idle, limits, reason) == BootVerdict::Unclear, L"The drive never started");
        Assert::IsTrue (BootProbe::Judge (monitor, limits, reason) == BootVerdict::DidNotBoot, L"The monitor's prompt");
        Assert::IsTrue (BootProbe::Judge (basic, limits, reason) == BootVerdict::DidNotBoot, L"A BASIC prompt after an error");
        Assert::IsTrue (BootProbe::Judge (prodos, limits, reason) == BootVerdict::NotBootable, L"ProDOS with no system file");
        Assert::IsTrue (BootProbe::Judge (data, limits, reason) == BootVerdict::NotBootable, L"A later formatter's data disk");
        Assert::IsTrue (BootProbe::Judge (eamon, limits, reason) == BootVerdict::NotBootable, L"An Eamon adventure's data disk");

        //  Nothing but BASIC prompts: a boot to BASIC with DOS loaded, and a
        //  load that fell to the ROM's BASIC with no DOS.
        {
            BootProbe::Trace  dos  = booted;
            BootProbe::Trace  bare = booted;

            dos.rows    = { "", "]" };
            bare.rows   = { "]", "] " };
            bare.hasDos = false;

            Assert::IsTrue (BootProbe::Judge (dos, limits, reason) == BootVerdict::Booted, L"A boot to BASIC with DOS");
            Assert::IsTrue (BootProbe::Judge (bare, limits, reason) == BootVerdict::DidNotBoot, L"A load that fell to the ROM's BASIC");
        }

        Assert::IsFalse (reason.empty(), L"Each verdict has a reason");

        Assert::AreEqual ("did-not-boot", BootProbe::GetVerdictName (BootVerdict::DidNotBoot));
        Assert::AreEqual ("not-tested",   BootProbe::GetVerdictName (BootVerdict::NotTested));
    }

    //  The signs of a crash in a trace: instructions in the text page, the
    //  stack pointer wrapping, undocumented opcodes and the boot ROM run
    //  twice, each counted and each a crash in Judge at its rate.
    TEST_METHOD (CountCrashSigns_CountsEachSign_AndJudgeReadsThem)
    {
        BootProbe::Limits          limits;
        std::string                reason;
        BootProbe::Trace           trace  = MakeTrace (100, 1, 11, 22, 40);
        std::vector<CpuTraceStep>  steps;
        auto                       legal  = [] (Byte opcode) { return opcode != 0x02 && opcode != 0x03; };



        steps = { { 0x0400, 0xEA, 0x00 }, { 0x0401, 0xEA, 0xFF }, { 0x0402, 0x03, 0x00 }, { 0xC600, 0xA2, 0xF0 }, { 0x0800, 0xEA, 0xF0 } };
        BootProbe::CountCrashSigns (steps, legal, trace);

        Assert::AreEqual ((uint64_t) 5, trace.endSteps);
        Assert::AreEqual ((uint64_t) 3, trace.endWildSteps);
        Assert::AreEqual ((uint64_t) 3, trace.endStackWraps);
        Assert::AreEqual ((uint64_t) 1, trace.endUndocumented);
        Assert::AreEqual ((uint64_t) 1, trace.endBootRomEntries);
        Assert::IsTrue (BootProbe::Judge (trace, limits, reason) == BootVerdict::Booted, L"One of each is no crash");

        trace.endBootRomEntries = 2;
        Assert::IsTrue (BootProbe::Judge (trace, limits, reason) == BootVerdict::DidNotBoot, L"The boot ROM run twice");
        Assert::AreEqual (std::string ("The machine restarted the boot over and over."), reason);
        trace.endBootRomEntries = 0;

        trace.endWildSteps = 5;
        Assert::IsTrue (BootProbe::Judge (trace, limits, reason) == BootVerdict::DidNotBoot, L"Every instruction in the text page");
        trace.endWildSteps = 0;

        trace.endStackWraps = 16;
        Assert::IsTrue (BootProbe::Judge (trace, limits, reason) == BootVerdict::DidNotBoot, L"The stack pointer wrapping over and over");
        trace.endStackWraps = 0;

        trace.endUndocumented = 64;
        Assert::IsTrue (BootProbe::Judge (trace, limits, reason) == BootVerdict::DidNotBoot, L"Undocumented opcodes over and over");
    }

    //  DOS's I/O ERROR at the end of a boot is a disk DOS couldn't read, as a
    //  bad disk, or a faithful capture of one, ends.
    TEST_METHOD (Judge_AnIoError_IsNotBootable)
    {
        BootProbe::Limits  limits;
        std::string        reason;
        BootProbe::Trace   bad    = MakeTrace (100, 1, 11, 22, 40);



        bad.rows = { "", "I/O ERROR", "]" };

        Assert::IsTrue   (BootProbe::Judge (bad, limits, reason) == BootVerdict::NotBootable);
        Assert::AreEqual (std::string ("DOS reported an I/O error while loading from the disk."), reason);
    }



    //  A CP/M loader stops at the monitor after its message that no Z-80
    //  card was found. Casso doesn't emulate the card, so the disk isn't
    //  tested.
    TEST_METHOD (Judge_ACpmLoaderWithNoZ80Card_IsNotTested)
    {
        BootProbe::Limits  limits;
        std::string        reason;
        BootProbe::Trace   cpm    = MakeTrace (100, 1, 11, 22, 40);
        BootProbe::Trace   crash  = MakeTrace (100, 1, 11, 22, 40);



        cpm.rows   = { "NO Z-80 CARD FOUND", "*" };
        crash.rows = { "", "*" };

        Assert::IsTrue (BootProbe::Judge (cpm, limits, reason) == BootVerdict::NotTested);
        Assert::AreEqual (std::string (BootProbe::kpszNoZ80), reason);
        Assert::IsTrue (BootProbe::Judge (crash, limits, reason) == BootVerdict::DidNotBoot);
    }


    //  A GS/OS disk's boot code prints GS/OS REQUIRES APPLE IIGS HARDWARE
    //  and loops. Casso doesn't emulate the IIgs, so the disk isn't tested.
    TEST_METHOD (Judge_AGsOsDiskOnAnEightBitApple_IsNotTested)
    {
        BootProbe::Limits  limits;
        std::string        reason;
        BootProbe::Trace   gsos = MakeTrace (100, 1, 11, 22, 40);



        gsos.rows = { "", " GS/OS REQUIRES APPLE IIGS HARDWARE" };

        Assert::IsTrue (BootProbe::Judge (gsos, limits, reason) == BootVerdict::NotTested);
        Assert::AreEqual (std::string (BootProbe::kpszNoIIgs), reason);
    }


    //  An Apple /// disk's first sector is the SOS loader or code that
    //  addresses $A000, where the Apple /// loads it. A DOS 3.3 boot sector
    //  addresses $0800, and a WOZ image isn't read.
    TEST_METHOD (IsAppleIIIBoot_FindsSosAndAppleIIICode)
    {
        std::vector<Byte>  sos       (143360, 0);
        std::vector<Byte>  appleIII  (143360, 0);
        std::vector<Byte>  appleII   (143360, 0);
        const Byte         kSos[]    = { 0x4C, 0x6E, 0xA0, 'S', 'O', 'S', ' ', 'B', 'O', 'O', 'T' };
        const Byte         kIII[]    = { 0x78, 0xD8, 0x8D, 0x25, 0xA0, 0x20, 0x26, 0xA0 };
        const Byte         kII[]     = { 0x01, 0xA5, 0x27, 0xAD, 0xFE, 0x08, 0x20, 0x26, 0xA0, 0x8D, 0x25, 0xA0 };



        std::copy (std::begin (kSos), std::end (kSos), sos.begin());
        std::copy (std::begin (kIII), std::end (kIII), appleIII.begin());
        std::copy (std::begin (kII),  std::end (kII),  appleII.begin());

        Assert::IsTrue  (BootProbe::IsAppleIIIBoot (sos,      DiskFormat::Dsk), L"The SOS loader");
        Assert::IsTrue  (BootProbe::IsAppleIIIBoot (appleIII, DiskFormat::Po),  L"Code that addresses $A000");
        Assert::IsFalse (BootProbe::IsAppleIIIBoot (appleII,  DiskFormat::Dsk), L"Code that addresses $0800 as well");
        Assert::IsFalse (BootProbe::IsAppleIIIBoot (sos,      DiskFormat::Woz), L"A WOZ image");
    }


    //  The //c ROM's "Check Disk Drive." screen is a disk with no boot code.
    TEST_METHOD (Judge_TheCheckDiskDriveScreen_IsNotBootable)
    {
        BootProbe::Limits  limits;
        std::string        reason;
        BootProbe::Trace   blank  = MakeTrace (100, 1, 11, 22, 40);



        blank.rows = { "", "Check Disk Drive." };

        Assert::IsTrue (BootProbe::Judge (blank, limits, reason) == BootVerdict::NotBootable);
    }




    //  With DOS loaded, a lone prompt can be a quiet greeting program, but
    //  two prompts and nothing else, as Zork I's image ends, is a failed load.
    TEST_METHOD (IsBarePrompt_WithDos_TakesTwoPrompts)
    {
        BootProbe::Trace  trace = MakeTrace (100, 1, 11, 22, 40);



        trace.isTextMode = true;
        trace.hasDos     = true;

        trace.rows = { "", "]" };
        Assert::IsFalse (BootProbe::IsBarePrompt (trace), L"One prompt with DOS");

        trace.rows = { "]", "]" };
        Assert::IsTrue  (BootProbe::IsBarePrompt (trace), L"Two prompts with DOS");

        trace.hasDos = false;
        trace.rows   = { "", "]" };
        Assert::IsTrue  (BootProbe::IsBarePrompt (trace), L"One prompt without DOS");
    }




    //  A text screen is blank with fewer than four characters and no prompt,
    //  as the Wizardry I boot disk's sector image ends, with an ampersand in
    //  the middle; a bare prompt is a boot to BASIC. A graphics screen is
    //  blank with less than half a percent of its pixels lit.
    TEST_METHOD (IsBlank_IsAFewCharactersWithNoPrompt_OrAFewLitPixels)
    {
        static constexpr uint32_t  kBlack = 0xFF000000;
        static constexpr uint32_t  kWhite = 0xFFFFFFFF;
        std::vector<uint32_t>      dark (1000, kBlack);
        std::vector<uint32_t>      drawn (1000, kBlack);



        std::fill_n (dark.begin(), 4, kWhite);
        std::fill_n (drawn.begin(), 100, kWhite);

        Assert::IsTrue  (BootProbe::IsBlank ({ "", "                     &" }, true, {}), L"An ampersand alone");
        Assert::IsFalse (BootProbe::IsBlank ({ "]", "]" }, true, {}), L"A bare prompt");
        Assert::IsFalse (BootProbe::IsBlank ({ "    DOS VERSION 3.3  SYSTEM MASTER" }, true, {}), L"A line of text");
        Assert::IsTrue  (BootProbe::IsBlank ({}, false, dark), L"Four lit pixels in a thousand");
        Assert::IsFalse (BootProbe::IsBlank ({}, false, drawn), L"A tenth of the pixels lit");
    }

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


    //  An 800K or 400K sector image, or a 3.5-inch WOZ, is a 3.5-inch disk.
    TEST_METHOD (IsBlockZeroEmpty_IsAFirstBlockOfZeros)
    {
        std::vector<Byte>  volume (4 * 512, 0);



        Assert::IsTrue (BootProbe::IsBlockZeroEmpty (volume));

        volume[1] = 0x01;
        Assert::IsFalse (BootProbe::IsBlockZeroEmpty (volume), L"a boot loader's first bytes");

        volume[1]   = 0;
        volume[512] = 0xFF;
        Assert::IsTrue (BootProbe::IsBlockZeroEmpty (volume), L"block 1 isn't the boot block");
    }


    TEST_METHOD (IsThreeAndAHalf_IsTheImagesSize_OrItsWozDiskType)
    {
        std::vector<Byte>  woz35 (80, 0);
        std::vector<Byte>  woz525 (80, 0);



        for (std::vector<Byte> * woz : { &woz35, &woz525 })
        {
            std::copy_n ("WOZ2\xFF\x0A\x0D\x0A", 8, woz->begin());
            std::copy_n ("INFO", 4, woz->begin() + 12);
            (*woz)[16] = 60;
            (*woz)[20] = 2;
        }

        woz35[21]  = 2;
        woz525[21] = 1;

        Assert::IsTrue  (BootProbe::IsThreeAndAHalf (std::vector<Byte> (k800KBytes, 0), DiskFormat::Po));
        Assert::IsTrue  (BootProbe::IsThreeAndAHalf (std::vector<Byte> (k800KBytes / 2, 0), DiskFormat::Po), L"a single-sided disk");
        Assert::IsFalse (BootProbe::IsThreeAndAHalf (std::vector<Byte> (NibbleFormat::kImageByteSize, 0), DiskFormat::Po));
        Assert::IsTrue  (BootProbe::IsThreeAndAHalf (woz35, DiskFormat::Woz));
        Assert::IsFalse (BootProbe::IsThreeAndAHalf (woz525, DiskFormat::Woz));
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

private:

    static constexpr size_t  k800KBytes = 1600 * 512;
};
