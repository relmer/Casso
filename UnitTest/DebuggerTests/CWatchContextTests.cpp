#include "Pch.h"

#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CDebug/CTypeFormatter.h"
#include "Debugger/CWatchContext.h"
#include "DebuggerTests/MockDebugTarget.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchContextTests
//
//  C values read and written through a frame of a mock machine: registers,
//  the imaginary zero page registers, zero page, and soft stack slots; split
//  values, constants, and the values that read "optimized out" or "not
//  available".
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (CWatchContextTests)
    {
    public:

        static constexpr Word      kRc0       = 0x80;
        static constexpr Word      kStack     = 0x9000;
        static constexpr uint32_t  kPc        = 0x2100;


        struct Rig
        {
            MockDebugTarget  target;
            CDebugInfo       info;

            Rig()
            {
                CFunction       function;
                CLocationPiece  base;

                info.registerMap.SetRc0 (kRc0);

                base.kind = CPieceKind::Register;
                base.reg  = CRegisterMap::GetRegister (CRegisterMap::kDwarfRsBase);
                function.name   = "step";
                function.ranges = { { kPc, kPc + 0x100 } };
                function.frameBase.pieces = { base };
                info.functions.push_back (function);
            }

            CWatchContext  MakeContext (Word softStackPointer = kStack)
            {
                return CWatchContext (target, info, { kPc, softStackPointer });
            }
        };


        static CVariableLocation MakeLocation (std::vector<CLocationPiece> pieces)
        {
            CVariableLocation  location;

            location.kind              = CLocationKind::Expression;
            location.expression.pieces = std::move (pieces);
            return location;
        }


        static CLocationPiece MakeRegister (uint32_t dwarfNumber, uint32_t size = 0)
        {
            return { .kind = CPieceKind::Register, .size = size, .reg = CRegisterMap::GetRegister (dwarfNumber) };
        }


        static CLocationPiece MakeAddress (uint32_t address, uint32_t size = 0)
        {
            return { .kind = CPieceKind::Address, .size = size, .address = address };
        }


        static std::vector<CByteTarget> GetTargets (const CWatchContext & context, const CVariableLocation & location, uint32_t size)
        {
            std::vector<std::optional<CByteTarget>>  optional;
            std::vector<CByteTarget>                 targets;

            context.GetByteTargets (location, size, optional);

            for (const std::optional<CByteTarget> & target : optional)
            {
                Assert::IsTrue (target.has_value(), L"every byte has a target");
                targets.push_back (*target);
            }

            return targets;
        }



        TEST_METHOD (ReadsAndWritesAAndX)
        {
            Rig                rig;
            CWatchContext      context = rig.MakeContext();
            CValueBytes        value;
            CVariableLocation  inA     = MakeLocation ({ MakeRegister (CRegisterMap::kDwarfA) });
            CVariableLocation  inX     = MakeLocation ({ MakeRegister (CRegisterMap::kDwarfX) });
            Byte               written = 0x77;



            rig.target.registers.a = 0x42;
            rig.target.registers.x = 0x24;

            AssertSucceeded (context.Read (inA, 1, value));
            Assert::AreEqual ((Byte) 0x42, value.bytes[0]);
            AssertSucceeded (context.Read (inX, 1, value));
            Assert::AreEqual ((Byte) 0x24, value.bytes[0]);

            AssertSucceeded (context.Write (GetTargets (context, inA, 1), { &written, 1 }));
            Assert::AreEqual ((Byte) 0x77, rig.target.registers.a);
            AssertSucceeded (context.Write (GetTargets (context, inX, 1), { &written, 1 }));
            Assert::AreEqual ((Byte) 0x77, rig.target.registers.x);
        }



        TEST_METHOD (ReadsAndWritesAnRcRegister)
        {
            Rig                rig;
            CWatchContext      context  = rig.MakeContext();
            CValueBytes        value;
            CVariableLocation  inRc4    = MakeLocation ({ MakeRegister (CRegisterMap::kDwarfRcBase + 4) });
            Byte               written  = 0x99;



            rig.target.memory[kRc0 + 4] = 0x12;

            AssertSucceeded (context.Read (inRc4, 1, value));
            Assert::AreEqual ((Byte) 0x12, value.bytes[0]);

            AssertSucceeded (context.Write (GetTargets (context, inRc4, 1), { &written, 1 }));
            Assert::AreEqual ((Byte) 0x99, rig.target.memory[kRc0 + 4]);
        }



        TEST_METHOD (ReadsAndWritesZeroPage)
        {
            Rig                rig;
            CWatchContext      context = rig.MakeContext();
            CValueBytes        value;
            CVariableLocation  atZp    = MakeLocation ({ MakeAddress (0x10) });
            std::vector<Byte>  written = { 0xCD, 0xAB };



            rig.target.memory[0x10] = 0x34;
            rig.target.memory[0x11] = 0x12;

            AssertSucceeded (context.Read (atZp, 2, value));
            Assert::AreEqual ((Byte) 0x34, value.bytes[0]);
            Assert::AreEqual ((Byte) 0x12, value.bytes[1]);

            AssertSucceeded (context.Write (GetTargets (context, atZp, 2), written));
            Assert::AreEqual ((Byte) 0xCD, rig.target.memory[0x10]);
            Assert::AreEqual ((Byte) 0xAB, rig.target.memory[0x11]);
        }



        TEST_METHOD (ReadsAndWritesASoftStackSlot)
        {
            Rig                rig;
            CWatchContext      context = rig.MakeContext();
            CValueBytes        value;
            CLocationPiece     slot    = { .kind = CPieceKind::RegisterOffset, .reg = CRegisterMap::GetRegister (CRegisterMap::kDwarfRsBase), .offset = 3 };
            CLocationPiece     framed  = { .kind = CPieceKind::FrameOffset, .offset = 5 };
            CVariableLocation  inSlot  = MakeLocation ({ slot });
            CVariableLocation  inFrame = MakeLocation ({ framed });
            Byte               written = 0x5A;



            rig.target.memory[kStack + 3] = 0x21;
            rig.target.memory[kStack + 5] = 0x43;

            AssertSucceeded (context.Read (inSlot, 1, value));
            Assert::AreEqual ((Byte) 0x21, value.bytes[0]);
            AssertSucceeded (context.Read (inFrame, 1, value));
            Assert::AreEqual ((Byte) 0x43, value.bytes[0], L"the frame base is RS0");

            AssertSucceeded (context.Write (GetTargets (context, inSlot, 1), { &written, 1 }));
            Assert::AreEqual ((Byte) 0x5A, rig.target.memory[kStack + 3]);
        }



        TEST_METHOD (SplitStructReadsEachPieceAndOneOptimizedOut)
        {
            Rig                                      rig;
            CWatchContext                            context = rig.MakeContext();
            CValueBytes                              value;
            CVariableLocation                        split   = MakeLocation ({ MakeRegister (CRegisterMap::kDwarfA, 1),
                                                                               { .kind = CPieceKind::Empty, .size = 1 },
                                                                               MakeAddress (0x20, 2) });
            std::vector<std::optional<CByteTarget>>  targets;



            rig.target.registers.a  = 5;
            rig.target.memory[0x20] = 0xFF;
            rig.target.memory[0x21] = 1;

            AssertSucceeded (context.Read (split, 4, value));
            Assert::IsTrue   (value.states[0] == CByteState::Available);
            Assert::AreEqual ((Byte) 5, value.bytes[0]);
            Assert::IsTrue   (value.states[1] == CByteState::OptimizedOut);
            Assert::IsTrue   (value.states[2] == CByteState::Available);
            Assert::AreEqual ((Byte) 0xFF, value.bytes[2]);
            Assert::AreEqual ((Byte) 1,    value.bytes[3]);

            context.GetByteTargets (split, 4, targets);
            Assert::AreEqual ((size_t) 4, targets.size());
            Assert::IsTrue   (targets[0].has_value() && targets[0]->isRegister);
            Assert::IsFalse  (targets[1].has_value());
            Assert::IsTrue   (targets[3].has_value() && targets[3]->address == 0x21);
        }



        //  A caller's frame reads a register from what its call stored. The
        //  live register is the called routine's, so it is no target for an
        //  edit there; memory is.
        TEST_METHOD (ACallersRegisterIsNotWritable)
        {
            Rig                                      rig;
            CWatchFrame                              frame   = { .pc = kPc, .softStackPointer = kStack, .isOuter = true };
            CWatchContext                            context (rig.target, rig.info, frame);
            CVariableLocation                        split   = MakeLocation ({ MakeRegister (CRegisterMap::kDwarfA, 1), MakeAddress (0x20, 1) });
            std::vector<std::optional<CByteTarget>>  targets;



            context.GetByteTargets (split, 2, targets);

            Assert::AreEqual ((size_t) 2, targets.size());
            Assert::IsFalse  (targets[0].has_value(), L"the register");
            Assert::IsTrue   (targets[1].has_value() && targets[1]->address == 0x20);
        }



        TEST_METHOD (ConstantReadsAndIsNotWritable)
        {
            Rig                                      rig;
            CWatchContext                            context  = rig.MakeContext();
            CValueBytes                              value;
            CVariableLocation                        constant = MakeLocation ({ { .kind = CPieceKind::Constant, .constant = 23 } });
            std::vector<std::optional<CByteTarget>>  targets;



            AssertSucceeded (context.Read (constant, 1, value));
            Assert::AreEqual ((Byte) 23, value.bytes[0]);

            context.GetByteTargets (constant, 1, targets);
            Assert::IsFalse (targets[0].has_value());
        }



        TEST_METHOD (NoLocationIsOptimizedOut)
        {
            Rig                rig;
            CWatchContext      context = rig.MakeContext();
            CValueBytes        value;
            CVariableLocation  none;
            CVariableLocation  listed;



            AssertSucceeded (context.Read (none, 2, value));
            Assert::IsTrue (value.states[0] == CByteState::OptimizedOut && value.states[1] == CByteState::OptimizedOut);

            listed.kind = CLocationKind::List;
            listed.list.entries.push_back ({ .begin = kPc + 0x10, .end = kPc + 0x20, .expression = { { MakeRegister (CRegisterMap::kDwarfA) } } });

            AssertSucceeded (context.Read (listed, 1, value));
            Assert::IsTrue (value.states[0] == CByteState::OptimizedOut, L"no entry covers the PC");
        }



        //  A variable with no location reads as optimized out. One
        //  whose location list has no entry for the PC reads as live
        //  elsewhere, in the pieces of the first entry that has a place.
        TEST_METHOD (OptimizedOutTextSaysWhereTheVariableLivesElsewhere)
        {
            Rig                rig;
            CWatchContext      context = rig.MakeContext();
            CValueBytes        value;
            CVariableLocation  none;
            CVariableLocation  listed;
            CVariableLocation  empty;



            AssertSucceeded (context.Read (none, 1, value));
            Assert::AreEqual (std::string (CTypeFormatter::kpszOptimizedOut), CTypeFormatter::GetMissingText (value));

            listed.kind = CLocationKind::List;
            listed.list.entries.push_back ({ .begin = kPc + 0x10, .end = kPc + 0x20,
                                             .expression = { { MakeRegister (CRegisterMap::kDwarfRcBase + 4), MakeRegister (CRegisterMap::kDwarfX) } } });
            AssertSucceeded (context.Read (listed, 2, value));
            Assert::AreEqual (std::string ("<not live here>"),                 CTypeFormatter::GetMissingText (value));
            Assert::AreEqual (std::string ("in RC4 and X from $2110 to $2120"), CTypeFormatter::GetMissingDetail (value), L"the detail is for the tip");

            empty.kind = CLocationKind::List;
            empty.list.entries.push_back ({ .begin = kPc, .end = kPc + 0x10, .expression = { { { .kind = CPieceKind::Empty } } } });
            AssertSucceeded (context.Read (empty, 1, value));
            Assert::AreEqual (std::string (CTypeFormatter::kpszOptimizedOut), CTypeFormatter::GetMissingText (value), L"an entry with only empty pieces places it nowhere");
        }



        TEST_METHOD (UnmappedRegisterIsNotAvailable)
        {
            Rig                rig;
            CWatchContext      context  = rig.MakeContext();
            CValueBytes        value;
            CVariableLocation  unmapped = MakeLocation ({ { .kind = CPieceKind::Register } });



            AssertSucceeded (context.Read (unmapped, 1, value));
            Assert::IsTrue (value.states[0] == CByteState::NotAvailable);
        }



        TEST_METHOD (SoftStackIsNotAvailableBeforeThePrologue)
        {
            Rig                                      rig;
            CWatchContext                            context = rig.MakeContext (0);
            CValueBytes                              value;
            CLocationPiece                           slot    = { .kind = CPieceKind::RegisterOffset, .reg = CRegisterMap::GetRegister (CRegisterMap::kDwarfRsBase), .offset = 3 };
            CVariableLocation                        inSlot  = MakeLocation ({ slot });
            std::vector<std::optional<CByteTarget>>  targets;



            AssertSucceeded (context.Read (inSlot, 1, value));
            Assert::IsTrue (value.states[0] == CByteState::NotAvailable);

            context.GetByteTargets (inSlot, 1, targets);
            Assert::IsFalse (targets[0].has_value());
        }



        TEST_METHOD (SoftStackPointerIsReadFromRs0)
        {
            Rig  rig;



            rig.target.memory[kRc0]     = 0x34;
            rig.target.memory[kRc0 + 1] = 0x12;

            Assert::AreEqual ((Word) 0x1234, CWatchContext::ReadSoftStackPointer (rig.target, rig.info.registerMap));
        }
    };
}
