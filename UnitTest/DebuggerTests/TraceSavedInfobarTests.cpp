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
            int                changes  = 0;
            int                canceled = 0;
            std::wstring       opened;
            std::wstring       shown;
            TraceSavedInfobar  bar     { panel, [this] { changes++; },
                                         [this] (const std::wstring & path) { opened = path; },
                                         [this] (const std::wstring & path) { shown  = path; },
                                         [this] { canceled++; } };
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



        TEST_METHOD (TheProgressTextHasTheFileNameAndPercentage)
        {
            Assert::AreEqual (std::wstring (L"Saving the trace to one.txt: 42%"), TraceSavedInfobar::GetProgressText (L"C:\\Traces\\one.txt", 42));
        }



        //  While the save runs, Cancel is the only button, and it opens nothing.
        TEST_METHOD (ASaveInProgressHasCancelAlone)
        {
            Rig  rig;



            rig.bar.ShowProgress (L"C:\\Traces\\one.txt", 10);
            rig.Place();

            Assert::IsTrue   (rig.bar.IsShown() && rig.bar.IsSaving());
            Assert::AreEqual ((size_t) 1, rig.focus.GetTabOrderCount());
            Assert::AreEqual (static_cast<void *> (rig.bar.GetCancelButton()), static_cast<void *> (rig.focus.GetTabOrderAt (0)));

            rig.bar.GetCancelButton()->Click();

            Assert::AreEqual (1, rig.canceled);
            Assert::IsTrue   (rig.opened.empty() && rig.shown.empty());
        }



        TEST_METHOD (TheSavedFileReplacesTheProgress)
        {
            Rig  rig;



            rig.bar.ShowProgress (L"C:\\Traces\\one.txt", 99);
            rig.bar.Show         (L"C:\\Traces\\one.txt");
            rig.Place();

            Assert::IsFalse  (rig.bar.IsSaving());
            Assert::AreEqual ((size_t) 3, rig.focus.GetTabOrderCount());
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
