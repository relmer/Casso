#include "Pch.h"

#include "../EhmTestHelper.h"

#include "CaptureModuleCpu.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSpeedTests
//
//  The block module's firmware call on an emulated 6502 (T1473), with the
//  ProDOS entry replaced by a stub that copies the IIgs's speed register,
//  $C036, to a log byte. A IIgs is fast inside the call and at 1 MHz after
//  it; with SHIMGS 0, which every machine other than a IIgs has, $C036 is
//  untouched.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockSpeedTests)
{
public:

    static constexpr Word  kSpeed  = 0xC036;
    static constexpr Word  kLog    = 0x0400;
    static constexpr Word  kStub   = 0x0410;
    static constexpr Word  kCaller = 0x0420;
    static constexpr Byte  kFast   = 0x80;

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
};
