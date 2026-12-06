#include "Pch.h"

#include "../EhmTestHelper.h"

#include "CaptureModuleCpu.h"
#include "IigsTestCpu.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ZipCpu
//
//  A test CPU with a log of a //c Plus accelerator's register writes, $C05A
//  and $C05B. A read of $C05B returns the off bit when isOff is set.
//
////////////////////////////////////////////////////////////////////////////////

template <class Base>
class ZipCpu : public Base
{
public:
    static constexpr Word  kLock   = 0xC05A;
    static constexpr Word  kStatus = 0xC05B;
    static constexpr Byte  kOffBit = 0x10;

    std::vector<std::pair<Word, Byte>>  writes;
    bool                                isOff = false;

    void  MakeIIcPlus()
    {
        this->Poke (0xFBB3, 0x06);
        this->Poke (0xFBC0, 0x00);
        this->Poke (0xFBBF, 0x05);
    }

    Byte  ReadByteSlow (Word address) override
    {
        if (address == kStatus)
        {
            return isOff ? kOffBit : 0;
        }

        return Base::ReadByteSlow (address);
    }

    void  WriteByte (Word address, Byte value) override
    {
        if (address == kLock || address == kStatus)
        {
            writes.emplace_back (address, value);
        }

        Base::WriteByte (address, value);
    }
};

using ShimCpu    = ZipCpu<IigsTestCpu>;
using ProgramCpu = ZipCpu<CaptureModuleCpu>;





////////////////////////////////////////////////////////////////////////////////
//
//  LinkSpeedTests
//
//  The machine's speed while CassoLink runs, on an emulated 6502.
//
//  - The block module's firmware call (T1473), with the ProDOS entry replaced
//    by a stub that copies the IIgs's speed register, $C036, to a log byte.
//    A IIgs is fast inside the call and at 1 MHz after it; with SHIMGS's bit
//    0 clear, as on every machine other than a IIgs, $C036 is untouched.
//  - The shim's startup slowdown, slow, on a IIgs, a //c Plus and an
//    enhanced //e, and the program's gsrestore after it on a //c Plus.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (LinkSpeedTests)
{
public:

    static constexpr Word  kSpeed  = 0xC036;
    static constexpr Word  kLog    = 0x0400;
    static constexpr Word  kStub   = 0x0410;
    static constexpr Word  kCaller = 0x0420;
    static constexpr Word  kStubAt = 0x0300;
    static constexpr Byte  kUnlock = 0x5A;
    static constexpr Byte  kLockIt = 0xA5;
    static constexpr Byte  kFastIt = 0x08;

    struct Speeds
    {
        Byte  inside = 0;
        Byte  after  = 0;
    };

    //  pdcall's read, A = 1, with SHIMGS `gs` and $C036 `before`.
    static Speeds  ReadAtSpeed (Byte gs, Byte before)
    {
        CaptureModuleCpu  cpu;
        Speeds            speeds;
        Word              pdcall = 0;
        Word              pdjmp  = 0;



        cpu.LoadWith (LinkProgram::GetBlockModuleSource());
        pdcall = cpu.GetModuleSymbol ("pdcall");
        pdjmp  = cpu.GetModuleSymbol ("pdjmp");

        {
            std::vector<Byte>  stub   = { 0xAD, 0x36, 0xC0,     // LDA $C036
                                          0x8D, 0x00, 0x04,     // STA kLog
                                          0x18,                 // CLC
                                          0x60 };               // RTS
            std::vector<Byte>  caller = { 0xA9, 0x01,           // LDA #1
                                          0x4C, (Byte) (pdcall & 0xFF), (Byte) (pdcall >> 8) };   // JMP pdcall

            for (size_t at = 0; at < stub.size(); at++)
            {
                cpu.Poke ((Word) (kStub + at), stub[at]);
            }

            for (size_t at = 0; at < caller.size(); at++)
            {
                cpu.Poke ((Word) (kCaller + at), caller[at]);
            }
        }

        cpu.Poke ((Word) (pdjmp + 1), (Byte) (kStub & 0xFF));
        cpu.Poke ((Word) (pdjmp + 2), (Byte) (kStub >> 8));
        cpu.Poke (cpu.GetProgramSymbol ("SHIMGS"), gs);
        cpu.Poke (kSpeed, before);
        cpu.Poke (kLog, 0xEE);

        cpu.Call (kCaller);

        speeds.inside = cpu.Peek (kLog);
        speeds.after  = cpu.Peek (kSpeed);

        return speeds;
    }

    static std::vector<std::pair<Word, Byte>>  Unlock()
    {
        return { { ShimCpu::kLock, kUnlock }, { ShimCpu::kLock, kUnlock }, { ShimCpu::kLock, kUnlock }, { ShimCpu::kLock, kUnlock } };
    }

    //  The serial shim at $3A00 in `cpu`, the machine from `setUp`, slow
    //  run, and machspd's value after it.
    static Byte  RunShimSlow (ShimCpu & cpu, const std::function<void (ShimCpu &)> & setUp)
    {
        std::vector<Byte>                      shim;
        std::string                            errors;
        std::unordered_map<std::string, Word>  symbols;



        AssertSucceeded (LinkProgram::AssembleShim (shim, errors));
        AssertSucceeded (LinkProgram::GetShimSymbols (symbols));
        Assert::IsTrue (symbols.contains ("slow") && symbols.contains ("machspd"), L"the shim's slow and machspd");
        Assert::AreEqual<int> (LinkProgram::kShimAddress + 0x43, symbols["machspd"], L"machspd at $3A43");

        cpu.InitForTest (LinkProgram::kShimAddress);

        for (size_t at = 0; at < shim.size(); at++)
        {
            cpu.Poke ((Word) (LinkProgram::kShimAddress + at), shim[at]);
        }

        setUp (cpu);

        cpu.Poke (kStubAt, 0x20);
        cpu.PokeWord ((Word) (kStubAt + 1), symbols["slow"]);
        cpu.RegPC() = kStubAt;
        cpu.RegSP() = 0xFF;

        Assert::IsTrue (cpu.RunUntil ((Word) (kStubAt + 3), 100'000) == TestCpu::StopReason::ReachedTarget, L"slow returns");
        Assert::AreEqual<int> (0xFF, cpu.RegSP(), L"the stack balanced");

        return cpu.Peek (symbols["machspd"]);
    }

    //  The program's gsrestore on a //c Plus with SHIMGS `gs`; the
    //  accelerator's writes.
    static std::vector<std::pair<Word, Byte>>  RunRestore (Byte gs)
    {
        ProgramCpu  cpu;
        Word        shimGs = 0;



        cpu.Load();
        cpu.MakeIIcPlus();
        shimGs = cpu.GetProgramSymbol ("SHIMGS");
        cpu.Poke (shimGs, gs);

        cpu.Call (cpu.GetProgramSymbol ("gsrestore"));

        Assert::AreEqual<int> (0, cpu.Peek (shimGs), L"SHIMGS cleared");

        return cpu.writes;
    }


    TEST_METHOD (AIIgs_IsFastInTheFirmwareCall_AndAt1MHzAfter)
    {
        Speeds  speeds = ReadAtSpeed (0x81, 0x04);



        Assert::AreEqual<int> (0x84, speeds.inside, L"fast inside the call; the other bits as they were");
        Assert::AreEqual<int> (0x04, speeds.after,  L"1 MHz after the call");
    }



    TEST_METHOD (AnotherMachine_HasC036Untouched)
    {
        Speeds  speeds = ReadAtSpeed (0, 0x04);



        Assert::AreEqual<int> (0x04, speeds.inside, L"untouched inside the call");
        Assert::AreEqual<int> (0x04, speeds.after,  L"untouched after the call");
    }



    TEST_METHOD (AIIcPlus_HasC036Untouched_InTheFirmwareCall)
    {
        Speeds  speeds = ReadAtSpeed (0x82, 0x04);



        Assert::AreEqual<int> (0x04, speeds.inside, L"the speaker's address, untouched inside the call");
        Assert::AreEqual<int> (0x04, speeds.after,  L"untouched after the call");
    }



    TEST_METHOD (AIIcPlus_IsSlowedByTheShim_AndFastAgainAfter)
    {
        ShimCpu                             cpu;
        std::vector<std::pair<Word, Byte>>  sequence = Unlock();
        Byte                                gs       = 0;



        gs = RunShimSlow (cpu, [] (ShimCpu & c) { c.MakeIIcPlus(); });

        sequence.emplace_back (ShimCpu::kLock, 0x82);
        sequence.emplace_back (ShimCpu::kLock, kLockIt);
        Assert::IsTrue (cpu.writes == sequence, L"unlocked, turned off and locked");
        Assert::AreEqual<int> (0x82, gs, L"a //c Plus that was fast");

        sequence = Unlock();
        sequence.emplace_back (ShimCpu::kStatus, kFastIt);
        sequence.emplace_back (ShimCpu::kLock, kLockIt);
        Assert::IsTrue (RunRestore (gs) == sequence, L"unlocked, turned on and locked");
    }



    TEST_METHOD (AIIcPlus_ThatWasOff_IsLeftOff)
    {
        ShimCpu  cpu;
        Byte     gs = 0;



        cpu.isOff = true;
        gs        = RunShimSlow (cpu, [] (ShimCpu & c) { c.MakeIIcPlus(); });

        Assert::AreEqual<int> (0x02, gs, L"a //c Plus that was off");
        Assert::IsTrue (RunRestore (gs).empty(), L"nothing written");
    }



    TEST_METHOD (AIIgs_IsSlowedByTheShim)
    {
        ShimCpu  cpu;
        Byte     gs = 0;



        cpu.scc.SetSpeed (0x84);
        gs = RunShimSlow (cpu, [] (ShimCpu & c) { c.SetUpIigs(); });

        Assert::AreEqual<int> (0x81, gs, L"a IIgs that was fast");
        Assert::AreEqual<int> (0x04, cpu.scc.GetSpeed(), L"1 MHz; the other bits as they were");
        Assert::IsTrue (cpu.writes.empty(), L"the accelerator's addresses untouched");
    }



    TEST_METHOD (AnEnhancedIIe_IsUntouchedByTheShim)
    {
        ShimCpu  cpu;
        Byte     gs = 0;



        gs = RunShimSlow (cpu, [] (ShimCpu & c) { c.SetUpIigs (false); });

        Assert::AreEqual<int> (0, gs, L"machspd 0");
        Assert::IsTrue (cpu.scc.GetSpeedWrites().empty(), L"$C036 untouched");
        Assert::IsTrue (cpu.writes.empty(), L"the accelerator's addresses untouched");
    }
};