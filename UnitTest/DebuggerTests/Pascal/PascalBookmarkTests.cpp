#include "Pch.h"

#include "Debugger/Handlers/WatchHandlers.h"
#include "DebuggerTests/Pascal/PCodeText.h"
#include "DebuggerTests/Pascal/PascalPaneRig.h"
#include "Ui/Debugger/PascalSourcePlaces.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  PascalBookmarkTests
    //
    //  Bookmarks on lines of Pascal and on p-code instructions.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (PascalBookmarkTests)
    {
    public:

        using Action = DebuggerKeySchemes::Action;

        struct Rig : PascalSessionRig
        {
            WatchHandlers                      watches;
            std::unique_ptr<PascalPaneWindow>  window  = std::make_unique<PascalPaneWindow>();

            Rig() : PascalSessionRig (MakeProgram())
            {
                session.AddHandler (&watches);
                InsertDisk (MakeProgram());
                window->OnCreate();
                Show();
            }

            static BuiltSegment MakeProgram()
            {
                BuiltSegment  segment;



                segment.name       = "LOOPS";
                segment.procedures = { PCodeText::Make ("SLDC 5; SRO 3; SLDO 3; SRO 4; SLDO 4; CLP 2; RBP 0", 0, 2, 2),
                                       PCodeText::Make ("SLDL 1; STL 2; SLDL 2; SRO 5; RNP 0", 1, 1, 1) };
                return segment;
            }

            std::shared_ptr<DebuggerViewSnapshot> Show()
            {
                std::shared_ptr<DebuggerViewSnapshot>  snapshot = window->MakeSnapshot (session);



                window->Show (snapshot);
                return snapshot;
            }

            std::shared_ptr<DebuggerViewSnapshot> Press (Action action)
            {
                Assert::IsTrue (window->OnMappedCommand ((int) action));
                (void) window->RunActions (session);
                return Show();
            }

            SourcePane & GetSource()
            {
                return window->GetSourceGroup().GetDocument (0).GetModel();
            }

            void FocusLine (int line)
            {
                window->GetSourceGroup().Open (GetSource().GetFileId(), line, true);
                GetSource().GetView()->SetFocusRow (line - 1);
                window->FocusPaneForTest (window->GetSourceGroup().GetDocument (0).GetId());
            }
        };

        TEST_METHOD (An_instruction_and_its_line_have_the_same_bookmark)
        {
            Rig                                    rig;
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = rig.Show();
            int                                    line     = snapshot->source->line;



            rig.window->FocusPaneForTest (DebuggerLayout::kPCode);
            rig.window->GetPCode()->GetLists().front()->SetSelectedRow (rig.window->GetPCode()->GetMarkedRow());
            snapshot = rig.Press (Action::ToggleBookmark);
            Assert::AreEqual ((size_t) 1, snapshot->bookmarks.size());

            //  The line that the instruction starts has the bookmark, so the key
            //  removes it there.
            rig.FocusLine (line);
            snapshot = rig.Press (Action::ToggleBookmark);
            Assert::IsTrue (snapshot->bookmarks.empty());
        }

        TEST_METHOD (Going_to_a_bookmark_opens_its_line)
        {
            Rig                                    rig;
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = rig.Show();
            int                                    line     = snapshot->source->line;



            rig.FocusLine (line);
            snapshot = rig.Press (Action::ToggleBookmark);
            Assert::AreEqual ((size_t) 1, snapshot->bookmarks.size());

            //  The window has no paint, so the line waits to be the top one.
            rig.FocusLine (1);
            Assert::AreEqual (1, rig.GetSource().GetTopSourceLine());
            Assert::IsTrue   (rig.window->OnMappedCommand ((int) Action::NextBookmark));
            Assert::AreEqual (line, rig.GetSource().GetTopSourceLine());
            Assert::IsTrue   (rig.window->GetFocused() == rig.GetSource().GetView());
        }

        TEST_METHOD (A_bookmark_outside_the_program_has_no_line)
        {
            Rig                                    rig;
            std::shared_ptr<DebuggerViewSnapshot>  snapshot;



            rig.RunOk ("BM 300");
            snapshot = rig.Show();
            Assert::AreEqual ((size_t) 1, snapshot->bookmarks.size());
            Assert::IsTrue   (PascalSourcePlaces::FindLinesAt (*snapshot, DebugAddress::MakeInSpace (snapshot->bookmarks.front().space, 0x300)).empty());
        }
    };
}
