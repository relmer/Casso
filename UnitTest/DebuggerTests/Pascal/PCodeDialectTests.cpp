#include "Pch.h"

#include "Debugger/Pascal/PCodeDialect.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeDialectTests
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PCodeDialectTests)
    {
    public:

        static constexpr PCodeDialectId  kDialects[] = { PCodeDialectId::Apple2 };

        TEST_METHOD (Every_opcode_has_a_mnemonic)
        {
            int  checked   = 0;
            int  undefined = 0;



            for (PCodeDialectId id : kDialects)
            {
                const PCodeDialect & dialect = PCodeDialect::Get (id);

                for (int opcode = PCodeDialect::kFirstOpcode; opcode < (int) PCodeOp::Sldl; opcode++)
                {
                    const PCodeOpcode & entry = dialect.GetOpcode ((Byte) opcode);

                    Assert::IsNotNull (entry.mnemonic);
                    undefined += entry.operand == PCodeOperand::Undefined ? 1 : 0;
                    checked++;
                }
            }

            Assert::AreEqual ((int) std::size (kDialects) * 88, checked);
            Assert::AreEqual ((int) std::size (kDialects), undefined, L"only opcode 210");
        }

        TEST_METHOD (The_enum_matches_the_mnemonics)
        {
            const PCodeDialect & dialect = PCodeDialect::Get (PCodeDialectId::Apple2);



            Assert::AreEqual ("ABI", dialect.GetOpcode ((Byte) PCodeOp::Abi).mnemonic);
            Assert::AreEqual ("CSP", dialect.GetOpcode ((Byte) PCodeOp::Csp).mnemonic);
            Assert::AreEqual ("FJP", dialect.GetOpcode ((Byte) PCodeOp::Fjp).mnemonic);
            Assert::AreEqual ("RNP", dialect.GetOpcode ((Byte) PCodeOp::Rnp).mnemonic);
            Assert::AreEqual ("STR", dialect.GetOpcode ((Byte) PCodeOp::Str).mnemonic);
            Assert::AreEqual ("RBP", dialect.GetOpcode ((Byte) PCodeOp::Rbp).mnemonic);
            Assert::AreEqual ("STL", dialect.GetOpcode ((Byte) PCodeOp::Stl).mnemonic);
            Assert::AreEqual ("CXP", dialect.GetOpcode ((Byte) PCodeOp::Cxp).mnemonic);
            Assert::AreEqual ("XIT", dialect.GetOpcode ((Byte) PCodeOp::Xit).mnemonic);
        }

        TEST_METHOD (Every_standard_procedure_in_the_enum_has_an_identifier)
        {
            static constexpr PCodeStandard  kNamed[] =
            {
                PCodeStandard::Ioc,            PCodeStandard::New,    PCodeStandard::MoveLeft, PCodeStandard::MoveRight, PCodeStandard::Exit,
                PCodeStandard::UnitRead,       PCodeStandard::UnitWrite, PCodeStandard::IdSearch, PCodeStandard::TreeSearch,
                PCodeStandard::Time,           PCodeStandard::FillChar, PCodeStandard::Scan, PCodeStandard::UnitStatus, PCodeStandard::LoadSegment,
                PCodeStandard::ReleaseSegment, PCodeStandard::Trunc,  PCodeStandard::Round, PCodeStandard::Mark, PCodeStandard::Release,
                PCodeStandard::IoResult,       PCodeStandard::UnitBusy, PCodeStandard::PowerOfTen, PCodeStandard::UnitWait,
                PCodeStandard::UnitClear,      PCodeStandard::Halt,   PCodeStandard::MemAvail,
            };
            const PCodeDialect & dialect = PCodeDialect::Get (PCodeDialectId::Apple2);



            for (PCodeStandard number : kNamed)
            {
                Assert::IsNotNull (dialect.GetStandardProcedure ((Byte) number), std::to_wstring ((int) number).c_str());
            }

            Assert::IsNull (dialect.GetStandardProcedure (200));
        }

        TEST_METHOD (Every_execution_error_has_a_text)
        {
            static constexpr int  kErrors = 17;
            const PCodeDialect  & dialect = PCodeDialect::Get (PCodeDialectId::Apple2);



            for (int number = 0; number < kErrors; number++)
            {
                Assert::IsNotNull (dialect.GetErrorText (number), std::to_wstring (number).c_str());
            }

            Assert::AreEqual ("Value range error", dialect.GetErrorText (1));
            Assert::AreEqual ("Divide by zero",    dialect.GetErrorText (6));
        }
    };
}
