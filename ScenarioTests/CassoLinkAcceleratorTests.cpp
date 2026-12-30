#include "Pch.h"

#include "Assembler.h"
#include "Cpu.h"
#include "EhmTestHelper.h"
#include "EmulatorLink.h"
#include "GuestSession.h"
#include "InstructionSetProvider.h"
#include "TestMachine.h"
#include "CassoLink/LinkProgram.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkAcceleratorTests
//
//  The //c Plus's accelerator as CassoLink's program uses it: a small guest
//  program calls the firmware at $C7C7 for Read Accelerator and Write
//  Accelerator, writes $C05A and $C05B directly as the shim does, and times
//  loops with and without a port's I/O in them.
//
//  Before it starts, the test loads the link program at $0800 and fills the
//  zero page, the stack, and the rest of RAM below $C000 with a pattern. The
//  guest program's stack is the link program's. Afterward every byte is
//  compared.
//
//  The guest writes a mark's number to kMark to start a time and 0 to end it.
//  Times are in the machine's time, so a loop takes a quarter as long at
//  4 MHz.
//
//  On demand only: one test on Casso's //c Plus, and one on MAME's apple2cp in
//  a process with no window, on the same guest program. Each fails if its
//  machine isn't installed.
//
////////////////////////////////////////////////////////////////////////////////

//  A Read Accelerator call after each step puts the control word at `words`,
//  two bytes each. A default bit is 1 for a slow port: bit 0 is the speaker
//  and bits 1 to 7 are ports 1 to 7.
static constexpr const char * s_kpszGuest = R"(
        .org $6000

MARK    = $6800
FLAGS   = $6804
words   = $6810
LONG    = 64
SHORT   = 8

        sei
        cld
        ldx #$FF
        txs
        lda $C07F               ; bit 7 clear with double hi-res on
        sta FLAGS
        ldx #<words             ; the word as the ROM set it
        jsr rdword
        ldx #1                  ; no port
        ldy #$00
        jsr timed
        ldx #2                  ; port 2, the modem port
        ldy #$A9
        jsr timed
        ldx #3                  ; port 1, the printer port
        ldy #$99
        jsr timed
        ldx #4                  ; port 6, the drive
        ldy #$EC
        jsr timed

        jsr turnoff             ; the shim's 1 MHz
        ldx #<words+2
        jsr rdword
        ldx #6
        ldy #$00
        jsr timed

        lda words               ; port 2's bit clear
        and #$FB
        jsr wrlow
        lda $C07F
        sta FLAGS+1
        ldx #<words+4
        jsr rdword
        ldx #7
        ldy #$00
        jsr timed
        ldx #8
        ldy #$A9
        jsr timed
        ldx #9
        ldy #$99
        jsr timed
        ldx #10
        ldy #$EC
        jsr timed

        jsr turnoff             ; 1 MHz by the direct writes, and fast again
        ldx #<words+6
        jsr rdword
        ldx #11
        ldy #$00
        jsr timed
        jsr turnon
        ldx #<words+8
        jsr rdword
        ldx #12
        ldy #$00
        jsr timed
        ldx #13
        ldy #$A9
        jsr timed

        jsr settle              ; 1 MHz by a read of $C0D0
        bit $C0D0
        ldx #14
        ldy #$00
        lda #SHORT
        jsr timenow
        jsr settle
        bit $C0D0
        ldx #15
        ldy #$00
        lda #LONG
        jsr timenow
        ldx #<words+10
        jsr rdword
        ldx #16
        ldy #$A9
        jsr timed

        jsr settle              ; the ROM's Wait, with port 1 at 1 MHz
        lda #17
        sta MARK
        lda #60
        jsr $FCA8
        lda #0
        sta MARK

        lda words               ; port 1's bit clear, and port 2's set
        and #$FD
        jsr wrlow
        ldx #18
        ldy #$A9
        jsr timed
        ldx #19
        ldy #$99
        jsr timed
        jsr settle
        lda #20
        sta MARK
        lda #60
        jsr $FCA8
        lda #0
        sta MARK

        lda words               ; the word the ROM set, written back
        jsr wrlow
        ldx #<words+12
        jsr rdword
        ldx #21
        ldy #$A9
        jsr timed
        ldx #22
        ldy #$00
        jsr timed
        lda #$FF
        sta MARK
done:   jmp done

; timed: the mark in X around SHORT times 256 rounds of 9 cycles, each with a read of
; $C0 and the low byte in Y, after a wait past any slowdown.
timed:  jsr settle
        lda #SHORT
timenow: sty port+1
        stx MARK
        tay
        ldx #0
port:   lda $C000
        dex
        bne port
        dey
        bne port
        sty MARK
        rts

; settle: 330,000 cycles with no I/O, 82 ms at 4 MHz. X and Y are saved.
settle: txa
        pha
        tya
        pha
        ldx #0
        ldy #0
stloop: dex
        bne stloop
        dey
        bne stloop
        pla
        tay
        pla
        tax
        rts

; rdword: Read Accelerator into words' page at X.
rdword: lda #>words
        pha
        txa
        pha
        lda #$05
        pha
        jsr $C7C7
        rts

; wrlow: Write Accelerator with the low byte in A and the high byte the ROM
; set. ROM 05 takes the control word on the stack in place of a pointer.
wrlow:  tax
        lda words+1
        pha
        txa
        pha
        lda #$06
        pha
        lda #23
        sta MARK
        jsr $C7C7
        ldx #0
        stx MARK
        sta FLAGS+2
        rts

unlock: lda #$5A
        sta $C05A
        sta $C05A
        sta $C05A
        sta $C05A
        rts
turnoff: jsr unlock
        lda #$02
        sta $C05A
        bne lock
turnon: jsr unlock
        lda #$08
        sta $C05B
lock:   lda #$A5
        sta $C05A
        rts
)";





TEST_CLASS (CassoLinkAcceleratorTests)
{
public:

    static constexpr Word    kGuest        = 0x6000;
    static constexpr Word    kGuestEnd     = 0x6900;
    static constexpr Word    kMark         = 0x6800;
    static constexpr Word    kFlags        = 0x6804;
    static constexpr Word    kWords        = 0x6810;
    static constexpr Word    kStackStart   = 0x01E0;
    static constexpr Word    kTextStart    = 0x0400;
    static constexpr Word    kTextEnd      = 0x0800;
    static constexpr size_t  kRamBytes     = 0xC000;
    static constexpr Byte    kDoneMark     = 0xFF;
    static constexpr double  kShortCycles  = 8.0 * 256.0 * 9.0;
    static constexpr double  kLongCycles   = 64.0 * 256.0 * 9.0;
    static constexpr Byte    kDefaultMask  = 0x67;
    static constexpr Word    kRomIdAddress = 0xFBB3;
    static constexpr Byte    kMainRomId    = 0x06;

    //  The result of a run: each mark's seconds, and RAM before and after it.
    struct Outcome
    {
        std::map<int, double>  seconds;
        std::vector<Byte>      before;
        std::vector<Byte>      after;
    };

    static std::vector<Byte>  AssembleGuest()
    {
        Cpu             cpu;
        Assembler       assembler (InstructionSetProvider (cpu.GetInstructionSet()));
        AssemblyResult  result = assembler.Assemble (s_kpszGuest);



        Assert::IsTrue (result.success, L"the guest program assembles");
        Assert::AreEqual<Word> (kGuest, result.startAddress);
        Assert::IsTrue (kGuest + result.bytes.size() <= kMark, L"the guest program ends below its marks");
        return result.bytes;
    }

    //  RAM as the guest starts: a pattern, the link program at $0800, and the
    //  guest. The text page has the ROM's bytes, as the machine's screen holes
    //  are there.
    static std::vector<Byte>  MakeMemory()
    {
        static constexpr int  kStep = 37;

        std::vector<Byte>  memory (kRamBytes);
        std::vector<Byte>  program;
        std::vector<Byte>  guest  = AssembleGuest();
        std::string        errors;



        AssertSucceeded (LinkProgram::AssembleProgram (program, errors));

        for (size_t at = 0; at < memory.size(); at++)
        {
            memory[at] = (Byte) (at * kStep + (at >> 8) + 1);
        }

        std::copy (program.begin(), program.end(), memory.begin() + LinkProgram::kProgramAddress);
        std::fill (memory.begin() + kGuest, memory.begin() + kGuestEnd, (Byte) 0);
        std::copy (guest.begin(), guest.end(), memory.begin() + kGuest);
        return memory;
    }

    static bool  IsText (size_t at)
    {
        return at >= kTextStart && at < kTextEnd;
    }

    //  The rate a loop of `cycles` ran at, in MHz.
    static double  GetMhz (const Outcome & outcome, int mark, double cycles = kShortCycles)
    {
        auto  found = outcome.seconds.find (mark);



        Assert::IsTrue (found != outcome.seconds.end(), std::format (L"mark {} was timed", mark).c_str());
        return cycles / found->second / 1e6;
    }

    static int  GetWord (const Outcome & outcome, int index)
    {
        return outcome.after[kWords + index * 2] | (outcome.after[kWords + index * 2 + 1] << 8);
    }

    static void  LogOutcome (const char * machine, const Outcome & outcome)
    {
        static const std::vector<std::pair<int, const char *>>  kLoops =
        {
            { 1,  "ROM's word, no port"            }, { 2,  "ROM's word, port 2"             },
            { 3,  "ROM's word, port 1"             }, { 4,  "ROM's word, port 6"             },
            { 6,  "turned off directly, no port"   }, { 7,  "port 2's bit clear, no port"    },
            { 8,  "port 2's bit clear, port 2"     }, { 9,  "port 2's bit clear, port 1"     },
            { 10, "port 2's bit clear, port 6"     }, { 11, "turned off directly, no port"   },
            { 12, "turned on directly, no port"    }, { 13, "turned on directly, port 2"     },
            { 14, "after $C0D0, no port"           }, { 16, "after $C0D0 has ended, port 2"  },
            { 18, "port 1's bit clear, port 2"     }, { 19, "port 1's bit clear, port 1"     },
            { 21, "word written back, port 2"      }, { 22, "word written back, no port"     },
        };

        std::string  text = std::format ("{}\n", machine);



        for (const auto & [mark, what] : kLoops)
        {
            text += std::format ("  {:<32} {:.2f} MHz\n", what, GetMhz (outcome, mark));
        }

        text += std::format ("  after $C0D0, a loop of {:.0f} cycles   {:.1f} ms\n", kLongCycles, outcome.seconds.at (15) * 1000.0);
        text += std::format ("  the ROM's Wait of 60              {:.1f} ms, {:.1f} ms with port 1's bit clear\n", outcome.seconds.at (17) * 1000.0, outcome.seconds.at (20) * 1000.0);
        text += std::format ("  Write Accelerator                 {:.2f} ms, returns ${:02X}\n", outcome.seconds.at (23) * 1000.0, outcome.after[kFlags + 2]);
        text += std::format ("  $C07F before ${:02X}, after a write ${:02X}\n", outcome.after[kFlags], outcome.after[kFlags + 1]);
        text += "  control words:";

        for (int each = 0; each < 7; each++)
        {
            text += std::format (" ${:04X}", GetWord (outcome, each));
        }

        text += "\n  RAM changed:";

        for (size_t at = 0; at < kRamBytes; at++)
        {
            bool  isGuests = (at >= kStackStart && at < 0x0200) || (at >= kGuest && at < kGuestEnd);

            if (!isGuests && outcome.before[at] != outcome.after[at])
            {
                text += std::format (" ${:04X}={:02X}", at, outcome.after[at]);
            }
        }

        Logger::WriteMessage ((text + "\n").c_str());
    }

    static void  CheckOutcome (const Outcome & outcome)
    {
        static constexpr double  kFastMhz = 3.5;
        static constexpr double  kSlowMhz = 1.1;

        int  first = GetWord (outcome, 0);



        Assert::AreEqual<int> (kDefaultMask, first & 0xFF, L"the ROM's word has the speaker and ports 1, 2, 5, and 6 slow");
        Assert::IsTrue (GetMhz (outcome, 1) > kFastMhz,  L"the machine starts fast");
        Assert::IsTrue (GetMhz (outcome, 2) < kSlowMhz,  L"port 2's I/O slows it");
        Assert::IsTrue (GetMhz (outcome, 3) < kSlowMhz,  L"port 1's I/O slows it");
        Assert::IsTrue (GetMhz (outcome, 4) < kSlowMhz,  L"port 6's I/O slows it");

        Assert::AreEqual (first, GetWord (outcome, 1), L"the shim's direct writes don't change the control word");
        Assert::IsTrue (GetMhz (outcome, 6) < kSlowMhz,  L"and turn the accelerator off");

        Assert::AreEqual<int> (kDefaultMask & 0xFB, GetWord (outcome, 2) & 0xFF, L"Write Accelerator sets the word");
        Assert::IsTrue (GetMhz (outcome, 7) > kFastMhz,  L"and turns the accelerator on");
        Assert::IsTrue (GetMhz (outcome, 8) > kFastMhz,  L"port 2's I/O doesn't slow it with its bit clear");
        Assert::IsTrue (GetMhz (outcome, 9) < kSlowMhz,  L"port 1's does");
        Assert::IsTrue (GetMhz (outcome, 10) < kSlowMhz, L"and port 6's does");

        Assert::AreEqual (GetWord (outcome, 2), GetWord (outcome, 3), L"$C05A doesn't change the word");
        Assert::AreEqual (GetWord (outcome, 2), GetWord (outcome, 4), L"nor does $C05B");
        Assert::IsTrue (GetMhz (outcome, 11) < kSlowMhz, L"$C05A sets 1 MHz");
        Assert::IsTrue (GetMhz (outcome, 12) > kFastMhz, L"$C05B sets the fast speed");
        Assert::IsTrue (GetMhz (outcome, 13) > kFastMhz, L"and port 2's I/O runs fast");

        Assert::AreEqual (GetWord (outcome, 2), GetWord (outcome, 5), L"a read of $C0D0 doesn't change the word");
        Assert::IsTrue (GetMhz (outcome, 14) < kSlowMhz, L"and sets 1 MHz");
        Assert::IsTrue (GetMhz (outcome, 15, kLongCycles) > kSlowMhz, L"for a time");
        Assert::IsTrue (GetMhz (outcome, 16) > kFastMhz, L"after which the machine is fast");

        Assert::IsTrue (GetMhz (outcome, 18) < kSlowMhz, L"port 2's I/O slows it with only bit 1 clear");
        Assert::IsTrue (GetMhz (outcome, 19) > kFastMhz, L"and port 1's doesn't");

        Assert::AreEqual (first & 0xFF, GetWord (outcome, 6) & 0xFF, L"the ROM's word is written back");
        Assert::IsTrue (GetMhz (outcome, 21) < kSlowMhz, L"and port 2's I/O slows the machine again");
        Assert::IsTrue (GetMhz (outcome, 22) > kFastMhz, L"which is fast without it");

        //  The firmware counts in $00 and doesn't put it back.
        for (size_t at = 1; at < kRamBytes; at++)
        {
            bool  isGuests = (at >= kStackStart && at < 0x0200) || (at >= kGuest && at < kGuestEnd);

            if (!isGuests && !IsText (at))
            {
                Assert::AreEqual (outcome.before[at], outcome.after[at], std::format (L"${:04X}", at).c_str());
            }
        }
    }

    TEST_METHOD (OnDemand_TheAccelerator_RunsFastWithThePortsBitClear_OnCassosApple2cPlus)
    {
        static constexpr uint64_t  kSettle = 30'000'000;
        static constexpr uint64_t  kCap    = 60'000'000;

        TestMachine        machine ("Apple2cPlus");
        Outcome            outcome;
        std::vector<Byte>  memory = MakeMemory();
        MemoryBus        & bus    = machine.GetMemoryBus();
        double             clock  = (double) machine.GetConfig().clockSpeed;
        uint64_t           spent  = 0;
        uint64_t           began  = 0;
        Byte               mark   = 0;
        Byte               now    = 0;



        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);
        machine.GetRunner().RunCycles (kSettle);
        Assert::AreEqual<Byte> (kMainRomId, bus.ReadByte (kRomIdAddress), L"the main half of the ROM is switched in, as the firmware's calls require");

        for (size_t at = 0; at < memory.size(); at++)
        {
            if (!IsText (at))
            {
                bus.WriteByte ((Word) at, memory[at]);
            }
        }

        for (size_t at = 0; at < kRamBytes; at++)
        {
            outcome.before.push_back (bus.ReadByte ((Word) at));
        }

        machine.GetCpu()->SetPC (kGuest);

        while (mark != kDoneMark && spent < kCap)
        {
            spent += machine.GetRunner().StepOne();
            now    = bus.ReadByte (kMark);

            if (now != mark && mark != 0)
            {
                outcome.seconds[mark] = (double) (spent - began) / clock;
            }

            began = (now != mark) ? spent : began;
            mark  = now;
        }

        Assert::IsTrue (mark == kDoneMark, std::format (L"the guest program finishes; mark {}, PC ${:04X}, {} cycles", mark, machine.GetCpu()->GetPC(), spent).c_str());

        for (size_t at = 0; at < kRamBytes; at++)
        {
            outcome.after.push_back (bus.ReadByte ((Word) at));
        }

        LogOutcome ("Casso's //c Plus", outcome);
        CheckOutcome (outcome);
    }

    //  MAME runs with a Lua script that writes RAM once the ROM has started,
    //  starts the guest, times its marks in the machine's time, and writes RAM
    //  to a file before and after.
    static void  WriteScript (const std::filesystem::path & folder)
    {
        std::ofstream  lua (folder / "accelerator.lua");



        lua << "local folder = [[" << folder.string() << "\\]]\n"
            << "local cpu    = manager.machine.devices[':maincpu']\n"
            << "local space  = cpu.spaces['program']\n"
            << "local frames, mark, began, isDone = 0, 0, 0, false\n"
            << "local times  = {}\n"
            << "local function save (name)\n"
            << "  local bytes = {}\n"
            << "  for at = 0, 0xBFFF do bytes[#bytes + 1] = string.char (space:read_u8 (at)) end\n"
            << "  local out = io.open (folder .. name, 'wb')\n"
            << "  out:write (table.concat (bytes))\n"
            << "  out:close()\n"
            << "end\n"
            << "local function onmark (offset, data, mask)\n"
            << "  local now = manager.machine.time:as_double()\n"
            << "  if data == mark then return end\n"
            << "  if mark ~= 0 then times[#times + 1] = string.format ('%d %.9f', mark, now - began) end\n"
            << "  mark, began = data, now\n"
            << "  isDone = data == 0xFF\n"
            << "end\n"
            << "accelHook = emu.add_machine_frame_notifier (function()\n"
            << "  frames = frames + 1\n"
            << "  if frames == 180 then\n"
            << "    local input = io.open (folder .. 'memory.bin', 'rb')\n"
            << "    local bytes = input:read ('a')\n"
            << "    input:close()\n"
            << "    for at = 0, 0xBFFF do\n"
            << "      if at < 0x400 or at >= 0x800 then space:write_u8 (at, bytes:byte (at + 1)) end\n"
            << "    end\n"
            << "    save ('before.bin')\n"
            << "    accelTap = space:install_write_tap (0x6800, 0x6800, 'mark', onmark)\n"
            << "    cpu.state['PC'].value = 0x6000\n"
            << "  end\n"
            << "  if isDone then\n"
            << "    isDone = false\n"
            << "    save ('after.bin')\n"
            << "    local out = io.open (folder .. 'times.txt', 'w')\n"
            << "    out:write (table.concat (times, '\\n'), '\\n')\n"
            << "    out:close()\n"
            << "    manager.machine:exit()\n"
            << "  end\n"
            << "end)\n";
    }

    static std::vector<Byte>  ReadHostFile (const std::filesystem::path & path)
    {
        std::ifstream  in (path, std::ios::binary);



        return std::vector<Byte> (std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>());
    }

    TEST_METHOD (OnDemand_TheAccelerator_RunsFastWithThePortsBitClear_OnMamesApple2cPlus)
    {
        static constexpr DWORD  kLimitMs = 120'000;

        std::filesystem::path  mame    = std::filesystem::path (EmulatorLink::GetSetting ("LOCALAPPDATA")) / "Programs" / "MAME" / "mame.exe";
        std::filesystem::path  folder  = std::filesystem::temp_directory_path() / std::format ("CassoAccelerator-{}", GetCurrentProcessId());
        EmulatorLink::Process  emulator;
        Outcome                outcome;
        int                    mark    = 0;
        double                 seconds = 0.0;
        DWORD                  waited  = 0;



        Assert::IsTrue (std::filesystem::exists (mame), L"MAME is installed in %LOCALAPPDATA%\\Programs\\MAME");
        std::filesystem::remove_all (folder);
        std::filesystem::create_directories (folder);
        EmulatorLink::WriteHostFile (folder / "memory.bin", MakeMemory());
        WriteScript (folder);

        emulator.Start (std::format (L"\"{}\" apple2cp -skip_gameinfo -nothrottle -video none -sound none -seconds_to_run 60 -cfg_directory \"{}\" -nvram_directory \"{}\" -autoboot_delay 0 -autoboot_script \"{}\"",
                                     mame.wstring(), folder.wstring(), folder.wstring(), (folder / "accelerator.lua").wstring()),
                        mame.parent_path());
        waited = WaitForSingleObject (emulator.process.hProcess, kLimitMs);
        Assert::AreEqual<DWORD> (WAIT_OBJECT_0, waited, L"MAME ends within the limit");

        {
            std::ifstream  times (folder / "times.txt");

            while (times >> mark >> seconds)
            {
                outcome.seconds[mark] = seconds;
            }
        }

        outcome.before = ReadHostFile (folder / "before.bin");
        outcome.after  = ReadHostFile (folder / "after.bin");
        std::filesystem::remove_all (folder);
        Assert::AreEqual (kRamBytes, outcome.before.size(), L"the script wrote RAM before the guest ran");
        Assert::AreEqual (kRamBytes, outcome.after.size(),  L"and after it");

        LogOutcome ("MAME's //c Plus", outcome);
        CheckOutcome (outcome);
    }
};
