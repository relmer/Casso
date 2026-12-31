#include "Pch.h"

#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/ConditionContext.h"
#include "Debugger/DebugExpressionEvaluator.h"
#include "Debugger/Handlers/RegisterHandlers.h"
#include "DebuggerTests/HandlerTestRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterCommandTests
//
//  RC0-RC31 and RS0-RS15 in the R command, in expressions, and in breakpoint
//  conditions: usable while llvm-mos debug info is loaded, and not registers
//  without it. RC0 is at $80, not at zero.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (SoftRegisterCommandTests)
    {
    public:

        using Rig = HandlerRig<RegisterHandlers>;

        static constexpr Word  kRc0 = 0x80;


        static void LoadInfo (Rig & rig)
        {
            DebugFile                    file;
            std::shared_ptr<CDebugInfo>  info = std::make_shared<CDebugInfo>();

            info->registerMap.SetRc0 (kRc0);
            file.cDebugInfo = info;
            rig.session.GetFiles().SetDebugFile (std::move (file), L"C:\\Work\\calls.sys.elf");

            rig.target.memory[kRc0 + 4] = 0x12;
            rig.target.memory[kRc0]     = 0x00;
            rig.target.memory[kRc0 + 1] = 0x9F;
        }


        static HRESULT Evaluate (Rig & rig, const std::string & text, int32_t & value, std::string & error)
        {
            return DebugExpressionEvaluator::ParseAndEvaluate (text, rig.session, value, error);
        }


        static bool IsMet (Rig & rig, const std::string & text)
        {
            Expression              condition;
            std::string             error;
            std::optional<int32_t>  result;

            Assert::AreEqual (S_OK, DebugExpressionEvaluator::ParseCondition (text, condition, error), TextEncoding::NarrowToWide (error).c_str());
            return ConditionContext::IsMet (condition, rig.session, std::nullopt, std::nullopt, result);
        }



        TEST_METHOD (RSetsAnRcRegisterInZeroPage)
        {
            Rig    rig;
            Reply  reply;



            LoadInfo (rig);
            reply = rig.RunOk ("R RC5 A5");

            Assert::AreEqual ((Byte) 0xA5, rig.target.memory[kRc0 + 5]);
            Assert::IsTrue   (std::holds_alternative<RegistersData> (reply.data));
            Assert::AreEqual ((Byte) 0xA5, std::get<RegistersData> (reply.data).softRegisters->at (5), L"the reply has the registers as they now are");
            Assert::AreEqual (std::string ("RC5"), std::get<RegistersData> (reply.data).only, L"the text lists the register that was written");
        }


        TEST_METHOD (RSetsAnRsRegisterAsAWord)
        {
            Rig  rig;



            LoadInfo (rig);
            rig.RunOk ("R RS1 BEEF");

            Assert::AreEqual ((Byte) 0xEF, rig.target.memory[kRc0 + 2]);
            Assert::AreEqual ((Byte) 0xBE, rig.target.memory[kRc0 + 3]);
        }


        TEST_METHOD (AnRcRegisterTakesOnlyAByte)
        {
            Rig  rig;



            LoadInfo (rig);
            rig.RunFails ("R RC5 100", "value out of range");
            Assert::AreEqual ((Byte) 0, rig.target.memory[kRc0 + 5], L"nothing was written");
        }


        TEST_METHOD (RcAndRsAreNotRegistersWithoutCDebugInfo)
        {
            Rig  rig;



            rig.RunFails ("R RC5 12", "invalid arguments");
            Assert::AreEqual ((Byte) 0, rig.target.memory[kRc0 + 5]);
        }


        TEST_METHOD (RcPastRc31IsNotARegister)
        {
            Rig  rig;



            LoadInfo (rig);
            rig.RunFails ("R RC32 1", "invalid arguments");
        }


        TEST_METHOD (ShowingTheRegistersHasTheRcBytesWhileCDebugInfoIsLoaded)
        {
            Rig    rig;
            Reply  plain = rig.RunOk ("R");
            Reply  withInfo;



            Assert::IsFalse (std::get<RegistersData> (plain.data).softRegisters.has_value());

            LoadInfo (rig);
            withInfo = rig.RunOk ("R");

            Assert::IsTrue   (std::get<RegistersData> (withInfo.data).softRegisters.has_value());
            Assert::AreEqual ((Byte) 0x12, std::get<RegistersData> (withInfo.data).softRegisters->at (4));
        }


        TEST_METHOD (SessionReadsRcAndRsAsRegisters)
        {
            Rig   rig;
            Word  value = 0;



            LoadInfo (rig);

            Assert::IsTrue   (rig.session.TryGetRegister ("RC4", value));
            Assert::AreEqual ((Word) 0x12, value);
            Assert::IsTrue   (rig.session.TryGetRegister ("RS0", value));
            Assert::AreEqual ((Word) 0x9F00, value);
            Assert::IsFalse  (rig.session.TryGetRegister ("RC32", value));
        }


        TEST_METHOD (SessionHasNoRcOrRsWithoutCDebugInfo)
        {
            Rig   rig;
            Word  value = 0;



            rig.target.memory[kRc0 + 4] = 0x12;

            Assert::IsFalse (rig.session.TryGetRegister ("RC4", value));
            Assert::IsFalse (rig.session.TryGetRegister ("RS0", value));
        }


        TEST_METHOD (ExpressionsReadRcAndRs)
        {
            Rig          rig;
            int32_t      value = 0;
            std::string  error;



            LoadInfo (rig);

            Assert::AreEqual (S_OK,         Evaluate (rig, "RC4 + 1", value, error), TextEncoding::NarrowToWide (error).c_str());
            Assert::AreEqual (0x13,         value);
            Assert::AreEqual (S_OK,         Evaluate (rig, "rs0", value, error), TextEncoding::NarrowToWide (error).c_str());
            Assert::AreEqual (0x9F00,       value, L"in any case");
            Assert::AreEqual (S_OK,         Evaluate (rig, "RS0 - RC4", value, error), TextEncoding::NarrowToWide (error).c_str());
            Assert::AreEqual (0x9F00 - 0x12, value);
        }


        TEST_METHOD (AtSignRegistersTakeRcAndRsInAnyCase)
        {
            Rig          rig;
            int32_t      value = 0;
            std::string  error;



            LoadInfo (rig);

            Assert::AreEqual (S_OK, Evaluate (rig, "@RS0", value, error), TextEncoding::NarrowToWide (error).c_str());
            Assert::AreEqual (0x9F00, value);
            Assert::AreEqual (S_OK, Evaluate (rig, "@rs0", value, error), TextEncoding::NarrowToWide (error).c_str());
            Assert::AreEqual (0x9F00, value);
            Assert::AreEqual (S_OK, Evaluate (rig, "@rc4", value, error), TextEncoding::NarrowToWide (error).c_str());
            Assert::AreEqual (0x12,   value);
            Assert::AreNotEqual (S_OK, Evaluate (rig, "@rc32", value, error), L"RC32 is not a register");
        }


        TEST_METHOD (AnExpressionNamingRcWithoutCDebugInfoIsAnError)
        {
            Rig          rig;
            int32_t      value = 0;
            std::string  error;



            Assert::AreNotEqual (S_OK, Evaluate (rig, "RC4 + 1", value, error));
            Assert::IsFalse     (error.empty());
        }


        TEST_METHOD (AProgramSymbolOfTheSameNameComesBeforeTheRegister)
        {
            Rig          rig;
            int32_t      value = 0;
            std::string  error;



            LoadInfo (rig);
            rig.session.GetSymbols().Add (SymbolTableId::User, "RC4", 0x1234);

            Assert::AreEqual (S_OK,   Evaluate (rig, "RC4", value, error));
            Assert::AreEqual (0x1234, value);
        }


        TEST_METHOD (ConditionsReadRcAndRs)
        {
            Rig  rig;



            LoadInfo (rig);

            Assert::IsTrue  (IsMet (rig, "RC4 == 12"));
            Assert::IsFalse (IsMet (rig, "RC4 == 13"));
            Assert::IsTrue  (IsMet (rig, "RS0 == 9F00"));

            rig.target.memory[kRc0 + 4] = 0x13;
            Assert::IsTrue  (IsMet (rig, "RC4 == 13"), L"read again at each evaluation");
        }



        //  A C global called `x` is a C variable and a symbol. In a condition
        //  the letter is the X register all the same.
        TEST_METHOD (ARegisterLetterInAConditionIsTheRegister)
        {
            Rig                          rig;
            DebugFile                    file;
            std::shared_ptr<CDebugInfo>  info = std::make_shared<CDebugInfo>();



            info->variables.push_back ({ .name = "x", .scope = CVariableScope::Global });
            file.cDebugInfo = info;
            rig.session.GetFiles().SetDebugFile (std::move (file), L"C:\\Work\\calls.sys.elf");
            rig.session.GetSymbols().Add (SymbolTableId::User, "x", 0x2010);

            rig.target.registers.x = 5;
            Assert::IsTrue  (IsMet (rig, "x == 5"));
            Assert::IsTrue  (IsMet (rig, "X == 5"));

            rig.target.registers.x = 6;
            Assert::IsFalse (IsMet (rig, "x == 5"));
        }
    };
}
