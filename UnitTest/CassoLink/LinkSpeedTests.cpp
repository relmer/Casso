#include "Pch.h"

#include "../EhmTestHelper.h"

#include "CassoLink/LinkProgram.h"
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

using ShimCpu = ZipCpu<IigsTestCpu>;





////////////////////////////////////////////////////////////////////////////////
//
//  LinkSpeedTests
//
//  The shim's startup slowdown, slow, on a IIgs, a //c Plus and an enhanced
//  //e, on an emulated 6502. The program's speed is in ProgramSpeedTests.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (LinkSpeedTests)
{
public:

    static constexpr Word  kStubAt = 0x0300;
    static constexpr Byte  kUnlock = 0x5A;
    static constexpr Byte  kLockIt = 0xA5;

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

    TEST_METHOD (AIIcPlus_IsSlowedByTheShim)
    {
        ShimCpu                             cpu;
        std::vector<std::pair<Word, Byte>>  sequence = Unlock();
        Byte                                gs       = 0;



        gs = RunShimSlow (cpu, [] (ShimCpu & c) { c.MakeIIcPlus(); });

        sequence.emplace_back (ShimCpu::kLock, 0x82);
        sequence.emplace_back (ShimCpu::kLock, kLockIt);
        Assert::IsTrue (cpu.writes == sequence, L"unlocked, turned off and locked");
        Assert::AreEqual<int> (0x82, gs, L"a //c Plus that was fast");

    }



    TEST_METHOD (AIIcPlus_ThatWasOff_HasThatStored)
    {
        ShimCpu  cpu;
        Byte     gs = 0;



        cpu.isOff = true;
        gs        = RunShimSlow (cpu, [] (ShimCpu & c) { c.MakeIIcPlus(); });

        Assert::AreEqual<int> (0x02, gs, L"a //c Plus that was off");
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