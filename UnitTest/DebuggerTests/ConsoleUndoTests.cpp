#include "Pch.h"

#include "ControllerRig.h"
#include "Ui/Debugger/ConsoleUndo.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ConsoleUndoTests
//
//  The console's UNDO and REDO, which take back the registers and memory
//  that the console's own lines changed.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (ConsoleUndoTests)
    {
    public:
        static Byte  Peek (ControllerRig & rig, Word address)
        {
            Byte  value = 0;



            (void) rig.controller.GetSession().GetTarget().TryPeek (address, value);
            return value;
        }



        static void  Run (ControllerRig & rig, const std::string & line)
        {
            (void) rig.view.GetCommands().ExecuteConsoleLine (rig.controller.GetSession(), line);
        }



        TEST_METHOD (UndoTakesBackRegistersBytesAndAFillAndRedoPutsThemBack)
        {
            ControllerRig  rig;
            Byte           at2000 = Peek (rig, 0x2000);
            Byte           at2102 = Peek (rig, 0x2102);



            Run (rig, "r a 12");
            Run (rig, "meb 2000 aa bb");
            Run (rig, "f 2100:2103 55");

            Assert::AreEqual ((Byte) 0x12, rig.controller.GetSession().GetTarget().GetRegisters().a);
            Assert::AreEqual ((Byte) 0x55, Peek (rig, 0x2102));

            Run (rig, "undo");
            Assert::AreEqual (at2102, Peek (rig, 0x2102), L"the fill is undone");
            Assert::AreEqual ((Byte) 0xAA, Peek (rig, 0x2000), L"the enter is not");

            Run (rig, "UNDO 2");
            Assert::AreEqual (at2000, Peek (rig, 0x2000));
            Assert::AreEqual ((Byte) 0x00, rig.controller.GetSession().GetTarget().GetRegisters().a);

            Run (rig, "redo 3");
            Assert::AreEqual ((Byte) 0x12, rig.controller.GetSession().GetTarget().GetRegisters().a);
            Assert::AreEqual ((Byte) 0xBB, Peek (rig, 0x2001));
            Assert::AreEqual ((Byte) 0x55, Peek (rig, 0x2103));
        }



        //  A line that switches a bank is no step and ends what could be
        //  undone: the addresses are other memory now.
        TEST_METHOD (ALineThatSwitchesABankEndsUndo)
        {
            ControllerRig  rig;
            Byte           atD000 = 0;



            Run (rig, "meb 2000 aa");
            Run (rig, "in c080");
            atD000 = Peek (rig, 0xD000);

            Run (rig, "undo");
            Assert::AreEqual ((Byte) 0xAA, Peek (rig, 0x2000), L"the enter is not undone");
            Assert::AreEqual (atD000, Peek (rig, 0xD000), L"and no byte of the other bank was written");
        }



        TEST_METHOD (ALineThatChangesNothingIsNoStep)
        {
            ControllerRig             rig;
            std::vector<std::string>  lines;
            Byte                      at2000 = Peek (rig, 0x2000);



            Run (rig, "meb 2000 aa");
            Run (rig, "mdb 2000");
            lines = rig.view.GetCommands().ExecuteConsoleLine (rig.controller.GetSession(), "undo");

            Assert::AreEqual (at2000, Peek (rig, 0x2000), L"undo skips the line that only read memory");
            Assert::AreEqual (std::string ("Undid: meb 2000 aa"), lines.back());

            lines = rig.view.GetCommands().ExecuteConsoleLine (rig.controller.GetSession(), "undo");
            Assert::AreEqual (std::string ("Nothing to undo."), lines.back());
        }



        TEST_METHOD (ANewLineDropsWhatCouldBeRedone)
        {
            ControllerRig             rig;
            std::vector<std::string>  lines;
            Byte                      at2000 = Peek (rig, 0x2000);



            Run (rig, "meb 2000 aa");
            Run (rig, "undo");
            Run (rig, "meb 2001 bb");
            lines = rig.view.GetCommands().ExecuteConsoleLine (rig.controller.GetSession(), "redo");

            Assert::AreEqual (std::string ("Nothing to redo."), lines.back());
            Assert::AreEqual (at2000, Peek (rig, 0x2000));
        }



        TEST_METHOD (TryParseTakesACountAndAModePrefix)
        {
            bool  redo  = false;
            int   count = 0;



            Assert::IsTrue  (ConsoleUndo::TryParse ("Undo", redo, count));
            Assert::IsFalse (redo);
            Assert::AreEqual (1, count);

            Assert::IsTrue  (ConsoleUndo::TryParse ("!redo 4", redo, count));
            Assert::IsTrue  (redo);
            Assert::AreEqual (4, count);

            Assert::IsFalse (ConsoleUndo::TryParse ("undo x",   redo, count));
            Assert::IsFalse (ConsoleUndo::TryParse ("undo 0",   redo, count));
            Assert::IsFalse (ConsoleUndo::TryParse ("undone",   redo, count));
            Assert::IsFalse (ConsoleUndo::TryParse ("undo 1 2", redo, count));
        }
    };
}
