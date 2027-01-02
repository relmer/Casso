#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Cpu.h"
#include "DiskCheck/BootProbe.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbeTests
//
//  The verdict on a booted disk image, from the samples of its run.
//  BootProbeRunTests boots the images.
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



    //  A CP/M loader stops at the monitor after its message that no Z80
    //  card was found.
    TEST_METHOD (Judge_ACpmLoaderWithNoZ80Card_IsNotTested)
    {
        BootProbe::Limits  limits;
        std::string        reason;
        BootProbe::Trace   cpm    = MakeTrace (100, 1, 11, 22, 40);
        BootProbe::Trace   crash  = MakeTrace (100, 1, 11, 22, 40);



        crash.rows = { "", "*" };

        for (const char * message : { "NO Z-80 CARD FOUND", "NO A.E. Z-80 PLUS CARD", "CAN'T FIND STUPID CARD." })
        {
            cpm.rows = { message, "*" };

            Assert::IsTrue (BootProbe::Judge (cpm, limits, reason) == BootVerdict::NotTested);
            Assert::AreEqual (std::string (BootProbe::kpszNoZ80), reason);
        }

        Assert::IsTrue (BootProbe::Judge (crash, limits, reason) == BootVerdict::DidNotBoot);
    }


    //  CP/M's A> prompt on a machine with a Z80 card is a boot. The 6502
    //  doesn't move while the Z80 runs, which without the prompt is a short
    //  loop. On another machine, and in the middle of a line, A> isn't a prompt.
    TEST_METHOD (Judge_TheCpmPrompt_IsABoot)
    {
        BootProbe::Limits  limits;
        std::string        reason;
        BootProbe::Trace   cpm    = MakeTrace (100, 1, 11, 22, 40);



        cpm.hasZ80    = true;
        cpm.rows      = { "44K CP/M VERS. 2.23", "", "A>_", "" };
        cpm.endPcs    = { 0x0E10, 0x0E10 };
        cpm.loopBytes = { 0x8D, 0x00, 0xC4 };

        Assert::IsTrue   (BootProbe::Judge (cpm, limits, reason) == BootVerdict::Booted);
        Assert::AreEqual (std::string ("CP/M booted to the A> prompt."), reason);

        cpm.rows[2] = "A>DIR";
        Assert::IsTrue (BootProbe::Judge (cpm, limits, reason) == BootVerdict::Unclear, L"A> isn't the end of the screen");

        cpm.rows[2] = "A>";
        cpm.hasZ80  = false;
        Assert::IsTrue (BootProbe::Judge (cpm, limits, reason) == BootVerdict::Unclear, L"No Z80 card");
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


private:

    static constexpr size_t  k800KBytes = 1600 * 512;

    //  The messages SOS's loader, SOS and the Apple /// ROM print when a boot
    //  fails. A program's error with some of the same words is a boot, and so
    //  is a prompt that is an error on an Apple II.
    TEST_METHOD (Judge_TheMessagesOfSos_OnAnAppleIII)
    {
        struct Case
        {
            std::vector<std::string>  rows;
            BootVerdict               verdict = BootVerdict::Unclear;
        };

        BootProbe::Limits        limits;
        std::string              reason;
        BootProbe::Trace         trace  = MakeTrace (100, 1, 11, 22, 40);
        const std::vector<Case>  kCases =
        {
            { { "", "        FILE 'SOS.KERNEL' NOT FOUND" },  BootVerdict::NotBootable },
            { { "", "INTERPRETER FILE NOT FOUND" },           BootVerdict::NotBootable },
            { { "", "DRIVER FILE NOT FOUND" },                BootVerdict::NotBootable },
            { { "", "                I/O ERROR" },            BootVerdict::NotBootable },
            { { "RETRY" },                                    BootVerdict::NotBootable },
            { { "INVALID KERNEL FILE:" },                     BootVerdict::DidNotBoot  },
            { { "INCOMPATIBLE INTERPRETER" },                 BootVerdict::DidNotBoot  },
            { { "SYSTEM FAILURE = $01" },                     BootVerdict::DidNotBoot  },
            { { "Business BASIC", "?FILE NOT FOUND ERROR", ")" }, BootVerdict::Booted  },
            { { "Business BASIC", "?I/O ERROR", ")" },        BootVerdict::Booted      },
            { { "Menu", "", "*" },                            BootVerdict::Booted      },
        };



        trace.isAppleIII = true;

        for (const Case & each : kCases)
        {
            trace.rows = each.rows;

            Assert::IsTrue (BootProbe::Judge (trace, limits, reason) == each.verdict, TextEncoding::NarrowToWide (each.rows.back() + ": " + reason).c_str());
        }
    }

    //  SOS runs at $C100 and up, where an Apple II has its boot ROMs.
    TEST_METHOD (CountCrashSigns_OnAnAppleIII_CountsNoBootRomEntries)
    {
        BootProbe::Trace           trace;
        std::vector<CpuTraceStep>  steps (4);



        for (CpuTraceStep & step : steps)
        {
            step.pc = 0xC600;
        }

        BootProbe::CountCrashSigns (steps, [] (Byte) { return true; }, trace);
        Assert::AreEqual ((uint64_t) 4, trace.endBootRomEntries);

        trace.isAppleIII = true;
        BootProbe::CountCrashSigns (steps, [] (Byte) { return true; }, trace);
        Assert::AreEqual ((uint64_t) 0, trace.endBootRomEntries);
    }
};
