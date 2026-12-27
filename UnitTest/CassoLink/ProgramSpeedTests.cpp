#include "Pch.h"

#include "../EhmTestHelper.h"

#include "CassoLink/Session/RawWritePass.h"
#include "CassoLink/Session/TrackMeasures.h"
#include "CaptureModuleCpu.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SpeedCpu
//
//  The link program on a 6502 with flat memory and the identification bytes
//  of a IIgs, a //c Plus, or an enhanced //e. The IIgs's speed register is at
//  $C036. The //c Plus's accelerator has its firmware's two calls at $C7C7
//  and its registers at $C05A and $C05B, and an access to port 5's or port
//  6's I/O sets 1 MHz for 50 ms. The drive's latch is $FF at every read, so a
//  search for an address field ends without one.
//
////////////////////////////////////////////////////////////////////////////////

class SpeedCpu : public CaptureModuleCpu
{
public:
    enum class Machine { IIe, IIgs, IIcPlus };

    static constexpr Word      kSpeed       = 0xC036;
    static constexpr Word      kLock        = 0xC05A;
    static constexpr Word      kPort5       = 0xC0D0;
    static constexpr Word      kPort6       = 0xC0E0;
    static constexpr Word      kPort6End    = 0xC0F0;
    static constexpr Word      kLatch       = 0xC0EC;
    static constexpr Word      kZipCall     = 0xC7C7;
    static constexpr Word      kZipWord     = 0x0350;
    static constexpr Word      kDhiresOff   = 0xC05F;
    static constexpr Byte      kFastBit     = 0x80;
    static constexpr Byte      kDefaultWord = 0x67;
    static constexpr uint64_t  kSlowdown    = 50'000;

    Machine            machine      = Machine::IIe;
    uint64_t           portAccessed = 0;
    bool               wasAccessed  = false;
    bool               isDhiresOff  = false;
    std::vector<Byte>  speedWrites;
    std::vector<Byte>  lockWrites;

    Byte  ReadByteSlow (Word address) override
    {
        if (address == kPort5 || (address >= kPort6 && address < kPort6End))
        {
            portAccessed = cycles;
            wasAccessed  = true;
        }

        return address == kLatch ? 0xFF : CaptureModuleCpu::ReadByteSlow (address);
    }

    void  WriteByte (Word address, Byte value) override
    {
        if (address == kSpeed)
        {
            speedWrites.push_back (value);
        }
        else if (address == kLock)
        {
            lockWrites.push_back (value);
        }
        else if (address == kDhiresOff)
        {
            isDhiresOff = true;
        }

        CaptureModuleCpu::WriteByte (address, value);
    }

    void  LoadAs (Machine kind, const std::string & source)
    {
        //  Read Accelerator and Write Accelerator: the return address, then the
        //  command, then the control word or a pointer to a place for it.
        static constexpr Byte  s_kZipFirmware[] =
        {
            0x68, 0x8D, 0x52, 0x03, 0x68, 0x8D, 0x53, 0x03, 0x68, 0xAA, 0x68, 0x85, 0x00, 0x68, 0x85, 0x01,   // PLA and STA for each, the command in X
            0xE0, 0x05, 0xD0, 0x0F,                                                                           // CPX #5, BNE to the write
            0xA0, 0x00, 0xAD, 0x50, 0x03, 0x91, 0x00, 0xC8, 0xAD, 0x51, 0x03, 0x91, 0x00, 0xD0, 0x0A,         // the word through the pointer
            0xA5, 0x00, 0x8D, 0x50, 0x03, 0xA5, 0x01, 0x8D, 0x51, 0x03,                                       // the word stored
            0xAD, 0x53, 0x03, 0x48, 0xAD, 0x52, 0x03, 0x48, 0xA9, 0x00, 0x60                                  // back, with 0 in A
        };

        LoadWith (source);
        machine = kind;

        Poke (0xFBB3, 0x06);
        Poke (0xFBC0, kind == Machine::IIcPlus ? 0x00 : 0xE0);
        Poke (0xFBBF, 0x05);
        Poke (0xFE1F, kind == Machine::IIgs ? 0x18 : 0x60);
        Poke (0xFE20, 0x60);

        for (size_t at = 0; at < std::size (s_kZipFirmware); at++)
        {
            Poke ((Word) (kZipCall + at), s_kZipFirmware[at]);
        }

        Poke (kZipWord, kDefaultWord);
        Poke ((Word) (kZipWord + 1), 0);
    }

    //  The program from its entry to its wait for a request, on a machine the
    //  shim set to 1 MHz with `shimGs` stored, and with $C036 `speed`.
    void  Start (Machine kind, Byte shimGs, Byte speed, const std::string & source = LinkProgram::GetBlockModuleSource())
    {
        LoadAs (kind, source);
        Poke (GetProgramSymbol ("SHIMGS"), shimGs);
        Poke (kSpeed, speed);

        RegPC() = GetProgramSymbol ("entry");
        Assert::IsTrue (RunTo (GetProgramSymbol ("mnwait")), L"the program starts");
    }

    bool  IsSlow()
    {
        if (machine == Machine::IIgs)
        {
            return (Peek (kSpeed) & kFastBit) == 0;
        }

        return machine == Machine::IIe || (wasAccessed && cycles - portAccessed < kSlowdown);
    }

    //  Runs from `from` to `until`. Each pass of `loop` is at 1 MHz, and there
    //  is at least one. The message is built for a failure alone, as a loop
    //  has thousands of passes.
    void  AssertSlowAt (Word loop, Word from, Word until, const wchar_t * what)
    {
        uint64_t  start  = cycles;
        int       passes = 0;



        RegPC() = from;

        while (RegPC() != until && cycles - start < kMaxCycles)
        {
            if (RegPC() == loop)
            {
                passes++;

                if (!IsSlow())
                {
                    Assert::Fail (std::format (L"{}: pass {} is at 1 MHz", what, passes).c_str());
                }
            }

            cycles += StepAndCountCycles();
        }

        Assert::AreEqual<int> (until, RegPC(), std::format (L"{} ends", what).c_str());
        Assert::IsTrue (passes > 0, std::format (L"{}: the loop runs", what).c_str());
    }

    //  The same for a subroutine, with `a` in A and `x` in X, after which a IIgs
    //  is fast.
    void  AssertSlowIn (const char * routine, Word loop, Byte a = 0, Byte x = 0)
    {
        std::wstring  what = TextEncoding::NarrowToWide (routine);



        Poke (kStub, 0x20);
        PokeWord ((Word) (kStub + 1), GetProgramSymbol (routine));
        RegSP()      = 0xFF;
        RegA()       = a;
        RegX()       = x;
        RegY()       = 0;
        wasAccessed  = false;

        AssertSlowAt (loop, kStub, (Word) (kStub + 3), what.c_str());
        Assert::IsTrue (machine != Machine::IIgs || !IsSlow(), (what + L": fast after it").c_str());
        Assert::AreEqual<int> (0, Peek (GetProgramSymbol ("nslow")), (what + L": no slow without a fast").c_str());
    }

    Word  GetZipWord() { return (Word) (Peek (kZipWord) | (Peek ((Word) (kZipWord + 1)) << 8)); }
};





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramSpeedTests
//
//  The machine's speed while the link program runs on a IIgs and a //c Plus:
//  fast, except in the code counted in cycles, and as the shim found it once
//  the program ends.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ProgramSpeedTests)
{
public:

    using Machine = SpeedCpu::Machine;

    static constexpr Machine  kBoth[]     = { Machine::IIgs, Machine::IIcPlus };
    static constexpr Byte     kWasFast    = 0x81;   // machspd as the shim stores it, on a IIgs
    static constexpr Byte     kSpeedSaved = 0x85;   // and with the motor bit the program adds
    static constexpr Byte     kZipFast    = 0x82;   // machspd on a //c Plus
    static constexpr Byte     kZipWasOff  = 0x02;
    static constexpr Byte     kDiskSlot   = 0x60;
    static constexpr Byte     kIigsSlow   = 0x04;   // $C036 at 1 MHz, with slot 6's motor bit set

    static const std::vector<Byte> &  Off()
    {
        static const std::vector<Byte>  s_kOff = { 0x5A, 0x5A, 0x5A, 0x5A, 0x02, 0xA5 };



        return s_kOff;
    }

    static void  StartEither (SpeedCpu & cpu, Machine kind, const std::string & source = LinkProgram::GetBlockModuleSource())
    {
        cpu.Start (kind, kind == Machine::IIgs ? kWasFast : kZipFast, kind == Machine::IIgs ? kIigsSlow : 0, source);
    }

    static void  PokePayload (SpeedCpu & cpu, const std::vector<Byte> & payload)
    {
        Word  at = cpu.GetProgramSymbol ("PKTBUF");



        for (Byte value : payload)
        {
            cpu.Poke (at++, value);
        }
    }

    //  The assembler's cache has the program and the block module, so no
    //  test's time has their assembly in it.
    TEST_CLASS_INITIALIZE (AssembleTheProgramAndBlockModule)
    {
        std::vector<Byte>  bytes;
        std::string        errors;



        AssertSucceeded (LinkProgram::AssembleProgram (bytes, errors));
        AssertSucceeded (LinkProgram::BuildBlockModule (bytes));
    }

    TEST_METHOD (AIIgs_IsFastOnceTheProgramWaits)
    {
        SpeedCpu  cpu;



        cpu.Start (Machine::IIgs, kWasFast, kIigsSlow);
        Assert::AreEqual<int> (SpeedCpu::kFastBit, cpu.Peek (SpeedCpu::kSpeed), L"fast, with slot 6's motor bit clear");
        Assert::AreEqual<int> (kSpeedSaved, cpu.Peek (cpu.GetProgramSymbol ("SHIMGS")), L"the stored speed");
    }

    //  An Ethernet shim doesn't store the speed.
    TEST_METHOD (AIIgsTheShimDidntSlow_HasItsSpeedStored)
    {
        SpeedCpu  cpu;



        cpu.Start (Machine::IIgs, 0, kIigsSlow | SpeedCpu::kFastBit);
        Assert::AreEqual<int> (kSpeedSaved, cpu.Peek (cpu.GetProgramSymbol ("SHIMGS")), L"it was fast");
        Assert::IsFalse (cpu.IsSlow(), L"fast");
    }

    TEST_METHOD (AIIcPlus_IsFastWithOnlyThePortsBitClear)
    {
        for (const auto & [slot, word] : { std::pair<Byte, Byte> { 0x20, 0x63 }, std::pair<Byte, Byte> { 0x10, 0x65 } })
        {
            SpeedCpu  cpu;

            cpu.LoadAs (Machine::IIcPlus, LinkProgram::GetBlockModuleSource());
            cpu.Poke (cpu.GetProgramSymbol ("slotx"), slot);
            cpu.Call (cpu.GetProgramSymbol ("readid"));
            cpu.Call (cpu.GetProgramSymbol ("gsinit"));

            Assert::AreEqual<int> (word, cpu.GetZipWord(), L"the control word");
            Assert::IsTrue (cpu.isDhiresOff, L"double high resolution off");
            Assert::IsTrue (cpu.speedWrites.empty(), L"$C036, the speaker, isn't written");
        }
    }

    TEST_METHOD (AnEnhancedIIe_HasNoSpeedRegisterWritten)
    {
        SpeedCpu  cpu;



        cpu.Start (Machine::IIe, 0, 0);
        cpu.AssertSlowIn ("delayms", cpu.GetProgramSymbol ("dlinner"), 2);
        cpu.Call (cpu.GetProgramSymbol ("gsrestore"));

        Assert::IsTrue (cpu.speedWrites.empty(), L"$C036");
        Assert::IsTrue (cpu.lockWrites.empty(),  L"$C05A");
        Assert::AreEqual<int> (SpeedCpu::kDefaultWord, cpu.GetZipWord(), L"the firmware isn't called");
        Assert::IsFalse (cpu.isDhiresOff, L"$C05F");
    }

    //  Each routine with a loop counted in cycles, with the loop's address.
    TEST_METHOD (TheProgramsCountedLoops_RunAt1MHz)
    {
        static constexpr Byte  kEndMark = 0x01;

        for (Machine kind : kBoth)
        {
            SpeedCpu  cpu;
            Word      stream = 0;

            StartEither (cpu, kind);
            cpu.Poke (cpu.GetProgramSymbol ("drive"), 1);

            cpu.AssertSlowIn ("delayms",   cpu.GetProgramSymbol ("dlinner"), 250);
            cpu.AssertSlowIn ("beep",      cpu.GetProgramSymbol ("bpwait"),  200, 60);
            cpu.AssertSlowIn ("seek",      cpu.GetProgramSymbol ("ra1w"));

            PokePayload (cpu, { 1, 0, 1, 0 });
            cpu.Poke (cpu.GetProgramSymbol ("count"), 1);
            cpu.AssertSlowIn ("readtrack", cpu.GetProgramSymbol ("ra1w"));
            cpu.AssertSlowIn ("writepass", cpu.GetProgramSymbol ("ra1w"));

            stream = cpu.GetProgramSymbol ("WSTREAM");
            cpu.Poke (stream,              0xD5);
            cpu.Poke ((Word) (stream + 1), kEndMark);
            cpu.AssertSlowIn ("slowplay",  cpu.GetProgramSymbol ("plda"), (Byte) (stream >> 8));
        }
    }

    //  A UniDisk 3.5 card's ROM times its drive with counted loops, so a
    //  IIgs calls it at 1 MHz. The ID byte at $CnFB is 0 on that card alone.
    TEST_METHOD (AUniDiskCardsRom_IsCalledAt1MHz)
    {
        static constexpr Word  kRom        = 0xC500;
        static constexpr Word  kDispatch   = 0xC50D;
        static constexpr Byte  kBuiltInId  = 0xC0;

        //  The return address moved past the call's three bytes, and C clear.
        static constexpr Byte  s_kReturn[] = { 0x68, 0x18, 0x69, 0x03, 0xA8, 0x68, 0x69, 0x00, 0x48, 0x98, 0x48, 0x18, 0xA9, 0x00, 0x60 };

        SpeedCpu  cpu;



        StartEither (cpu, Machine::IIgs);
        cpu.Poke (cpu.GetModuleSymbol ("bslot"), 5);
        cpu.Poke (kRom + 0xFF, 0x0A);

        for (size_t at = 0; at < std::size (s_kReturn); at++)
        {
            cpu.Poke ((Word) (kDispatch + at), s_kReturn[at]);
        }

        cpu.Poke (kRom + 0xFB, kBuiltInId);
        cpu.Call (cpu.GetModuleSymbol ("entry"));
        Assert::AreEqual<int> (0, cpu.Peek (cpu.GetModuleSymbol ("fwslow")), L"a IIgs's built-in SmartPort");

        cpu.Poke (kRom + 0xFB, 0);
        cpu.Call (cpu.GetModuleSymbol ("entry"));

        cpu.Poke (SpeedCpu::kStub, 0x20);
        cpu.PokeWord ((Word) (SpeedCpu::kStub + 1), cpu.GetModuleSymbol ("spstatus"));
        cpu.AssertSlowAt (kDispatch, SpeedCpu::kStub, (Word) (SpeedCpu::kStub + 3), L"a UniDisk 3.5 card's ROM");

        Assert::IsFalse (cpu.IsSlow(), L"fast after it");
        Assert::AreEqual<int> (0, cpu.Peek (cpu.GetProgramSymbol ("nslow")), L"no slow without a fast");
    }

    //  Time drive ends at main, which sets the fast speed.
    TEST_METHOD (TimeDrive_RunsAt1MHz_AndEndsFast)
    {
        for (Machine kind : kBoth)
        {
            SpeedCpu  cpu;

            StartEither (cpu, kind);
            PokePayload (cpu, { 1, 0, 1 });
            cpu.AssertSlowAt (cpu.GetProgramSymbol ("fsloop"), cpu.GetProgramSymbol ("dotime"), cpu.GetProgramSymbol ("mnwait"), L"Time drive");
            Assert::IsTrue (kind != Machine::IIgs || !cpu.IsSlow(), L"fast at the next wait");
        }
    }

    TEST_METHOD (AMeasure_RunsAt1MHz_AndEndsFast)
    {
        for (Machine kind : kBoth)
        {
            SpeedCpu  cpu;

            StartEither (cpu, kind, LinkProgram::GetMeasureModuleSource());
            PokePayload (cpu, { 1, 0, 0, 0 });
            cpu.AssertSlowAt (cpu.GetModuleSymbol ("msread"), cpu.GetModuleSymbol ("domeasure"), cpu.GetProgramSymbol ("mnwait"), L"a measure");
            Assert::IsTrue (kind != Machine::IIgs || !cpu.IsSlow(), L"fast at the next wait");
        }
    }

    //  Measure track's step from one track to the next. TrackMeasures converts
    //  its time to a share of a turn with one constant for every Apple, so the
    //  step takes the same number of cycles at 1 MHz on each. A change here
    //  moves every track of a capture's WOZ against the one before it: put the
    //  step's time back rather than change the constant.
    TEST_METHOD (AMeasuresStep_TakesTheSameTimeOnEveryMachine)
    {
        for (Machine kind : { Machine::IIe, Machine::IIgs, Machine::IIcPlus })
        {
            SpeedCpu  cpu;
            Word      curhalf = 0;
            uint64_t  start   = 0;



            cpu.Start (kind, kind == Machine::IIe ? 0 : kind == Machine::IIgs ? kWasFast : kZipFast, kind == Machine::IIgs ? kIigsSlow : 0, LinkProgram::GetMeasureModuleSource());

            curhalf = cpu.GetProgramSymbol ("curhalf");
            cpu.Poke (cpu.GetProgramSymbol ("drive"), 1);
            cpu.Poke (cpu.GetModuleSymbol ("mtrack"), 1);
            cpu.Poke (cpu.GetProgramSymbol ("target"), 2);
            cpu.Poke (curhalf, 0);
            cpu.Call (cpu.GetProgramSymbol ("slow"));

            start = cpu.cycles;
            cpu.wasAccessed = false;
            cpu.Poke (SpeedCpu::kStub, 0x20);
            cpu.PokeWord ((Word) (SpeedCpu::kStub + 1), cpu.GetModuleSymbol ("msstep"));
            cpu.AssertSlowAt (cpu.GetModuleSymbol ("msinner"), SpeedCpu::kStub, (Word) (SpeedCpu::kStub + 3), L"the step");

            Assert::AreEqual<int> (2, cpu.Peek (curhalf), L"the arm is on the next track");
            Assert::AreEqual<uint64_t> (TrackMeasures::kStepCycles, cpu.cycles - start, std::format (L"machine {}", (int) kind).c_str());
        }
    }

    //  The step between a capture's marker and its read, with no half track to
    //  go and with two. CassoLinkCapture's s_kSelfSyncCycles and s_kSyncCycles
    //  include it, so it takes the same number of cycles on every Apple. A
    //  change here moves the drive's measured turn and each track's place in a
    //  WOZ: put the step's time back rather than change the constants.
    static void  RunCaptureStep (const std::string & source)
    {
        static constexpr uint64_t  kNoStepCycles  = 25'636;     // the settling pause and the code around it, from the JSR to the RTS
        static constexpr uint64_t  kTwoStepCycles = 50'342;     // and two half tracks at 12,353 each

        for (Machine kind : { Machine::IIe, Machine::IIgs, Machine::IIcPlus })
        {
            for (const auto & [target, expected] : { std::pair<Byte, uint64_t> { 0, kNoStepCycles }, std::pair<Byte, uint64_t> { 2, kTwoStepCycles } })
            {
                SpeedCpu  cpu;
                Word      curhalf = 0;
                uint64_t  start   = 0;

                cpu.Start (kind, kind == Machine::IIe ? 0 : kind == Machine::IIgs ? kWasFast : kZipFast, kind == Machine::IIgs ? kIigsSlow : 0, source);

                curhalf = cpu.GetProgramSymbol ("curhalf");
                cpu.Poke (cpu.GetProgramSymbol ("drive"), 1);
                cpu.Poke (cpu.GetProgramSymbol ("target"), target);
                cpu.Poke (curhalf, 0);
                cpu.Call (cpu.GetProgramSymbol ("slow"));

                //  cpfind's reads of the latch come just before the step.
                (void) cpu.ReadByteSlow (SpeedCpu::kLatch);

                start = cpu.cycles;
                cpu.Poke (SpeedCpu::kStub, 0x20);
                cpu.PokeWord ((Word) (SpeedCpu::kStub + 1), cpu.GetModuleSymbol ("cpstep"));
                cpu.AssertSlowAt (cpu.GetModuleSymbol ("cminner"), SpeedCpu::kStub, (Word) (SpeedCpu::kStub + 3), L"the step");

                Assert::AreEqual<int> (target, cpu.Peek (curhalf), L"the arm is on the target");
                Assert::AreEqual<uint64_t> (expected, cpu.cycles - start, std::format (L"machine {}, target {}", (int) kind, target).c_str());
            }
        }
    }

    TEST_METHOD (ACapturesStep_TakesTheSameTimeOnEveryMachine)           { RunCaptureStep (LinkProgram::GetCaptureModuleSource()); }
    TEST_METHOD (ACapturesStep_OnTheCard_TakesTheSameTimeOnEveryMachine) { RunCaptureStep (LinkProgram::GetCaptureCardModuleSource()); }

    TEST_METHOD (ACapturesRead_RunsAt1MHz_AndItsEncodingFast)
    {
        for (Machine kind : kBoth)
        {
            SpeedCpu  cpu;

            StartEither (cpu, kind, LinkProgram::GetCaptureModuleSource());
            PokePayload (cpu, { 0, 100, 1, 0, 0, 0xFF, 0 });
            cpu.AssertSlowAt (cpu.GetModuleSymbol ("CAPCODE"), cpu.GetModuleSymbol ("capture"), cpu.GetModuleSymbol ("encode"), L"a capture's read");
            Assert::IsTrue (kind != Machine::IIgs || !cpu.IsSlow(), L"fast as it encodes");
        }
    }

    TEST_METHOD (ARawWrite_RunsAt1MHz)
    {
        static constexpr Byte  kRts = 0x60;

        for (Machine kind : kBoth)
        {
            SpeedCpu  cpu;

            StartEither (cpu, kind, LinkProgram::GetRawWriteModuleSource());
            cpu.Poke (cpu.GetModuleSymbol ("RCODE"), kRts);
            cpu.AssertSlowAt (cpu.GetModuleSymbol ("RCODE"), cpu.GetModuleSymbol ("wrplay"), cpu.GetModuleSymbol ("wrok"), L"a raw write");
            Assert::IsTrue (kind != Machine::IIgs || !cpu.IsSlow(), L"fast after it");
        }
    }

    //  The wait before an arc, or before a track written after a marker, as
    //  long as a turn. The disk turns through it, so its cycles set the arc's
    //  angle: each is at 1 MHz, and there are as many as the PC counts.
    TEST_METHOD (ARawWritesLongestWait_RunsAt1MHz_AndTakesTheCyclesThePcCounts)
    {
        static constexpr size_t  kTurnCycles  = 205'000;
        static constexpr size_t  kFixedCycles = 43;       // rgseg to rgwrite, less the wait
        static constexpr Byte    kWriteAgain  = 0xFF;     // RGWRITE
        static constexpr size_t  kWaits[]     = { 1'500, 60'000, kTurnCycles };

        for (Machine kind : { Machine::IIe, Machine::IIgs, Machine::IIcPlus })
        {
            for (size_t wait : kWaits)
            {
                SpeedCpu  cpu;
                Word      values      = 0;
                uint64_t  start       = 0;
                size_t    waited      = 0;
                Byte      longRounds  = 0;
                Byte      shortRounds = 0;

                cpu.Start (kind, kind == Machine::IIe ? 0 : kind == Machine::IIgs ? kWasFast : kZipFast, kind == Machine::IIgs ? kIigsSlow : 0, LinkProgram::GetRawWriteModuleSource());

                RawWritePass::GetWait (wait, longRounds, shortRounds, waited);

                values = cpu.GetModuleSymbol ("RVALS");
                cpu.Poke (values,              longRounds);
                cpu.Poke ((Word) (values + 1), shortRounds);
                cpu.Poke ((Word) (values + 2), kWriteAgain);
                cpu.Poke (cpu.GetProgramSymbol ("diskx"), kDiskSlot);
                cpu.PokeWord (cpu.GetModuleSymbol ("vptr"), values);
                cpu.Call (cpu.GetModuleSymbol ("rbuild"));
                cpu.Call (cpu.GetProgramSymbol ("slow"));

                //  The read of the marker's last nibble, or of the switch
                //  that ends write mode, comes just before the wait.
                (void) cpu.ReadByteSlow (SpeedCpu::kLatch);

                cpu.RegY() = 0;
                start      = cpu.cycles;
                cpu.AssertSlowAt (cpu.GetModuleSymbol ("rglong"), cpu.GetModuleSymbol ("rgseg"), cpu.GetModuleSymbol ("rgwrite"), L"the wait");

                Assert::AreEqual<uint64_t> (waited + kFixedCycles, cpu.cycles - start, std::format (L"machine {}, wait {}", (int) kind, wait).c_str());
            }
        }
    }

    TEST_METHOD (AThirteenSectorTracksReadAndWrite_RunAt1MHz)
    {
        static constexpr Byte  kEndMark = 0x01;

        for (Machine kind : kBoth)
        {
            SpeedCpu  cpu;
            Word      stream = 0;

            StartEither (cpu, kind, LinkProgram::GetThirteenSectorModuleSource());
            PokePayload (cpu, { 1, 0, 1, 0, 0, 0 });
            cpu.AssertSlowAt (cpu.GetModuleSymbol ("ra1w"), cpu.GetModuleSymbol ("rtrack"), cpu.GetModuleSymbol ("rtsend"), L"a 13-sector read");
            Assert::IsTrue (kind != Machine::IIgs || !cpu.IsSlow(), L"fast as it sends");

            stream = cpu.GetModuleSymbol ("NBUF");
            cpu.Poke (stream,              0xD5);
            cpu.Poke ((Word) (stream + 1), kEndMark);
            cpu.AssertSlowAt (cpu.GetProgramSymbol ("plda"), cpu.GetModuleSymbol ("wtgot"), cpu.GetProgramSymbol ("mnwait"), L"a 13-sector write");
        }
    }

    //  A block device's firmware runs at the fast speed, but the Sider's ROM
    //  counts loops while it waits.
    TEST_METHOD (ABlockDevicesFirmware_RunsFast_AndASidersAt1MHz)
    {
        static constexpr Word  kFirmware = 0xC500;
        static constexpr Word  kSidEntry = 0xC51A;
        static constexpr Byte  kRead     = 1;

        SpeedCpu  cpu;
        Word      pdjmp = 0;



        StartEither (cpu, Machine::IIgs);
        pdjmp = cpu.GetModuleSymbol ("pdjmp");
        cpu.Poke     (kFirmware, 0x60);
        cpu.Poke     (kSidEntry, 0x18);
        cpu.Poke     ((Word) (kSidEntry + 1), 0x60);
        cpu.PokeWord ((Word) (pdjmp + 1), kFirmware);
        cpu.Poke     (cpu.GetModuleSymbol ("bslot"), 5);

        cpu.RegSP() = 0xFF;
        cpu.Poke     (CaptureModuleCpu::kStub, 0x20);
        cpu.PokeWord ((Word) (CaptureModuleCpu::kStub + 1), cpu.GetModuleSymbol ("pdcall"));
        cpu.RegPC() = CaptureModuleCpu::kStub;
        cpu.RegA()  = kRead;
        Assert::IsTrue  (cpu.RunTo (kFirmware), L"the driver is called");
        Assert::IsFalse (cpu.IsSlow(), L"at the fast speed");
        Assert::IsTrue  (cpu.RunTo ((Word) (CaptureModuleCpu::kStub + 3)), L"and returns");

        cpu.PokeWord ((Word) (CaptureModuleCpu::kStub + 1), cpu.GetModuleSymbol ("sidcall"));
        cpu.RegA() = kRead;
        cpu.AssertSlowAt (kSidEntry, CaptureModuleCpu::kStub, (Word) (CaptureModuleCpu::kStub + 3), L"the Sider's call");
        Assert::IsFalse (cpu.IsSlow(), L"fast after it");
    }

    TEST_METHOD (TheSpeedRegistersOtherBits_NeverChange)
    {
        static constexpr Byte  kOthers = 0x5B;

        SpeedCpu  cpu;



        cpu.Start (Machine::IIgs, kWasFast, kOthers);
        cpu.AssertSlowIn ("delayms", cpu.GetProgramSymbol ("dlinner"), 2);
        cpu.Call (cpu.GetProgramSymbol ("gsrestore"));

        Assert::IsFalse (cpu.speedWrites.empty());

        for (Byte value : cpu.speedWrites)
        {
            Assert::AreEqual<int> (kOthers, value & ~SpeedCpu::kFastBit);
        }
    }

    TEST_METHOD (TheMachinesSpeed_IsRestored_AtExitAndAtControlReset)
    {
        struct Case { Machine kind; Byte shimGs; Byte speed; bool isOff; };

        static constexpr Case  kCases[] =
        {
            { Machine::IIgs,    kWasFast,   kIigsSlow | SpeedCpu::kFastBit, false },
            { Machine::IIgs,    0x01,       kIigsSlow,                      false },
            { Machine::IIgs,    kSpeedSaved, kIigsSlow | SpeedCpu::kFastBit, false },
            { Machine::IIcPlus, kZipFast,   0,                              false },
            { Machine::IIcPlus, kZipWasOff, 0,                              true  },
        };

        for (const Case & each : kCases)
        {
            for (bool reset : { false, true })
            {
                SpeedCpu      cpu;
                std::wstring  what = std::format (L"stored {:02X}, reset {}", each.shimGs, reset);

                cpu.Start (each.kind, each.shimGs, each.kind == Machine::IIgs ? kIigsSlow : 0);
                cpu.lockWrites.clear();

                if (reset)
                {
                    cpu.SetResetToExitlink();
                    cpu.PressReset();
                }
                else
                {
                    cpu.RegPC() = cpu.GetProgramSymbol ("exitlink");
                }

                Assert::IsTrue (cpu.RunTo (cpu.GetProgramSymbol ("lvbasic")), (what + L": the program ends").c_str());
                Assert::AreEqual<int> (0, cpu.Peek (cpu.GetProgramSymbol ("SHIMGS")), what.c_str());
                Assert::AreEqual<int> (each.speed, cpu.Peek (SpeedCpu::kSpeed), (what + L": $C036").c_str());
                Assert::AreEqual<int> (SpeedCpu::kDefaultWord, cpu.GetZipWord(), (what + L": the control word").c_str());
                Assert::IsTrue (cpu.lockWrites == (each.isOff ? Off() : std::vector<Byte>()), (what + L": the accelerator").c_str());
            }
        }
    }

    //  Load program goes to the shim, whose loops are counted in cycles. The
    //  stored speed stays for the program the shim loads.
    TEST_METHOD (LoadProgram_GoesToTheShimAt1MHz)
    {
        for (Machine kind : kBoth)
        {
            SpeedCpu  cpu;

            StartEither (cpu, kind);
            cpu.lockWrites.clear();
            cpu.RegPC() = cpu.GetProgramSymbol ("doload");

            Assert::IsTrue (cpu.RunTo (LinkProgram::kShimAddress), L"the shim is entered");
            Assert::AreEqual<int> (0, cpu.Peek (SpeedCpu::kSpeed), L"$C036");
            Assert::IsTrue (cpu.lockWrites == (kind == Machine::IIgs ? std::vector<Byte>() : Off()), L"the accelerator off");
            Assert::AreEqual<int> (SpeedCpu::kDefaultWord, cpu.GetZipWord(), L"the control word");
            Assert::AreEqual<int> (kind == Machine::IIgs ? kSpeedSaved : kZipFast, cpu.Peek (cpu.GetProgramSymbol ("SHIMGS")), L"the stored speed");
        }
    }
};
