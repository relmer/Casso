#include "Pch.h"

#include "../EhmTestHelper.h"

#include "CaptureModuleCpu.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockRunReadTests
//
//  The block module's read, write and comparison of a run on an emulated
//  6502, with the firmware call replaced by a stub that logs each block
//  requested and puts the block number's low byte first in the block's
//  buffer, or fails one block.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockRunReadTests)
{
public:

    static constexpr Word  kLog      = 0x0400;
    static constexpr Word  kLogCount = 0x04F0;
    static constexpr Byte  kNoFail   = 0xEE;
    static constexpr Byte  kIoError  = 0x27;

    struct Run
    {
        std::vector<Byte>  order;     // the low byte of each block read, in turn
        std::vector<Byte>  places;    // the first byte of each of RUNBUF's blocks
        Byte               got   = 0;
        Byte               error = 0;
        uint32_t           block = 0;
    };

    //  readrun for count blocks from first in order, the block whose low byte
    //  is fail failing.
    static Run  ReadRun (uint32_t first, Byte count, const std::vector<Byte> & order, Byte fail = kNoFail, bool isVerified = false)
    {
        CaptureModuleCpu  cpu;
        Run               run;
        Word              runBuf = 0;



        cpu.LoadWith (LinkProgram::GetBlockModuleSource());
        runBuf = cpu.GetModuleSymbol ("RUNBUF");

        {
            Word                  devio = cpu.GetModuleSymbol ("devio");
            std::vector<Byte>     stub  = { 0xAE, 0xF0, 0x04,          // LDX kLogCount
                                            0xA5, 0x53,                // LDA bblk
                                            0x9D, 0x00, 0x04,          // STA kLog,X
                                            0xEE, 0xF0, 0x04,          // INC kLogCount
                                            0xC9, fail,                // CMP #fail
                                            0xF0, 0x06,                // BEQ the failure
                                            0xA0, 0x00,                // LDY #0
                                            0x91, 0x57,                // STA (bptr),Y
                                            0x18,                      // CLC
                                            0x60,                      // RTS
                                            0xA9, kIoError,            // LDA #$27
                                            0x38,                      // SEC
                                            0x60 };                    // RTS

            for (size_t at = 0; at < stub.size(); at++)
            {
                cpu.Poke ((Word) (devio + at), stub[at]);
            }
        }

        cpu.Poke (kLogCount, 0);
        cpu.Poke (cpu.GetProgramSymbol ("count"), count);
        cpu.Poke (cpu.GetProgramSymbol ("index"), 0);
        cpu.Poke (cpu.GetModuleSymbol ("bvfy"), isVerified ? 1 : 0);
        cpu.Poke (cpu.GetModuleSymbol ("bon"), (Byte) order.size());

        for (size_t at = 0; at < order.size(); at++)
        {
            cpu.Poke ((Word) (cpu.GetModuleSymbol ("bord") + at), order[at]);
        }

        cpu.Poke ((Word) (cpu.GetModuleSymbol ("bblk") + 0), (Byte) (first & 0xFF));
        cpu.Poke ((Word) (cpu.GetModuleSymbol ("bblk") + 1), (Byte) ((first >> 8) & 0xFF));
        cpu.Poke ((Word) (cpu.GetModuleSymbol ("bblk") + 2), (Byte) ((first >> 16) & 0xFF));

        for (Byte each = 0; each < count; each++)
        {
            cpu.Poke ((Word) (runBuf + each * 512), kNoFail);
        }

        cpu.Call (cpu.GetModuleSymbol ("readrun"));

        for (Byte each = 0; each < cpu.Peek (kLogCount); each++)
        {
            run.order.push_back (cpu.Peek ((Word) (kLog + each)));
        }

        for (Byte each = 0; each < count; each++)
        {
            run.places.push_back (cpu.Peek ((Word) (runBuf + each * 512)));
        }

        run.got   = cpu.Peek (cpu.GetModuleSymbol ("bgot"));
        run.error = cpu.Peek (cpu.GetModuleSymbol ("berr"));
        run.block = cpu.Peek (cpu.GetModuleSymbol ("bblk")) | (cpu.Peek ((Word) (cpu.GetModuleSymbol ("bblk") + 1)) << 8) | (cpu.Peek ((Word) (cpu.GetModuleSymbol ("bblk") + 2)) << 16);

        return run;
    }

    static std::vector<Byte>  Blocks (uint32_t first, std::initializer_list<int> offsets)
    {
        std::vector<Byte>  blocks;



        for (int offset : offsets)
        {
            blocks.push_back ((Byte) ((first + offset) & 0xFF));
        }

        return blocks;
    }

    static std::wstring  FormatRun (const Run & run)
    {
        std::wstring  text = L"order";



        for (Byte each : run.order)
        {
            text += std::format (L" {:02X}", each);
        }

        text += L"; places";

        for (Byte each : run.places)
        {
            text += std::format (L" {:02X}", each);
        }

        return text + std::format (L"; got {} error {:02X}", run.got, run.error);
    }



    TEST_METHOD (ReadRun_WithNoOrder_ReadsTheBlocksAsNumbered)
    {
        Run  run = ReadRun (0x1FE, 10, {});



        Assert::IsTrue (run.order == Blocks (0x1FE, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 }), FormatRun (run).c_str());
        Assert::IsTrue (run.places == run.order, FormatRun (run).c_str());
        Assert::AreEqual<int> (10, run.got);
        Assert::AreEqual<int> (0, run.error);
        Assert::AreEqual<uint32_t> (0x1FE, run.block, L"bblk is the run's first block again");
    }



    //  Each block goes to its place in the run's buffer, whatever its turn.
    TEST_METHOD (ReadRun_WithAnOrder_ReadsTheBlocksInIt)
    {
        Run  run = ReadRun (0x1FE, 10, { 0, 5, 3, 8, 1, 6, 4, 9, 2, 7 });



        Assert::IsTrue (run.order == Blocks (0x1FE, { 0, 5, 3, 8, 1, 6, 4, 9, 2, 7 }), FormatRun (run).c_str());
        Assert::IsTrue (run.places == Blocks (0x1FE, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 }), FormatRun (run).c_str());
        Assert::AreEqual<int> (10, run.got);
        Assert::AreEqual<int> (0, run.error);
        Assert::AreEqual<uint32_t> (0x1FE, run.block);
    }



    //  An order for another number of blocks isn't the run's.
    TEST_METHOD (ReadRun_WithAnOrderOfAnotherLength_ReadsTheBlocksAsNumbered)
    {
        Run  run = ReadRun (40, 4, { 2, 0, 1 });



        Assert::IsTrue (run.order == Blocks (40, { 0, 1, 2, 3 }), FormatRun (run).c_str());
    }



    //  A block that fails has the run read again as it is numbered, so the
    //  blocks read are the ones before it.
    TEST_METHOD (ReadRun_AFailureInAnOrder_ReadsTheRunAgainAsNumbered)
    {
        Run  run = ReadRun (40, 10, { 0, 3, 6, 9, 1, 4, 7, 2, 5, 8 }, 44);



        Assert::IsTrue (run.order == Blocks (40, { 0, 3, 6, 9, 1, 4, 0, 1, 2, 3, 4 }), FormatRun (run).c_str());
        Assert::AreEqual<int> (4, run.got);
        Assert::AreEqual<int> (kIoError, run.error);
        Assert::AreEqual<uint32_t> (40, run.block);
    }



    //  With verify, the run is read again after all of it has been read. The
    //  stub's blocks differ after the first byte, as it fills in one alone.
    TEST_METHOD (ReadRun_Verified_ComparesTheRunOnceItIsRead)
    {
        Run  run = ReadRun (40, 3, { 0, 2, 1 }, kNoFail, true);



        Assert::IsTrue (run.order.size() > 3 && std::equal (run.order.begin(), run.order.begin() + 3, Blocks (40, { 0, 2, 1 }).begin()), FormatRun (run).c_str());
        Assert::AreEqual<int> (40, run.order[3], L"the comparison starts once the run is read");
    }
};
