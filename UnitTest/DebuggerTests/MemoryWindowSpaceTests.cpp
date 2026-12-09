#include "Pch.h"

#include "Debugger/Handlers/MemoryHandlers.h"
#include "HandlerTestRig.h"
#include "Ui/Debugger/MemoryGoTo.h"
#include "Ui/Debugger/MemoryWindowViews.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowSpaceTests
//
//  A memory window's Go to with a memory space, as in BANK2:3000, and the
//  window reading that space; a machine without the space refuses it, and
//  a window without one reads the current view.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (MemoryWindowSpaceTests)
    {
    public:

        using Rig = HandlerRig<MemoryHandlers>;


        static void ListApple3Spaces (MockDebugTarget & target)
        {
            target.spaces = { { "BANK0",  0x2000, 0x9FFF }, { "BANK1",  0x2000, 0x9FFF }, { "BANK2", 0x2000, 0x9FFF },
                              { "SYSTEM", 0x0000, 0x1FFF }, { "SYSTEM", 0xA000, 0xFFFF }, { "ROM",   0xF000, 0xFFFF } };
        }

        static bool Resolve (Rig & rig, const std::string & text, std::string & space, Word & address, std::string & error)
        {
            return MemoryGoTo::TryResolveSpaceAddress (rig.session, text, space, address, error);
        }

        static const DebuggerViewSnapshot::MemoryWindow & GetWindow (const DebuggerViewSnapshot & snapshot, int id)
        {
            auto  found = std::ranges::find_if (snapshot.memoryWindows, [id] (const DebuggerViewSnapshot::MemoryWindow & window) { return window.id == id; });



            Assert::IsTrue (found != snapshot.memoryWindows.end(), L"the window is in the snapshot");
            return *found;
        }



        TEST_METHOD (GoTo_TakesEachApple3Space)
        {
            Rig          rig;
            std::string  space;
            std::string  error;
            Word         address = 0;



            ListApple3Spaces (rig.target);

            Assert::IsTrue   (Resolve (rig, "bank2:3000", space, address, error));
            Assert::AreEqual (std::string ("BANK2"), space);
            Assert::AreEqual ((Word) 0x3000, address);

            Assert::IsTrue   (Resolve (rig, "SYSTEM:A000", space, address, error));
            Assert::AreEqual (std::string ("SYSTEM"), space);
            Assert::AreEqual ((Word) 0xA000, address);

            Assert::IsTrue   (Resolve (rig, "ROM:F000", space, address, error));
            Assert::AreEqual (std::string ("ROM"), space);
            Assert::AreEqual ((Word) 0xF000, address);

            Assert::IsTrue   (Resolve (rig, "3000", space, address, error));
            Assert::IsTrue   (space.empty(), L"no space is the current view");
        }


        TEST_METHOD (GoTo_OutsideTheSpaceIsAnError)
        {
            Rig          rig;
            std::string  space;
            std::string  error;
            Word         address = 0;



            ListApple3Spaces (rig.target);

            Assert::IsFalse  (Resolve (rig, "BANK2:A000", space, address, error));
            Assert::AreEqual (std::string ("BANK2 covers $2000-$9FFF."), error);

            Assert::IsFalse  (Resolve (rig, "BANK5:3000", space, address, error));
            Assert::AreEqual (std::string ("This machine doesn't have BANK5 memory."), error);
        }


        TEST_METHOD (GoTo_AppleIIHasNoBanks)
        {
            Rig          rig;
            std::string  space;
            std::string  error;
            Word         address = 0;



            Assert::IsFalse  (Resolve (rig, "BANK2:3000", space, address, error));
            Assert::AreEqual (std::string ("This machine doesn't have BANK2 memory."), error);
            Assert::IsTrue   (Resolve (rig, "3000", space, address, error));
            Assert::AreEqual ((Word) 0x3000, address);
        }


        TEST_METHOD (GoTo_TakesTheSlashOnlyInTheModesThatWriteIt)
        {
            Rig          rig;
            std::string  space;
            std::string  error;
            Word         address = 0;



            ListApple3Spaces (rig.target);

            Assert::IsFalse (Resolve (rig, "BANK2/3000", space, address, error), L"the Casso mode writes a colon");

            rig.RunOk ("MODE MONITOR");
            Assert::IsTrue   (Resolve (rig, "BANK2/3000", space, address, error));
            Assert::AreEqual (std::string ("BANK2"), space);
            Assert::IsTrue   (Resolve (rig, "BANK2:3000", space, address, error), L"a colon works in every mode");
        }


        TEST_METHOD (Window_ReadsItsSpace)
        {
            Rig                   rig;
            MemoryWindowViews     views;
            DebuggerViewSnapshot  snapshot;



            ListApple3Spaces (rig.target);
            views.OpenMemoryWindow     (2, 0x3000);
            views.SetMemoryWindowSpace (2, "BANK2");
            views.BuildMemoryPanes     (rig.session, snapshot);

            Assert::AreEqual (std::string ("BANK2"), GetWindow (snapshot, 2).space);
            Assert::IsTrue   (GetWindow (snapshot, 1).space.empty(), L"the first window reads the current view");
            Assert::AreEqual ((size_t) 2, rig.target.spaceSelections.size());
            Assert::AreEqual (std::string ("BANK2"), rig.target.spaceSelections[0]);
            Assert::IsTrue   (rig.target.spaceSelections[1].empty(), L"and the target goes back to the current view");
        }


        TEST_METHOD (Window_ClosedForgetsItsSpace)
        {
            MemoryWindowViews  views;



            views.OpenMemoryWindow     (3, 0x3000);
            views.SetMemoryWindowSpace (3, "SYSTEM");
            views.CloseMemoryWindow    (3);

            Assert::IsTrue (views.GetMemoryWindowSpace (3).empty());
        }


        TEST_METHOD (Window_SpaceTheMachineLacksReadsTheCurrentView)
        {
            Rig                   rig;
            MemoryWindowViews     views;
            DebuggerViewSnapshot  snapshot;



            views.OpenMemoryWindow     (2, 0x3000);
            views.SetMemoryWindowSpace (2, "BANK2");
            views.BuildMemoryPanes     (rig.session, snapshot);

            Assert::IsTrue (GetWindow (snapshot, 2).space.empty());
        }
    };
}
