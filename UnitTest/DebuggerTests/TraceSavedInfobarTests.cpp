#include "Pch.h"

#include "Ui/Debugger/TraceSavedInfobar.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSavedInfobarTests
//
//  The infobar raised after a trace is saved: its text, its buttons' clicks
//  and their place in the tab order, against a bare panel and focus manager.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (TraceSavedInfobarTests)
    {
    public:
        //  The panel, the infobar in it, and a focus manager over the panel.
        struct Rig
        {
            DxuiPanel          panel;
            int                changes = 0;
            std::wstring       opened;
            std::wstring       shown;
            TraceSavedInfobar  bar     { panel, [this] { changes++; },
                                         [this] (const std::wstring & path) { opened = path; },
                                         [this] (const std::wstring & path) { shown  = path; } };
            DxuiFocusManager   focus;

            Rig()
            {
                focus.SetRowEpsilonDip (32.0f);
                focus.Attach (&panel);
            }

            void  Place()
            {
                DxuiDpiScaler  scaler;



                scaler.SetDpi (96);
                bar.Place (RECT { 0, 0, 1000, 600 }, scaler);
                focus.Rebuild();
            }
        };



        TEST_METHOD (TheTextHasTheFileNameWithoutFolders)
        {
            Assert::AreEqual (std::wstring (L"Saved the trace to trace 2026-12-21 001310.txt."),
                              TraceSavedInfobar::GetText (L"C:\\Users\\me\\Documents\\Casso\\trace 2026-12-21 001310.txt"));
        }



        TEST_METHOD (TheInfobarIsDownUntilAFileIsSaved)
        {
            Rig  rig;



            Assert::IsFalse (rig.bar.IsShown());

            rig.bar.Show (L"C:\\Traces\\one.txt");
            Assert::IsTrue (rig.bar.IsShown());
        }



        TEST_METHOD (OpenOpensTheFileAndTakesTheInfobarDown)
        {
            Rig  rig;



            rig.bar.Show (L"C:\\Traces\\one.txt");
            rig.bar.GetOpenButton()->Click();

            Assert::AreEqual (std::wstring (L"C:\\Traces\\one.txt"), rig.opened);
            Assert::IsTrue   (rig.shown.empty());
            Assert::IsFalse  (rig.bar.IsShown());
            Assert::AreEqual (1, rig.changes);
        }



        TEST_METHOD (ShowInFolderShowsTheFileAndTakesTheInfobarDown)
        {
            Rig  rig;



            rig.bar.Show (L"C:\\Traces\\one.txt");
            rig.bar.GetFolderButton()->Click();

            Assert::AreEqual (std::wstring (L"C:\\Traces\\one.txt"), rig.shown);
            Assert::IsTrue   (rig.opened.empty());
            Assert::IsFalse  (rig.bar.IsShown());
        }



        TEST_METHOD (CloseTakesTheInfobarDownAndOpensNothing)
        {
            Rig  rig;



            rig.bar.Show (L"C:\\Traces\\one.txt");
            rig.bar.GetCloseButton()->Click();

            Assert::IsFalse (rig.bar.IsShown());
            Assert::IsTrue  (rig.opened.empty() && rig.shown.empty());
            Assert::AreEqual (1, rig.changes);
        }



        TEST_METHOD (TabVisitsOpenShowInFolderThenClose_OnlyWhileTheInfobarIsUp)
        {
            Rig  rig;



            rig.Place();
            Assert::AreEqual ((size_t) 0, rig.focus.GetTabOrderCount(), L"a down infobar has no stops");

            rig.bar.Show (L"C:\\Traces\\one.txt");
            rig.Place();

            Assert::AreEqual ((size_t) 3, rig.focus.GetTabOrderCount());
            Assert::AreEqual (static_cast<void *> (rig.bar.GetOpenButton()),   static_cast<void *> (rig.focus.GetTabOrderAt (0)));
            Assert::AreEqual (static_cast<void *> (rig.bar.GetFolderButton()), static_cast<void *> (rig.focus.GetTabOrderAt (1)));
            Assert::AreEqual (static_cast<void *> (rig.bar.GetCloseButton()),  static_cast<void *> (rig.focus.GetTabOrderAt (2)));
        }
    };
}
