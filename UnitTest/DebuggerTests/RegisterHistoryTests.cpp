#include "Pch.h"

#include "Ui/Debugger/RegisterHistory.h"
#include "Ui/Debugger/SoftRegisterRows.h"
#include "Ui/Debugger/StackHistory.h"
#include "Ui/Debugger/Panes/MemoryEditModel.h"

#include "CppUnitTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace RegisterHistoryTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  RegisterHistoryTests
    //
    //  The registers pane's undo and redo, which belong to the stop the edit
    //  was made at.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (RegisterHistoryTests)
    {
    public:

        //  A run that stops again at the same PC within one frame is never
        //  seen running, but its cycles differ from those of the stop the
        //  edit was made at, and the history goes.
        TEST_METHOD (AStopAgainAtTheSamePcClearsTheHistory)
        {
            RegisterHistory  registers;
            StackHistory     stack;



            registers.Record ("X", 0x05, 0x07, 0x0300, 1000);
            stack.Record     (0x01FD, 0x12, 0x34, 0x0300, 1000);

            registers.OnSnapshot (true, 0x0300, 1000);
            stack.OnSnapshot     (true, 0x0300, 1000);
            Assert::IsTrue (registers.CanUndo() && stack.CanUndo(), L"the same stop");

            registers.OnSnapshot (true, 0x0300, 1006);
            stack.OnSnapshot     (true, 0x0300, 1006);
            Assert::IsFalse (registers.CanUndo(), L"another stop at the same PC");
            Assert::IsFalse (stack.CanUndo());
        }


        TEST_METHOD (UndoAndRedoWriteTheValuesBack)
        {
            RegisterHistory                history;
            std::optional<DebuggerAction>  action;



            history.Record ("S", 0xF0, 0x80, 0x0300);
            history.OnSnapshot (true, 0x0300);

            action = history.TryUndo (CommandMode::AppleWin);
            Assert::IsTrue   (action.has_value());
            Assert::AreEqual (std::string ("S"), action->command.text);
            Assert::AreEqual ((uint32_t) 0xF0, (uint32_t) action->command.a1);
            Assert::IsFalse  (history.CanUndo());

            action = history.TryRedo (CommandMode::AppleWin);
            Assert::IsTrue   (action.has_value());
            Assert::AreEqual ((uint32_t) 0x80, (uint32_t) action->command.a1);
            Assert::IsTrue   (history.CanUndo());
            Assert::IsFalse  (history.CanRedo());
        }


        TEST_METHOD (RunningClearsTheHistory)
        {
            RegisterHistory  history;



            history.Record ("P", 0x30, 0x31, 0x0300);
            history.TryUndo (CommandMode::AppleWin);
            history.Record ("S", 0xF0, 0x80, 0x0300);
            history.OnSnapshot (false, 0x0300);

            Assert::IsFalse (history.CanUndo());
            Assert::IsFalse (history.TryUndo (CommandMode::AppleWin).has_value());
        }


        TEST_METHOD (StoppingAtAnotherPcClearsTheHistory)
        {
            RegisterHistory  history;



            history.Record ("S", 0xF0, 0x80, 0x0300);
            history.TryUndo (CommandMode::AppleWin);
            history.Record ("S", 0xF0, 0x70, 0x0300);
            history.OnSnapshot (true, 0x0302);

            Assert::IsFalse (history.CanUndo());
            Assert::IsFalse (history.CanRedo());
        }


        TEST_METHOD (TheSameStopKeepsTheHistory)
        {
            RegisterHistory  history;



            history.Record ("S", 0xF0, 0x80, 0x0300);
            history.OnSnapshot (true, 0x0300);

            Assert::IsTrue (history.CanUndo());
        }



        //  The registers', the stack's and a memory window's undo come back
        //  from the text a debug project saves; text that does not read
        //  empties the history.
        TEST_METHOD (TheHistoriesComeBackFromTheirText)
        {
            RegisterHistory  registers;
            RegisterHistory  readRegisters;
            StackHistory     stack;
            StackHistory     readStack;
            MemoryEditModel  memory;
            MemoryEditModel  readMemory;



            registers.Record ("A", 0x01, 0x02, 0x0300);
            registers.Record ("X", 0x10, 0x20, 0x0300);
            (void) registers.TryUndo (CommandMode::AppleWin);
            readRegisters.FromText (registers.ToText());

            Assert::AreEqual (registers.ToText(), readRegisters.ToText());
            Assert::IsTrue   (readRegisters.CanUndo() && readRegisters.CanRedo());

            stack.Record (0x01FD, 0x12, 0x34, 0x0300);
            readStack.FromText (stack.ToText());
            Assert::AreEqual (stack.ToText(), readStack.ToText());

            readMemory.SetHistoryText ("0300:0001:A9EA|");
            Assert::AreEqual (std::string ("0300:0001:A9EA|"), readMemory.GetHistoryText());
            Assert::IsTrue   (readMemory.GetUndoText().find (L"$0300") != std::wstring::npos);

            readRegisters.FromText ("nonsense");
            Assert::IsFalse  (readRegisters.CanUndo());
            readMemory.SetHistoryText ("0300:00:A9EA|");
            Assert::AreEqual (std::string ("|"), readMemory.GetHistoryText(), L"replaced and written differ in length");
        }


        //  An RC register's edit is undone by the R command that sets it.
        TEST_METHOD (AnRcEditIsUndoneByRSettingTheRegister)
        {
            RegisterHistory                history;
            std::optional<DebuggerAction>  action;



            history.Record ("RC4", 0x12, 0x34, 0x0300);
            history.OnSnapshot (true, 0x0300);

            action = history.TryUndo (CommandMode::AppleWin);
            Assert::IsTrue   (action.has_value());
            Assert::AreEqual (std::string ("RC4"), action->command.text);
            Assert::AreEqual ((uint32_t) 0x12, (uint32_t) action->command.a1);
            Assert::AreEqual (std::wstring (L"change register RC4"), history.GetRedoText());
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  SoftRegisterRowsTests
    //
    //  The registers pane's rows for llvm-mos's registers.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (SoftRegisterRowsTests)
    {
    public:

        static CSoftRegisters::Bytes MakeBytes()
        {
            CSoftRegisters::Bytes  bytes = {};



            for (size_t i = 0; i < bytes.size(); i++)
            {
                bytes[i] = (Byte) (0xA0 + i);
            }

            return bytes;
        }



        TEST_METHOD (RcRowsComeFirstThenRsRows)
        {
            std::vector<DebuggerViewSnapshot::RegisterRow>  rows;



            SoftRegisterRows::AddRows (MakeBytes(), rows);

            Assert::AreEqual ((size_t) 48, rows.size(), L"RC0-RC31 and RS0-RS15");
            Assert::AreEqual (std::string ("RC0"),  rows[0].name);
            Assert::AreEqual (std::string ("RC31"), rows[31].name);
            Assert::AreEqual (std::string ("RS0"),  rows[32].name);
            Assert::AreEqual (std::string ("RS15"), rows[47].name);
        }


        TEST_METHOD (AnRcRowIsAByteAndAnRsRowIsTheWordOverTwoOfThem)
        {
            std::vector<DebuggerViewSnapshot::RegisterRow>  rows;



            SoftRegisterRows::AddRows (MakeBytes(), rows);

            Assert::AreEqual (CSoftRegisters::kRcCount + CSoftRegisters::kRsCount, rows.size(), L"RC0-RC31 and RS0-RS15");
            Assert::AreEqual (std::string ("A4"),   rows[4].value,  L"RC4");
            Assert::AreEqual (std::string ("A1A0"), rows[32].value, L"RS0 is RC1:RC0");
            Assert::AreEqual (std::string ("ABAA"), rows[37].value, L"RS5 is RC11:RC10");
        }


        TEST_METHOD (OnlyRs0HasALabel)
        {
            std::vector<DebuggerViewSnapshot::RegisterRow>  rows;



            SoftRegisterRows::AddRows (MakeBytes(), rows);

            Assert::AreEqual (CSoftRegisters::kRcCount + CSoftRegisters::kRsCount, rows.size(), L"RC0-RC31 and RS0-RS15");
            Assert::AreEqual (std::string ("RS0 (soft stack pointer)"), rows[32].label);
            Assert::AreEqual (std::string(), rows[0].label);
            Assert::AreEqual (std::string(), rows[33].label);
        }


        TEST_METHOD (RowsAreAddedAfterTheOnesThere)
        {
            std::vector<DebuggerViewSnapshot::RegisterRow>  rows = { { "A", "00" } };



            SoftRegisterRows::AddRows (MakeBytes(), rows);

            Assert::AreEqual (CSoftRegisters::kRcCount + CSoftRegisters::kRsCount + 1, rows.size());
            Assert::AreEqual (std::string ("A"),   rows[0].name);
            Assert::AreEqual (std::string ("RC0"), rows[1].name);
        }
    };
}
