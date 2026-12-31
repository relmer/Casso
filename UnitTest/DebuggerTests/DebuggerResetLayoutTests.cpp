#include "Pch.h"

#include "CaptureTests/FakeHostDialogs.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerWindow.h"
#include "resource.h"

#include "CppUnitTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerResetLayoutTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  ResetHost
    //
    //  A host that keeps the lines, actions and emulator commands the window
    //  sent it.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class ResetHost : public IDebuggerWindowHost
    {
    public:
        void  RunDebuggerCommand      (const std::string &)                      override {}
        void  PauseDebugger           ()                                         override {}
        void  SetDebuggerCodeLines    (int, int)                                 override {}
        void  SetDebuggerCodeAddress  (std::optional<Word>, int)                 override {}
        void  SetDebuggerCodeTop      (Word, int)                                override {}
        void  SetDebuggerFollowView   (int)                                      override {}
        void  CloseDebuggerCodeView   (int)                                      override {}
        void  SetDebuggerTraceTop     (std::optional<uint64_t>)                  override {}
        void  GoToDebuggerMemory      (int, const std::string &)                 override {}
        void  ScrollDebuggerCode      (int, int)                                 override {}
        void  OnDebuggerWindowClosed  ()                                         override {}
        void  SetDebuggerKeyScheme    (const std::string &)                      override {}
        void  SetDebuggerLayout       (const std::string &)                      override {}
        void  SetDebuggerOpenViews    (const std::string &)                      override {}
        void  SetDebuggerPlacement    (const RECT &)                             override {}
        void  SetDebuggerMemoryWindow (int, std::optional<Word>)                 override {}

        void  RunDebuggerCommandInMode (const std::string & line, CommandMode mode) override
        {
            inModeLines.push_back (line);
            inModeModes.push_back (mode);
        }

        void  RunDebuggerAction (const DebuggerAction & action) override
        {
            actions++;
            echoes.push_back (action.echo);
        }

        void  RunEmulatorCommand (int commandId) override { emulatorCommands.push_back (commandId); }

        bool  TakeDebuggerUpdate (std::shared_ptr<const DebuggerViewSnapshot> &, std::vector<std::string> &) override { return false; }
        bool  TryGetDebuggerPlacement (RECT &)                                   override { return false; }

        IHostDialogs &  GetHostDialogs()         noexcept override { return dialogs; }
        std::string     GetDebuggerKeyScheme()            override { return {}; }
        std::string     GetDebuggerLayout()               override { return {}; }
        std::string     GetDebuggerOpenViews()            override { return {}; }

        SourceLookup  FindDebuggerSource         (const DebugSourceFile &, const std::wstring &, const std::string &)                     override { return {}; }
        SourceLookup  MatchDroppedDebuggerSource (const std::vector<DebugSourceFile> &, const std::wstring &, const std::string &, int &) override { return {}; }

        std::vector<std::string>  inModeLines;
        std::vector<CommandMode>  inModeModes;
        std::vector<int>          emulatorCommands;
        std::vector<std::string>  echoes;
        int                       actions = 0;
        FakeHostDialogs           dialogs;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  ResetWindow
    //
    //  The debugger window with its controls built and no HWND.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class ResetWindow : public DebuggerWindow
    {
    public:
        ResetWindow (const CassoTheme & theme, IDebuggerWindowHost & host)
        {
            m_look.SetTheme (&theme);
            m_host  = &host;
        }

        using DebuggerWindow::OnCreate;
        using DebuggerWindow::Layout;
        using DebuggerWindow::ApplyKeyScheme;
        using DebuggerWindow::SetWindowMenus;
        using DebuggerWindow::GetMenuBarItems;
        using DebuggerWindow::GetCommandBar;
        using DebuggerWindow::GetConsolePane;
        using DebuggerWindow::GetPaneOfControl;
        using DebuggerWindow::GetViewMenuPanes;
        using DebuggerWindow::SetSnapshotForTest;
        using DebuggerWindow::TakeSnapshot;
        using DebuggerWindow::kDialectEntry;
        using DebuggerWindow::ClosePane;
        using DebuggerWindow::IsPaneShown;
        using DebuggerWindow::ShowPane;
        using DebuggerWindow::GetPaneOfFocus;
        using DebuggerWindow::GetDockSite;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DebuggerResetLayoutTests
    //
    //  View > Reset window layout puts every pane back, open or closed as a new
    //  window has it.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (DebuggerResetLayoutTests)
    {
    public:

        //  Chooses View > Reset window layout.
        static void  ChooseReset (ResetWindow & window)
        {
            std::shared_ptr<const DxuiCommand>  reset;



            for (const DxuiMenuBarItem & menu : window.GetMenuBarItems())
            {
                for (const DxuiPopupMenuItem & row : menu.submenu)
                {
                    if (row.command != nullptr && row.command->label == L"Reset window layout")
                    {
                        reset = row.command;
                    }
                }
            }

            Assert::IsNotNull (reset.get());
            reset->dispatch();
        }


        TEST_METHOD (ResetWindowLayoutReopensAClosedPane)
        {
            CassoTheme                 theme  = CassoTheme::MakeSkeuomorphic();
            ResetHost                  host;
            ResetWindow                window (theme, host);
            DxuiDpiScaler              scaler;
            const DxuiPopupMenuItem  * reset = nullptr;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

            window.ClosePane (DebuggerLayout::kWatches);
            Assert::IsFalse (window.IsPaneShown (DebuggerLayout::kWatches));

            for (const DxuiMenuBarItem & menu : window.GetMenuBarItems())
            {
                for (const DxuiPopupMenuItem & row : menu.submenu)
                {
                    if (row.command != nullptr && row.command->label == L"Reset window layout")
                    {
                        reset = &row;
                    }
                }
            }

            Assert::IsNotNull (reset);
            reset->command->dispatch();
            Assert::IsTrue (window.IsPaneShown (DebuggerLayout::kWatches));
        }




        TEST_METHOD (ResetWindowLayoutShowsTheConsole)
        {
            CassoTheme                 theme  = CassoTheme::MakeSkeuomorphic();
            ResetHost                  host;
            ResetWindow                window (theme, host);
            DxuiDpiScaler              scaler;
            const DxuiPopupMenuItem  * reset = nullptr;
            std::wstring               text;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

            for (const DxuiMenuBarItem & menu : window.GetMenuBarItems())
            {
                for (const DxuiPopupMenuItem & row : menu.submenu)
                {
                    if (row.command != nullptr && row.command->label == L"Reset window layout")
                    {
                        reset = &row;
                    }
                }
            }

            Assert::IsNotNull (reset);
            reset->command->dispatch();

            text = window.GetDockSite()->GetPaneLayout().ToText();
            Assert::IsTrue (text.find (L"(tabs 0 \"console\"") != std::wstring::npos, text.c_str());
        }


        //  A pane the user opened that is closed in a new window.
        TEST_METHOD (ResetWindowLayoutClosesThePanesThatStartClosed)
        {
            CassoTheme     theme  = CassoTheme::MakeSkeuomorphic();
            ResetHost      host;
            ResetWindow    window (theme, host);
            DxuiDpiScaler  scaler;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

            for (const wchar_t * pane : { DebuggerLayout::kProfiler, DebuggerLayout::kSerialLog, DebuggerLayout::kHeatRanges })
            {
                Assert::IsFalse (window.IsPaneShown (pane), pane);

                window.ShowPane (pane);
                Assert::IsTrue (window.IsPaneShown (pane), pane);
            }

            ChooseReset (window);

            for (const wchar_t * pane : { DebuggerLayout::kProfiler, DebuggerLayout::kSerialLog, DebuggerLayout::kHeatRanges })
            {
                Assert::IsFalse (window.IsPaneShown (pane), pane);
            }
        }


        //  A pane the user opened and then closed isn't opened again.
        TEST_METHOD (ResetWindowLayoutDoesNotReopenAClosedPane)
        {
            CassoTheme     theme  = CassoTheme::MakeSkeuomorphic();
            ResetHost      host;
            ResetWindow    window (theme, host);
            DxuiDpiScaler  scaler;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

            for (const wchar_t * pane : { DebuggerLayout::kProfiler, DebuggerLayout::kBookmarks })
            {
                Assert::IsFalse (window.IsPaneShown (pane), pane);

                window.ShowPane (pane);
                Assert::IsTrue (window.IsPaneShown (pane), pane);
                window.ClosePane (pane);
            }

            ChooseReset (window);

            for (const wchar_t * pane : { DebuggerLayout::kProfiler, DebuggerLayout::kBookmarks })
            {
                Assert::IsFalse (window.IsPaneShown (pane), pane);
            }
        }


        //  The focus goes to the disassembly from a pane the reset closed.
        TEST_METHOD (ResetWindowLayoutMovesTheFocusOffAPaneItCloses)
        {
            CassoTheme     theme  = CassoTheme::MakeSkeuomorphic();
            ResetHost      host;
            ResetWindow    window (theme, host);
            DxuiDpiScaler  scaler;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            window.ShowPane (DebuggerLayout::kSerialLog);
            Assert::AreEqual (std::wstring (DebuggerLayout::kSerialLog), window.GetPaneOfFocus());

            ChooseReset (window);
            Assert::AreEqual (std::wstring (DebuggerLayout::kCode), window.GetPaneOfFocus());
        }


        //  The machine closes a device panel, so the reset sends its command,
        //  and only for a panel that is open.
        TEST_METHOD (ResetWindowLayoutClosesAnOpenDevicePanel)
        {
            CassoTheme                             theme    = CassoTheme::MakeSkeuomorphic();
            ResetHost                              host;
            ResetWindow                            window (theme, host);
            DxuiDpiScaler                          scaler;
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = std::make_shared<DebuggerViewSnapshot>();
            DiagnosticsSnapshot                    speaker;



            speaker.id            = "speaker";
            speaker.device        = "Speaker";
            snapshot->diagnostics = { speaker };
            snapshot->panels      = { { "speaker", "Speaker", true }, { "mmu", "MMU", false } };

            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            window.TakeSnapshot (snapshot);
            host.echoes.clear();

            ChooseReset (window);

            Assert::AreEqual ((size_t) 1, host.echoes.size());
            Assert::IsTrue (host.echoes.front().find ("speaker") != std::string::npos || host.echoes.front().find ("SPEAKER") != std::string::npos,
                            TextEncoding::NarrowToWide (host.echoes.front()).c_str());
        }
    };
}
