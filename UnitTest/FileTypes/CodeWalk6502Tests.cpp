#include "Pch.h"

#include "FileTypes/CodeWalk6502.h"
#include "../TestHelpers.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CodeWalk6502Tests
//
//  Which bytes of a short program are code, with each kind of hint.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CodeWalk6502Tests)
{
public:

    static constexpr Word  kOrigin = 0x6000;


    //  The addresses of the instructions found, and what the walk has besides.
    struct Walked
    {
        std::vector<uint32_t>          code;
        std::map<uint32_t, uint32_t>   skipped;
        std::vector<UnfollowedJump>    unfollowed;
    };


    static Walked Walk (const std::vector<Byte> & bytes, const CodeWalkHints & hints = {})
    {
        TestCpu             cpu;
        DisassemblyContext  options;
        CodeWalk6502        walk    { bytes, kOrigin, cpu.GetInstructionSet(), options, hints };
        Walked              walked;



        walk.FindCode();

        for (const auto & [address, widths] : walk.GetInstructions())
        {
            walked.code.push_back (address);
        }

        walked.skipped    = walk.GetSkipped();
        walked.unfollowed = walk.GetUnfollowedJumps();

        return walked;
    }


    //  BNE to the RTS, JSR to the routine at the end, and a byte after the
    //  JMP that nothing refers to.
    TEST_METHOD (FindCode_FollowsBranchesCallsAndJumps)
    {
        Walked  walked = Walk ({ 0xD0, 0x07, 0x20, 0x0B, 0x60, 0x4C, 0x09, 0x60, 0xFF, 0x60, 0xFF, 0xEA, 0x60 });



        Assert::IsTrue (walked.code == std::vector<uint32_t> { 0x6000, 0x6002, 0x6005, 0x6009, 0x600B, 0x600C });
        Assert::IsTrue (walked.unfollowed.empty());
    }


    TEST_METHOD (FindCode_StopsAtABrkAndAJam)
    {
        CodeWalkHints  hints;



        hints.brkIsCode = true;

        Assert::IsTrue (Walk ({ 0xEA, 0x00, 0xEA, 0x60 }, hints).code == std::vector<uint32_t> { 0x6000, 0x6001 });
        Assert::IsTrue (Walk ({ 0xEA, 0x00, 0xEA, 0x60 }).code        == std::vector<uint32_t> { 0x6000 });
    }


    TEST_METHOD (EntryPointsAndExecutedAddresses_AreFollowed)
    {
        const std::vector<Byte>  bytes = { 0x60, 0xEA, 0x60, 0xEA, 0x60 };
        CodeWalkHints            hints;



        Assert::IsTrue (Walk (bytes).code == std::vector<uint32_t> { 0x6000 });

        hints.entryPoints = { 0x6001, 0x7000 };
        Assert::IsTrue (Walk (bytes, hints).code == std::vector<uint32_t> { 0x6000, 0x6001, 0x6002 });

        hints.executed = { 0x6003, 0x5FFF };
        Assert::IsTrue (Walk (bytes, hints).code == std::vector<uint32_t> { 0x6000, 0x6001, 0x6002, 0x6003, 0x6004 });
    }


    TEST_METHOD (DataRange_TakesPrecedenceOverAnEntryPoint)
    {
        CodeWalkHints  hints;



        hints.entryPoints = { 0x6001 };
        hints.dataRanges  = { { 0x6001, 0x6002 } };

        Assert::IsTrue (Walk ({ 0xEA, 0xEA, 0xEA, 0x60 }, hints).code == std::vector<uint32_t> { 0x6000 });
    }


    //  BIT $01A9 over the LDA #$01 the branch goes to.
    TEST_METHOD (BranchPastABitOpcode_SkipsIt)
    {
        Walked  walked = Walk ({ 0xF0, 0x03, 0xA9, 0x00, 0x2C, 0xA9, 0x01, 0x60 });



        Assert::IsTrue (walked.skipped == std::map<uint32_t, uint32_t> { { 0x6004, 0x6005 } });
        Assert::IsTrue (walked.code    == std::vector<uint32_t> { 0x6000, 0x6002, 0x6005, 0x6007 });
    }


    //  BNE past STA $E100BD, a 65816 instruction.
    TEST_METHOD (BranchPastA65816Instruction_SkipsIt)
    {
        Walked  walked = Walk ({ 0xA9, 0x01, 0xD0, 0x04, 0x8F, 0xBD, 0x00, 0xE1, 0x60 });



        Assert::IsTrue (walked.skipped == std::map<uint32_t, uint32_t> { { 0x6004, 0x6008 } });
        Assert::IsTrue (walked.code    == std::vector<uint32_t> { 0x6000, 0x6002, 0x6008 });
    }


    TEST_METHOD (UnfollowedJumps_HaveTheirReasons)
    {
        Walked         pointer = Walk ({ 0x6C, 0xF2, 0x03 });
        Walked         pushed  = Walk ({ 0x48, 0x60 });
        Walked         data;
        CodeWalkHints  hints;



        hints.dataRanges = { { 0x6003, 0x6003 } };
        data             = Walk ({ 0x4C, 0x03, 0x60, 0xEA }, hints);

        Assert::AreEqual ((size_t) 1, pointer.unfollowed.size());
        Assert::IsTrue   (pointer.unfollowed[0].reason == UnfollowedJump::Reason::Pointer);
        Assert::AreEqual ((Word) 0x03F2, pointer.unfollowed[0].operand);

        Assert::AreEqual ((size_t) 1, pushed.unfollowed.size());
        Assert::IsTrue   (pushed.unfollowed[0].reason == UnfollowedJump::Reason::PushedAddress);
        Assert::AreEqual ((Word) 0x6001, pushed.unfollowed[0].address);

        Assert::AreEqual ((size_t) 1, data.unfollowed.size());
        Assert::IsTrue   (data.unfollowed[0].reason == UnfollowedJump::Reason::NoInstruction);
        Assert::AreEqual ((Word) 0x6003, data.unfollowed[0].operand);
    }
};
