#include "Pch.h"

#include "Debugger/CDebug/DwarfConstants.h"
#include "Debugger/CDebug/DwarfLocation.h"
#include "Debugger/CDebug/DwarfSections.h"
#include "DebuggerTests/CDebug/DwarfImageBuilder.h"
#include "DebuggerTests/CDebug/MockLocationContext.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DwarfLocationTests
//
//  Location expressions as llvm-mos writes them, reduced to pieces and read
//  from a mock machine, and location lists looked up by PC.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    //  DWARF register operands, as ULEB128 bytes.
    static const std::vector<Byte>  s_kRc28  = { 0x9c, 0x80, 0x08 };   // 0x2001c
    static const std::vector<Byte>  s_kRs0   = { 0x80, 0x80, 0x0c };   // 0x30000
    static const std::vector<Byte>  s_kXlsb  = { 0x81, 0x02 };         // 257
    static const std::vector<Byte>  s_kFlagV = { 0x85, 0x04 };         // 517

    static constexpr Byte  s_kUnsigned8Die  = 0x2b;
    static constexpr Byte  s_kUnsigned16Die = 0x2f;



    TEST_CLASS (DwarfLocationTests)
    {
    public:

        std::map<std::string, std::vector<Byte>>  m_built;
        DwarfSections                             m_sections;

        //  An environment with $2100 and $0060 in .debug_addr, and base
        //  types of 1 and 2 bytes at the unit offsets the fixtures use.
        DwarfExpressionEnvironment MakeEnvironment()
        {
            DwarfImageBuilder           builder;
            DwarfExpressionEnvironment  env;



            builder.AddAddress (0x2100);
            builder.AddAddress (0x0060);
            m_built = builder.BuildSections();
            DwarfImageBuilder::FillSections (m_built, m_sections);

            env.sections    = &m_sections;
            env.addrBase    = DwarfImageBuilder::kAddrBase;
            env.addressSize = sizeof (uint32_t);
            env.getBaseType = [] (uint64_t offset, uint32_t & size, bool & isSigned)
            {
                isSigned = false;
                size     = offset == s_kUnsigned8Die ? 1u : 2u;
                return offset == s_kUnsigned8Die || offset == s_kUnsigned16Die;
            };

            return env;
        }

        static std::vector<Byte> Join (std::initializer_list<std::vector<Byte>> parts)
        {
            std::vector<Byte>  out;



            for (const std::vector<Byte> & part : parts)
            {
                out.insert (out.end(), part.begin(), part.end());
            }

            return out;
        }

        CLocationExpression Reduce (const std::vector<Byte> & bytes)
        {
            CLocationExpression  expression;
            std::string          error;



            Assert::AreEqual (S_OK, DwarfLocation::Reduce (bytes, MakeEnvironment(), expression, error));
            return expression;
        }



        TEST_METHOD (Reg0IsRegisterA)
        {
            CLocationExpression  e = Reduce ({ DW_OP_reg0 });
            MockLocationContext  context;
            CValueBytes          value;



            Assert::AreEqual ((size_t) 1, e.pieces.size());
            Assert::IsTrue   (e.pieces[0].kind == CPieceKind::Register);
            Assert::IsTrue   (e.pieces[0].reg.kind == CRegisterKind::A);

            context.a = 0x42;
            Assert::AreEqual (S_OK, DwarfLocation::Read (e, 1, context, value));
            Assert::AreEqual ((Byte) 0x42, value.bytes[0]);
            Assert::IsTrue   (value.states[0] == CByteState::Available);
        }



        TEST_METHOD (RegxIsAnImaginaryRegister)
        {
            CLocationExpression  e = Reduce (Join ({ { DW_OP_regx }, s_kRc28 }));
            MockLocationContext  context;
            CValueBytes          value;



            Assert::IsTrue   (e.pieces[0].kind == CPieceKind::Register);
            Assert::IsTrue   (e.pieces[0].reg.kind == CRegisterKind::Rc);
            Assert::AreEqual (28u, e.pieces[0].reg.index);

            context.memory[28] = 0x99;
            Assert::AreEqual (S_OK, DwarfLocation::Read (e, 1, context, value));
            Assert::AreEqual ((Byte) 0x99, value.bytes[0]);
        }



        TEST_METHOD (BregxOnRs0IsASoftStackSlot)
        {
            CLocationExpression  e = Reduce (Join ({ { DW_OP_bregx }, s_kRs0, { 10 } }));
            MockLocationContext  context;
            CValueBytes          value;



            Assert::IsTrue   (e.pieces[0].kind == CPieceKind::RegisterOffset);
            Assert::IsTrue   (e.pieces[0].reg.kind == CRegisterKind::Rs);
            Assert::AreEqual ((int64_t) 10, e.pieces[0].offset);

            context.SetWord (0, 0x9000);
            context.SetWord (0x900a, 0xbeef);
            Assert::AreEqual (S_OK, DwarfLocation::Read (e, 2, context, value));
            Assert::AreEqual ((Byte) 0xef, value.bytes[0]);
            Assert::AreEqual ((Byte) 0xbe, value.bytes[1]);
        }



        TEST_METHOD (FbregIsRelativeToTheFrameBase)
        {
            CLocationExpression  e = Reduce ({ DW_OP_fbreg, 2 });
            MockLocationContext  context;
            CValueBytes          value;



            Assert::IsTrue (e.pieces[0].kind == CPieceKind::FrameOffset);

            context.frameBase      = 0x8ff0;
            context.memory[0x8ff2] = 0x17;
            Assert::AreEqual (S_OK, DwarfLocation::Read (e, 1, context, value));
            Assert::AreEqual ((Byte) 0x17, value.bytes[0]);

            context.frameBase.reset();
            Assert::AreEqual (S_OK, DwarfLocation::Read (e, 1, context, value));
            Assert::IsTrue   (value.states[0] == CByteState::NotAvailable, L"no frame base, no value");
        }



        TEST_METHOD (AddrAndAddrxAreAbsoluteAddresses)
        {
            CLocationExpression  direct  = Reduce ({ DW_OP_addr, 0x34, 0x12, 0, 0 });
            CLocationExpression  indexed = Reduce ({ DW_OP_addrx, 1, DW_OP_plus_uconst, 5 });



            Assert::IsTrue   (direct.pieces[0].kind == CPieceKind::Address);
            Assert::AreEqual (0x1234u, direct.pieces[0].address);
            Assert::IsTrue   (indexed.pieces[0].kind == CPieceKind::Address);
            Assert::AreEqual (0x65u,   indexed.pieces[0].address, L"$0060 from .debug_addr, plus 5");
        }



        TEST_METHOD (LiteralsAndConstantsWithStackValueAreConstants)
        {
            CLocationExpression  lit    = Reduce ({ DW_OP_lit0 + 18, DW_OP_stack_value });
            CLocationExpression  constu = Reduce ({ DW_OP_constu, 0x34, DW_OP_stack_value });
            CLocationExpression  consts = Reduce ({ DW_OP_consts, 0x9b, 0x7f, DW_OP_stack_value });
            MockLocationContext  context;
            CValueBytes          value;



            Assert::IsTrue   (lit.pieces[0].kind == CPieceKind::Constant);
            Assert::AreEqual ((uint64_t) 18,   lit.pieces[0].constant);
            Assert::AreEqual ((uint64_t) 0x34, constu.pieces[0].constant);

            Assert::AreEqual (S_OK, DwarfLocation::Read (consts, 2, context, value));
            Assert::AreEqual ((Byte) 0x9b, value.bytes[0], L"-101 as a 16-bit value");
            Assert::AreEqual ((Byte) 0xff, value.bytes[1]);
        }



        TEST_METHOD (ConvertWidensAOneBitRegisterTo16Bits)
        {
            CLocationExpression  e = Reduce (Join ({ { DW_OP_bregx }, s_kXlsb, { 0, DW_OP_convert, s_kUnsigned8Die, DW_OP_convert, s_kUnsigned16Die, DW_OP_stack_value } }));
            MockLocationContext  context;
            CValueBytes          value;



            Assert::IsTrue (e.pieces[0].kind == CPieceKind::Computed);

            context.x = 0x03;
            Assert::AreEqual (S_OK, DwarfLocation::Read (e, 2, context, value));
            Assert::AreEqual ((Byte) 1, value.bytes[0], L"bit 0 of X");
            Assert::AreEqual ((Byte) 0, value.bytes[1]);

            context.x = 0x02;
            Assert::AreEqual (S_OK, DwarfLocation::Read (e, 2, context, value));
            Assert::AreEqual ((Byte) 0, value.bytes[0]);
        }



        TEST_METHOD (ConvertReadsTheOverflowFlag)
        {
            CLocationExpression  e = Reduce (Join ({ { DW_OP_bregx }, s_kFlagV, { 0, DW_OP_convert, s_kUnsigned8Die, DW_OP_convert, s_kUnsigned16Die, DW_OP_stack_value } }));
            MockLocationContext  context;
            CValueBytes          value;



            context.p = 0x40;
            Assert::AreEqual (S_OK, DwarfLocation::Read (e, 2, context, value));
            Assert::AreEqual ((Byte) 1, value.bytes[0]);
        }



        TEST_METHOD (EmptyPieceIsOptimizedOut)
        {
            CLocationExpression  e = Reduce ({ DW_OP_piece, 1, DW_OP_reg1, DW_OP_piece, 1 });
            MockLocationContext  context;
            CValueBytes          value;



            Assert::AreEqual ((size_t) 2, e.pieces.size());
            Assert::IsTrue   (e.pieces[0].kind == CPieceKind::Empty);
            Assert::AreEqual (1u, e.pieces[0].size);
            Assert::IsTrue   (e.pieces[1].reg.kind == CRegisterKind::X);

            context.x = 0x20;
            Assert::AreEqual (S_OK, DwarfLocation::Read (e, 2, context, value));
            Assert::IsTrue   (value.states[0] == CByteState::OptimizedOut);
            Assert::IsTrue   (value.states[1] == CByteState::Available);
            Assert::AreEqual ((Byte) 0x20, value.bytes[1]);
        }



        TEST_METHOD (StructSplitOverAStackSlotTwoRegistersAndAnEmptyPiece)
        {
            CLocationExpression  e = Reduce (Join ({ { DW_OP_bregx }, s_kRs0, { 10, DW_OP_piece, 2, DW_OP_regx }, s_kRc28, { DW_OP_piece, 1, DW_OP_reg0, DW_OP_piece, 1, DW_OP_piece, 2 } }));
            MockLocationContext  context;
            CValueBytes          value;



            Assert::AreEqual ((size_t) 4, e.pieces.size());

            context.SetWord (0, 0x9000);
            context.SetWord (0x900a, 0x1234);
            context.memory[28] = 0x56;
            context.a          = 0x78;

            Assert::AreEqual (S_OK, DwarfLocation::Read (e, 6, context, value));
            Assert::IsTrue (value.bytes == std::vector<Byte> { 0x34, 0x12, 0x56, 0x78, 0, 0 });
            Assert::IsTrue (value.states[3] == CByteState::Available);
            Assert::IsTrue (value.states[4] == CByteState::OptimizedOut);
            Assert::IsTrue (value.states[5] == CByteState::OptimizedOut);
        }



        TEST_METHOD (LocationListFindsTheEntryForAPc)
        {
            DwarfImageBuilder           builder;
            DwarfExpressionEnvironment  env;
            CVariableLocation           location;
            std::string                 error;
            DwarfSections               sections;



            builder.AddAddress (0x2100);
            builder.AddLocationList ({
                DW_LLE_base_addressx, 0,
                DW_LLE_offset_pair, 2, 5, 1, DW_OP_reg0,
                DW_LLE_offset_pair, 5, 8, 1, DW_OP_reg1,
                DW_LLE_end_of_list });
            m_built = builder.BuildSections();
            DwarfImageBuilder::FillSections (m_built, sections);

            env.sections = &sections;
            env.addrBase = DwarfImageBuilder::kAddrBase;
            location.kind = CLocationKind::List;

            Assert::AreEqual (S_OK, DwarfLocation::ReadLocationList (DwarfImageBuilder::kListsBase + sizeof (uint32_t), 0x9999, env, location.list, error));
            Assert::AreEqual ((size_t) 2, location.list.entries.size());
            Assert::AreEqual (0x2102u, location.list.entries[0].begin, L"the base comes from base_addressx, not the unit");

            Assert::IsTrue  (DwarfLocation::FindExpression (location, 0x2103)->pieces[0].reg.kind == CRegisterKind::A);
            Assert::IsTrue  (DwarfLocation::FindExpression (location, 0x2105)->pieces[0].reg.kind == CRegisterKind::X);
            Assert::IsNull  (DwarfLocation::FindExpression (location, 0x2108), L"no entry: optimized out");
            Assert::IsNull  (DwarfLocation::FindExpression (location, 0x2101));
        }



        TEST_METHOD (OffsetPairWithoutABaseEntryUsesTheUnitBase)
        {
            DwarfImageBuilder           builder;
            DwarfExpressionEnvironment  env;
            CLocationList               list;
            std::string                 error;
            DwarfSections               sections;



            builder.AddLocationList ({ DW_LLE_offset_pair, 2, 5, 1, DW_OP_reg0, DW_LLE_end_of_list });
            m_built = builder.BuildSections();
            DwarfImageBuilder::FillSections (m_built, sections);
            env.sections = &sections;

            Assert::AreEqual (S_OK, DwarfLocation::ReadLocationList (DwarfImageBuilder::kListsBase + sizeof (uint32_t), 0x3000, env, list, error));
            Assert::AreEqual (0x3002u, list.entries[0].begin);
            Assert::AreEqual (0x3005u, list.entries[0].end);
        }



        TEST_METHOD (UnmappedRegisterIsNotAvailable)
        {
            CLocationExpression  e = Reduce ({ DW_OP_regx, 4 });
            MockLocationContext  context;
            CValueBytes          value;



            Assert::IsTrue  (e.pieces[0].kind == CPieceKind::NotAvailable);
            Assert::IsFalse (e.pieces[0].reason.empty());

            Assert::AreEqual (S_OK, DwarfLocation::Read (e, 1, context, value));
            Assert::IsTrue  (value.states[0] == CByteState::NotAvailable);
        }



        TEST_METHOD (RegisterWithNoValueAtTheStopIsNotAvailable)
        {
            CLocationExpression  e = Reduce ({ DW_OP_reg0 });
            MockLocationContext  context;
            CValueBytes          value;



            context.unavailable.insert (CRegisterKind::A);
            Assert::AreEqual (S_OK, DwarfLocation::Read (e, 1, context, value));
            Assert::IsTrue   (value.states[0] == CByteState::NotAvailable);
        }



        TEST_METHOD (UnsupportedOperationIsNotAvailableWithAReason)
        {
            CLocationExpression  e = Reduce ({ 0xf3, 0x01 });



            Assert::AreEqual ((size_t) 1, e.pieces.size());
            Assert::IsTrue   (e.pieces[0].kind == CPieceKind::NotAvailable);
            Assert::IsTrue   (e.pieces[0].reason.find ("0xf3") != std::string::npos);
        }



        TEST_METHOD (ExpressionCutShortFails)
        {
            HRESULT              hr         = S_OK;
            CLocationExpression  expression;
            std::string          error;
            std::vector<Byte>    bytes      = { DW_OP_addr, 0x34 };



            hr = DwarfLocation::Reduce (bytes, MakeEnvironment(), expression, error);
            Assert::IsTrue (FAILED (hr));
        }



        TEST_METHOD (FrameBaseRs0ReadsTheRegister)
        {
            CLocationExpression  e           = Reduce (Join ({ { DW_OP_regx }, s_kRs0 }));
            MockLocationContext  context;
            uint32_t             base        = 0;
            bool                 isAvailable = false;



            context.SetWord (0, 0x8f00);
            Assert::AreEqual (S_OK, DwarfLocation::EvaluateFrameBase (e, context, base, isAvailable));
            Assert::IsTrue   (isAvailable);
            Assert::AreEqual (0x8f00u, base);
        }



        //  Counts the bytes of memory a read touches.
        class CountingContext : public MockLocationContext
        {
        public:
            mutable uint32_t  reads = 0;

            bool TryReadMemory (uint32_t address, Byte & value) const override
            {
                reads++;
                return MockLocationContext::TryReadMemory (address, value);
            }
        };



        TEST_METHOD (PieceSizeIsCappedAtTheAddressSpace)
        {
            CLocationExpression  e = Reduce ({ DW_OP_lit0, DW_OP_stack_value, DW_OP_piece, 0xff, 0xff, 0xff, 0xff, 0x0f });



            Assert::AreEqual ((size_t) 1, e.pieces.size());
            Assert::AreEqual (CValueBytes::kMaxSize, e.pieces[0].size);
        }



        TEST_METHOD (PieceLargerThanTheValueReadsOnlyTheValue)
        {
            CLocationExpression  e = Reduce ({ DW_OP_addr, 0x00, 0x20, 0x00, 0x00, DW_OP_piece, 0x80, 0x20 });     // 4096 bytes
            CountingContext      context;
            CValueBytes          value;



            context.SetWord (0x2000, 0x1234);

            Assert::AreEqual (S_OK, DwarfLocation::Read (e, 2, context, value));
            Assert::AreEqual ((size_t) 2,  value.bytes.size());
            Assert::AreEqual ((Byte) 0x34, value.bytes[0]);
            Assert::AreEqual ((Byte) 0x12, value.bytes[1]);
            Assert::AreEqual (2u,          context.reads);
        }



        TEST_METHOD (ValueLargerThanTheAddressSpaceFails)
        {
            HRESULT              hr      = S_OK;
            CLocationExpression  e       = Reduce ({ DW_OP_reg0 });
            MockLocationContext  context;
            CValueBytes          value;



            hr = DwarfLocation::Read (e, CValueBytes::kMaxSize + 1, context, value);
            Assert::IsTrue (FAILED (hr));
            Assert::IsTrue (value.bytes.empty());
        }



        TEST_METHOD (DerefSizeWiderThanEightBytesFails)
        {
            HRESULT              hr      = S_OK;
            CLocationExpression  e       = Reduce ({ DW_OP_lit0, DW_OP_deref_size, 9 });
            MockLocationContext  context;
            CValueBytes          value;



            hr = DwarfLocation::Read (e, 1, context, value);
            Assert::IsTrue (FAILED (hr));
        }
    };
}
