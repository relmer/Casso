#include "Pch.h"

#include "DebuggerTests/ClassicDebuggerLayout.h"

#include "../Dxui/MockDxuiPainter.h"
#include "Ui/Debugger/BreakpointActions.h"
#include "../Dxui/MockDxuiTextRenderer.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/CodeMargins.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerTextColors.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Ui/Debugger/DebuggerWindow.h"
#include "Ui/Debugger/DisassemblyCells.h"
#include "Ui/Debugger/GutterGlyph.h"
#include "Debugger/Source/SourcePathList.h"
#include "Core/TextEncoding.h"
#include "Ui/Debugger/OperandResultTip.h"
#include "Ui/Debugger/RunActions.h"
#include "Ui/Debugger/Panes/OperandTipController.h"
#include "Ui/Debugger/Panes/SourceDocumentPanes.h"
#include "Ui/Debugger/Panes/SourcePane.h"
#include "Ui/Debugger/SourceLineText.h"
#include "Ui/Debugger/SourceRows.h"
#include "Ui/Debugger/SourceRowStyle.h"
#include "Ui/Debugger/WatchActions.h"

#include "CppUnitTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace SourceDocumentInputTests
{
    //  main.a65: a comment on line 1, LDA #$41 at $0300 on line 2 and RTS at
    //  $0302 on line 3.
    static constexpr const char * s_kpszMainSource = "; main\n        lda #$41\n        rts\n";



    ////////////////////////////////////////////////////////////////////////////////
    //
    //  SourceHost
    //
    //  A host that finds main.a65, and the echo of every action the window
    //  runs, added to echoes.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class SourceHost : public NullDebuggerWindowHost
    {
    public:
        std::string  GetDebuggerLayout() override { return ClassicDebuggerLayout::MakeText(); }

    public:
        void  RunDebuggerAction (const DebuggerAction & action) override { echoes.push_back (action.echo); }

        SourceLookup  FindDebuggerSource (const DebugSourceFile & record, const std::wstring &, const std::string &) override
        {
            SourceLookup  lookup;



            if (missing.contains (record.name))
            {
                return lookup;
            }

            lookup.match = SourceMatch::Exact;
            lookup.path  = L"C:\\Work\\main.a65";
            lookup.text  = s_kpszMainSource;
            return lookup;
        }

        std::string  GetDebuggerWindowState (const std::string & name) override { return (name == "columns") ? columns : std::string(); }

        std::vector<std::string>  echoes;
        std::string               columns;
        std::set<std::string>     missing;      // the files that aren't found
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  SourceWindow
    //
    //  The debugger window with its controls built and no HWND.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class SourceWindow : public DebuggerWindow
    {
    public:
        SourceWindow (const CassoTheme & theme, IDebuggerWindowHost & host)
        {
            DxuiDpiScaler  scaler;



            m_look.SetTheme (&theme);
            m_host  = &host;

            scaler.SetDpi (96);
            OnCreate();
            Layout (RECT { 0, 0, 1400, 900 }, scaler);
        }

        using DebuggerWindow::TakeSnapshot;
        using DebuggerWindow::Layout;
        using DebuggerWindow::GetSourceGroup;
        using DebuggerWindow::GetSourceCursor;
        using DebuggerWindow::OnMouse;
        using DebuggerWindow::OnKey;
        using DebuggerWindow::FocusControl;
        using DebuggerWindow::GetFocused;
        using DebuggerWindow::GetCursorForPoint;
        using DebuggerWindow::GetCodeList;
        using DebuggerWindow::GetOperandTips;
        using DebuggerWindow::OperandTipCell;
        using DebuggerWindow::OperandTipScreen;
        using DebuggerWindow::OnMappedCommand;
        using DebuggerWindow::ShowMessageBox;

        int  ShowMessageBox (HWND, const std::wstring & text, const wchar_t *, UINT, const std::vector<DxuiMessageBoxButton> &, int) override
        {
            asked.push_back (text);
            return IDCANCEL;
        }

        std::vector<std::wstring>  asked;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  SourceDocumentInputTests
    //
    //  A source document takes the mouse and the keys as a disassembly view
    //  does: its glyph margin sets and clears breakpoints, its menu has the
    //  same breakpoint rows, and a click focuses a line the keys then move.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (SourceDocumentInputTests)
    {
    public:
        static constexpr int  kBreakpointId = 7;
        static constexpr int  kCellPx       = 16;
        static constexpr int  kPadPx        = 6;
        static constexpr int  kTextX        = 300;
        static constexpr int  kMenuX        = 150;
        static constexpr int  kViewWidthPx  = 1000;

        //  The mock renderer measures every character this wide, and LDA's
        //  code starts this many characters into its line.
        static constexpr int  kGlyphPx      = 7;
        static constexpr int  kCodeChar     = 8;


        //  Stopped at line 2 of main.a65, with a breakpoint on line 3.
        static std::shared_ptr<DebuggerViewSnapshot>  MakeSnapshot (bool isDisabled = false)
        {
            auto             snapshot = std::make_shared<DebuggerViewSnapshot>();
            DebugSourceFile  file;



            file.id   = 0;
            file.name = "main.a65";

            snapshot->isPaused                = true;
            snapshot->codeOpen[0]             = true;
            snapshot->source                  = DebuggerViewSnapshot::SourceState();
            snapshot->source->debugFilePath   = L"C:\\Work\\main.dbg";
            snapshot->source->programKey      = "key";
            snapshot->source->fileId          = 0;
            snapshot->source->line            = 2;
            snapshot->source->breakpointLines = { { 0, 3, kBreakpointId } };
            snapshot->source->lineAddresses   = std::make_shared<const std::map<std::pair<int, int>, Word>> (
                                                    std::map<std::pair<int, int>, Word> { { { 0, 2 }, 0x0300 }, { { 0, 3 }, 0x0302 } });
            snapshot->source->files.push_back (file);

            snapshot->breakpoints.push_back ({ kBreakpointId, 0x0302, "BP", !isDisabled });
            return snapshot;
        }


        static std::shared_ptr<DxuiIconImage>  MakeIcon (uint32_t argb)
        {
            auto  icon = std::make_shared<DxuiIconImage>();



            icon->width  = 1;
            icon->height = 1;
            icon->bgraPremul.assign (1, argb);
            return icon;
        }


        //  The middle of a row's line, whose rows are a line each.
        static int  GetRowY (int row)
        {
            return kPadPx + row * kCellPx + kCellPx / 2;
        }


        //  A point on the glyph margin, left of the text.
        static int  GetGutterX()
        {
            return CodeMargins::kGlyphDip / 2;
        }


        //  A source pane over a view and a banner, configured as its
        //  document configures it, with every action it runs echoed.
        struct PaneRig
        {
            DxuiTextView                    view;
            DxuiInfoBar                     banner;
            std::vector<std::string>        echoes;
            std::shared_ptr<DxuiIconImage>  enabled  = MakeIcon (0xFFFF0000u);
            std::shared_ptr<DxuiIconImage>  disabled = MakeIcon (0xFF800000u);
            std::shared_ptr<DxuiIconImage>  hover    = MakeIcon (0xFF808080u);
            SourcePane                      pane;

            PaneRig() :
                pane (&view, &banner,
                      [] (const DebugSourceFile &, const std::wstring &, const std::string &)
                      {
                          SourceLookup  lookup;

                          lookup.match = SourceMatch::Exact;
                          lookup.text  = s_kpszMainSource;
                          return lookup;
                      },
                      [this] (const DebuggerActionBuilder & build) { echoes.push_back (build (CommandMode::AppleWin).echo); })
            {
                DxuiDpiScaler   scaler;
                SourceRowStyle  style;



                scaler.SetDpi (96);
                style.enabledIcon  = enabled;
                style.disabledIcon = disabled;
                style.hoverIcon    = hover;

                pane.Configure   (nullptr);
                pane.SetStyle    (style);
                pane.SetFile     (0);
                view.SetCellSize (8, kCellPx);
                view.Layout      (RECT { 0, 0, 600, 400 }, scaler);
                pane.Apply       (*MakeSnapshot());
            }
        };


        //  The pointer over a line with code in the glyph margin draws the
        //  gray breakpoint there; over a line with no code, on the next line
        //  with code; over the text, none.
        TEST_METHOD (TheGlyphMarginDrawsTheGrayBreakpointOnALineWithCode)
        {
            PaneRig  rig;



            Assert::IsTrue  (rig.pane.SetGutterHover (POINT { GetGutterX(), GetRowY (1) }), L"over LDA's line");
            Assert::IsTrue  (rig.view.GetRows()[1].icon == rig.hover, L"the gray breakpoint");
            Assert::IsTrue  (rig.view.GetRows()[2].icon == rig.enabled, L"the RTS's breakpoint as it is");

            Assert::IsFalse (rig.pane.SetGutterHover (POINT { GetGutterX(), GetRowY (0) }), L"over the comment: LDA's line, as before");
            Assert::IsTrue  (rig.view.GetRows()[1].icon == rig.hover, L"the gray breakpoint on the next line with code");
            Assert::IsTrue  (rig.view.GetRows()[0].icon == nullptr);

            Assert::IsTrue  (rig.pane.SetGutterHover (POINT { kTextX, GetRowY (1) }), L"over the text");
            Assert::IsTrue  (rig.view.GetRows()[1].icon == nullptr, L"no gray breakpoint");
        }


        //  A press on the glyph margin sets a breakpoint on a line with code,
        //  clears the one there, and on a line with no code, sets one on the
        //  next line with code. A press on the text isn't the margin's.
        TEST_METHOD (APressOnTheGlyphMarginSetsOrClearsTheBreakpoint)
        {
            PaneRig  rig;



            Assert::IsTrue   (rig.pane.ClickGutter (POINT { GetGutterX(), GetRowY (1) }));
            Assert::AreEqual ((size_t) 1, rig.echoes.size());
            Assert::AreEqual (BreakpointActions::GetSourceBreakpoint ("main.a65", 2, CommandMode::AppleWin).echo, rig.echoes.back(), L"set on LDA's line");

            Assert::IsTrue   (rig.pane.ClickGutter (POINT { GetGutterX(), GetRowY (2) }));
            Assert::AreEqual (BreakpointActions::GetClearBreakpoint (kBreakpointId, CommandMode::AppleWin).echo, rig.echoes.back(), L"cleared on RTS's line");

            Assert::IsTrue   (rig.pane.ClickGutter (POINT { GetGutterX(), GetRowY (0) }), L"the press is the margin's");
            Assert::AreEqual ((size_t) 3, rig.echoes.size());
            Assert::AreEqual (BreakpointActions::GetSourceBreakpoint ("main.a65", 2, CommandMode::AppleWin).echo, rig.echoes.back(), L"the comment's goes on LDA's line");

            Assert::IsFalse  (rig.pane.ClickGutter (POINT { kTextX, GetRowY (1) }), L"a press on the text");
            Assert::AreEqual ((size_t) 3, rig.echoes.size());
        }


        static std::vector<std::wstring>  GetLabels (const PaneMenuItems & items)
        {
            std::vector<std::wstring>  labels;



            for (const auto & [label, action] : items)
            {
                if (!label.empty())
                {
                    labels.push_back (label);
                }
            }

            return labels;
        }


        static std::wstring  JoinLabels (const PaneMenuItems & items)
        {
            std::wstring  joined;



            for (const auto & [label, action] : items)
            {
                joined += label + L"|";
            }

            return joined;
        }


        static void  Run (const PaneMenuItems & items, const std::wstring & label)
        {
            auto  found = std::ranges::find_if (items, [&label] (const auto & item) { return item.first == label; });



            Assert::IsTrue (found != items.end() && (bool) found->second, label.c_str());
            found->second();
        }


        //  The comment line ahead of LDA has no code, so its menu goes to and
        //  bookmarks LDA's address, the next line with code.
        TEST_METHOD (ALineWithNoCodeUsesTheNextLineWithCode)
        {
            CassoTheme             theme    = CassoTheme::MakeSkeuomorphic();
            SourceHost             host;
            SourceWindow           window   (theme, host);
            DxuiDpiScaler          scaler;
            SourceDocumentPane   * document = nullptr;
            RECT                   bounds   = {};
            PaneMenuItems          items;
            auto                   snapshot = MakeSnapshot();



            scaler.SetDpi (96);
            window.TakeSnapshot (snapshot);
            window.GetSourceGroup().Activate (0);
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

            document = &window.GetSourceGroup().GetDocument (0);
            document->GetView()->SetCellSize (8, kCellPx);
            bounds = document->GetView()->GetBounds();
            document->ApplyDocument (*snapshot, 0, 0, L"main.a65");

            document->AddContentMenuItems (POINT { bounds.left + kMenuX, bounds.top + GetRowY (0) }, items);
            Assert::IsTrue (GetLabels (items) == std::vector<std::wstring> { L"Go to disassembly", L"Add bookmark" }, JoinLabels (items).c_str());

            Run (items, L"Add bookmark");
            Assert::AreEqual (WatchActions::GetAddBookmark (0x0300, snapshot->mode).echo, host.echoes.back());
        }


        //  A debug file the user loads while the machine runs opens its
        //  document and brings it to the front, without waiting for a stop.
        TEST_METHOD (ALoadedDebugFileOpensItsDocumentWhileRunning)
        {
            CassoTheme    theme    = CassoTheme::MakeSkeuomorphic();
            SourceHost    host;
            SourceWindow  window   (theme, host);
            auto          snapshot = MakeSnapshot();



            snapshot->isPaused = false;

            window.GetSourceGroup().ShowNextLoad();
            window.TakeSnapshot (snapshot);

            Assert::IsTrue (window.GetSourceGroup().IsOpen (0), L"the document opens");
            Assert::IsTrue (window.GetSourceGroup().GetDocument (0).IsShown(), L"in front of its group");
        }


        //  main.a65 and a second file, second.a65, with the PC in neither.
        static std::shared_ptr<DebuggerViewSnapshot>  MakeTwoFileSnapshot()
        {
            auto             snapshot = MakeSnapshot();
            DebugSourceFile  second;



            second.id   = 1;
            second.name = "second.a65";
            snapshot->source->files.push_back (second);
            snapshot->source->fileId = -1;
            snapshot->source->line   = 0;
            return snapshot;
        }


        TEST_METHOD (ALoadPassesAFileThatIsntFound)
        {
            CassoTheme    theme  = CassoTheme::MakeSkeuomorphic();
            SourceHost    host;
            SourceWindow  window (theme, host);



            host.missing = { "main.a65" };
            window.GetSourceGroup().ShowNextLoad();
            window.TakeSnapshot (MakeTwoFileSnapshot());

            Assert::IsTrue   (window.GetSourceGroup().IsOpen (0), L"the file that is found opens");
            Assert::IsFalse  (window.GetSourceGroup().IsOpen (1), L"and no other");
            Assert::AreEqual (1, window.GetSourceGroup().GetDocument (0).GetModel().GetFileId());
            Assert::IsTrue   (window.asked.empty());
        }


        TEST_METHOD (ALoadWithNoFileFoundOpensNothing)
        {
            CassoTheme    theme  = CassoTheme::MakeSkeuomorphic();
            SourceHost    host;
            SourceWindow  window (theme, host);



            host.missing = { "main.a65", "second.a65" };
            window.GetSourceGroup().ShowNextLoad();
            window.TakeSnapshot (MakeTwoFileSnapshot());

            Assert::IsFalse (window.GetSourceGroup().IsOpen (0));
            Assert::IsTrue  (window.asked.empty(), L"a load opens no message box");
        }


        TEST_METHOD (AStopInAFileThatIsntFoundOpensNothing)
        {
            CassoTheme    theme  = CassoTheme::MakeSkeuomorphic();
            SourceHost    host;
            SourceWindow  window (theme, host);



            host.missing = { "main.a65" };
            window.TakeSnapshot (MakeSnapshot());

            Assert::IsFalse (window.GetSourceGroup().IsOpen (0));
            Assert::IsTrue  (window.asked.empty(), L"a stop opens no message box");

            window.GetSourceGroup().ShowLine (0, 2);
            Assert::IsFalse (window.GetSourceGroup().IsOpen (0), L"nor does a disassembly row's line open it");
        }


        //  Going to a source that isn't found is reported, with no tab.
        TEST_METHOD (GoingToAFileThatIsntFoundIsReported)
        {
            CassoTheme    theme  = CassoTheme::MakeSkeuomorphic();
            SourceHost    host;
            SourceWindow  window (theme, host);



            host.missing = { "main.a65" };
            window.TakeSnapshot (MakeSnapshot());
            window.GetSourceGroup().Open (0, 2, true);

            Assert::IsFalse  (window.GetSourceGroup().IsOpen (0));
            Assert::AreEqual ((size_t) 1, window.asked.size());
            Assert::IsTrue   (window.asked[0].starts_with (L"main.a65 was not found."));

            Assert::IsFalse  (window.GetSourceGroup().ShowPc (false));
            Assert::AreEqual ((size_t) 1, window.asked.size(), L"not reported while stepping by instruction");
            Assert::IsFalse  (window.GetSourceGroup().ShowPc());
            Assert::AreEqual ((size_t) 2, window.asked.size());

            host.missing.clear();
            window.GetSourceGroup().Open (0, 2, true);
            Assert::IsTrue   (window.GetSourceGroup().IsOpen (0), L"found now, so it opens");
        }


        //  A C program that loads while the window is open opens its source at
        //  `main`, since the PC is in startup code with no line.
        TEST_METHOD (ALoadedCProgramOpensItsSourceAtMainWhenThePcHasNoLine)
        {
            CassoTheme                       theme    = CassoTheme::MakeSkeuomorphic();
            SourceHost                       host;
            SourceWindow                     window   (theme, host);
            auto                             before   = std::make_shared<DebuggerViewSnapshot>();
            auto                             snapshot = MakeSnapshot();
            std::shared_ptr<CDebugInfo>      info     = std::make_shared<CDebugInfo>();
            CFunction                        main;



            main.name = "main";
            main.file = 0;
            main.line = 2;
            info->functions.push_back (main);

            snapshot->source->fileId = -1;
            snapshot->source->line   = 0;
            snapshot->cInfo          = info;

            window.TakeSnapshot (before);
            Assert::IsFalse (window.GetSourceGroup().IsOpen (0), L"no program, no document");

            window.TakeSnapshot (snapshot);

            Assert::IsTrue (window.GetSourceGroup().IsOpen (0), L"the program's source opens");
            Assert::IsTrue (window.GetSourceGroup().GetDocument (0).IsShown(), L"in front of its group");
        }


        //  A program the window opens with is not a load, so the tabs the
        //  layout put in front stay there.
        TEST_METHOD (AProgramLoadedBeforeTheWindowOpenedIsNotShownAsALoad)
        {
            CassoTheme                       theme    = CassoTheme::MakeSkeuomorphic();
            SourceHost                       host;
            SourceWindow                     window   (theme, host);
            auto                             snapshot = MakeSnapshot();
            std::shared_ptr<CDebugInfo>      info     = std::make_shared<CDebugInfo>();



            snapshot->source->fileId = -1;
            snapshot->source->line   = 0;
            snapshot->cInfo          = info;

            window.TakeSnapshot (snapshot);

            Assert::IsFalse (window.GetSourceGroup().IsOpen (0), L"the first snapshot opens nothing");
        }


        //  The document's menu over a line has its breakpoint rows: Set
        //  breakpoint on a line with code and none, Disable breakpoint or
        //  Enable breakpoint then Remove breakpoint on a line with one, and
        //  no breakpoint rows on a line with no code.
        TEST_METHOD (TheDocumentsMenuHasTheLinesBreakpointRows)
        {
            CassoTheme             theme    = CassoTheme::MakeSkeuomorphic();
            SourceHost             host;
            SourceWindow           window   (theme, host);
            DxuiDpiScaler          scaler;
            SourceDocumentPane   * document = nullptr;
            DxuiTextView         * view     = nullptr;
            RECT                   bounds   = {};
            PaneMenuItems          items;
            auto                   snapshot = MakeSnapshot();



            scaler.SetDpi (96);
            window.TakeSnapshot (snapshot);
            window.GetSourceGroup().Activate (0);
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

            document = &window.GetSourceGroup().GetDocument (0);
            view     = document->GetView();
            Assert::IsTrue (document->IsShown(), L"the PC's file opens");
            Assert::IsTrue (view->IsVisible(), L"in front of its group");

            view->SetCellSize (8, kCellPx);
            bounds = view->GetBounds();
            document->ApplyDocument (*snapshot, 0, 0, L"main.a65");

            document->AddContentMenuItems (POINT { bounds.left + kMenuX, bounds.top + GetRowY (1) }, items);
            Assert::IsTrue (GetLabels (items) == std::vector<std::wstring> { L"Go to disassembly", L"Add bookmark", L"Set breakpoint" }, (L"LDA's line has no breakpoint: " + JoinLabels (items)).c_str());
            Run (items, L"Set breakpoint");
            Assert::AreEqual (BreakpointActions::GetSourceBreakpoint ("main.a65", 2, snapshot->mode).echo, host.echoes.back());

            items.clear();
            document->AddContentMenuItems (POINT { bounds.left + kMenuX, bounds.top + GetRowY (2) }, items);
            Assert::IsTrue (GetLabels (items) == std::vector<std::wstring> { L"Go to disassembly", L"Add bookmark", L"Disable breakpoint", L"Remove breakpoint" }, L"RTS's line has one");
            Run (items, L"Disable breakpoint");
            Assert::AreEqual (BreakpointActions::GetEnableBreakpoint (kBreakpointId, false, snapshot->mode).echo, host.echoes.back());
            Run (items, L"Remove breakpoint");
            Assert::AreEqual (BreakpointActions::GetClearBreakpoint (kBreakpointId, snapshot->mode).echo, host.echoes.back());

            snapshot = MakeSnapshot (true);
            window.TakeSnapshot (snapshot);
            document->ApplyDocument (*snapshot, 0, 0, L"main.a65");

            items.clear();
            document->AddContentMenuItems (POINT { bounds.left + kMenuX, bounds.top + GetRowY (2) }, items);
            Assert::IsTrue (GetLabels (items) == std::vector<std::wstring> { L"Go to disassembly", L"Add bookmark", L"Enable breakpoint", L"Remove breakpoint" }, L"a disabled one");

            items.clear();
            document->AddContentMenuItems (POINT { bounds.left + kMenuX, bounds.top + GetRowY (0) }, items);
            Assert::IsTrue (GetLabels (items) == std::vector<std::wstring> { L"Go to disassembly", L"Add bookmark" }, L"the comment has no breakpoint rows");
        }


        //  The window with main.a65's document in front, its rows a cell
        //  high, and the document's view.
        static DxuiTextView *  OpenDocument (SourceWindow & window, const std::shared_ptr<DebuggerViewSnapshot> & snapshot)
        {
            DxuiDpiScaler          scaler;
            SourceDocumentPane   * document = nullptr;



            scaler.SetDpi (96);
            window.TakeSnapshot (snapshot);
            window.GetSourceGroup().Activate (0);
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

            document = &window.GetSourceGroup().GetDocument (0);
            Assert::IsTrue (document->GetView()->IsVisible(), L"the document is in front of its group");

            document->GetView()->SetCellSize (8, kCellPx);
            return document->GetView();
        }


        static void  Press (SourceWindow & window, POINT at)
        {
            DxuiMouseEvent  ev;



            ev.button      = DxuiMouseButton::Left;
            ev.positionDip = at;

            for (DxuiMouseEventKind kind : { DxuiMouseEventKind::Down, DxuiMouseEventKind::Up })
            {
                ev.kind = kind;
                (void) window.OnMouse (ev);
            }
        }


        static void  Key (SourceWindow & window, WPARAM vk, bool ctrl)
        {
            (void) window.OnKey (DxuiKeyEvent { DxuiKeyEventKind::Down, vk, false, false, ctrl, false });
        }


        //  A click on a document's line focuses it, as a click selects a
        //  disassembly row, and the keys move it, Ctrl with Home and End
        //  included.
        TEST_METHOD (AClickFocusesALineTheKeysThenMove)
        {
            CassoTheme       theme  = CassoTheme::MakeSkeuomorphic();
            SourceHost       host;
            SourceWindow     window (theme, host);
            DxuiTextView   * view   = OpenDocument (window, MakeSnapshot());
            RECT             bounds = view->GetBounds();



            Press (window, POINT { bounds.left + kMenuX, bounds.top + GetRowY (1) });
            Assert::IsTrue   (window.GetFocused() == view, L"the document has the focus");
            Assert::AreEqual (1, view->GetFocusRow(), L"LDA's line");

            Key (window, VK_DOWN, false);
            Assert::AreEqual (2, view->GetFocusRow());

            Key (window, VK_HOME, true);
            Assert::AreEqual (0, view->GetFocusRow(), L"Ctrl+Home");

            Key (window, VK_END, true);
            Assert::AreEqual (2, view->GetFocusRow(), L"Ctrl+End");
        }


        //  F9 in a focused document sets or clears the breakpoint on the line
        //  the keyboard is on, not the PC's, and does nothing on a line with no
        //  code. Ctrl+F10 runs to that line's address.
        TEST_METHOD (F9SetsTheBreakpointOnTheFocusedLine)
        {
            CassoTheme       theme  = CassoTheme::MakeSkeuomorphic();
            SourceHost       host;
            SourceWindow     window (theme, host);
            DxuiTextView   * view   = OpenDocument (window, MakeSnapshot());
            RECT             bounds = view->GetBounds();



            Press (window, POINT { bounds.left + kMenuX, bounds.top + GetRowY (1) });
            Assert::IsTrue   (window.GetFocused() == view, L"the document has the focus");
            host.echoes.clear();

            (void) window.OnMappedCommand ((int) DebuggerKeySchemes::Action::ToggleBreakpoint);
            Assert::AreEqual ((size_t) 1, host.echoes.size());
            Assert::AreEqual (BreakpointActions::GetSourceBreakpoint ("main.a65", 2, CommandMode::AppleWin).echo, host.echoes.back(), L"set on LDA's line");

            Key (window, VK_DOWN, false);
            (void) window.OnMappedCommand ((int) DebuggerKeySchemes::Action::ToggleBreakpoint);
            Assert::AreEqual (BreakpointActions::GetClearBreakpoint (kBreakpointId, CommandMode::AppleWin).echo, host.echoes.back(), L"cleared on RTS's line");

            Key (window, VK_HOME, true);
            (void) window.OnMappedCommand ((int) DebuggerKeySchemes::Action::ToggleBreakpoint);
            Assert::AreEqual ((size_t) 3, host.echoes.size());
            Assert::AreEqual (BreakpointActions::GetSourceBreakpoint ("main.a65", 2, CommandMode::AppleWin).echo, host.echoes.back(), L"a comment's goes on LDA's line, the next with code");

            Key (window, VK_DOWN, false);
            (void) window.OnMappedCommand ((int) DebuggerKeySchemes::Action::RunToCursor);
            Assert::AreEqual ((size_t) 4, host.echoes.size());
            Assert::AreEqual (RunActions::GetRunToCursor (0x0300).echo, host.echoes.back(), L"run to LDA's line");
        }


        //  With the focus out of every code view, F9 acts on the code view
        //  focused last.
        TEST_METHOD (F9WithTheFocusElsewhereActsOnTheLastCodeView)
        {
            CassoTheme       theme  = CassoTheme::MakeSkeuomorphic();
            SourceHost       host;
            SourceWindow     window (theme, host);
            DxuiTextView   * view   = OpenDocument (window, MakeSnapshot());
            RECT             bounds = view->GetBounds();
            std::string      clear  = BreakpointActions::GetClearBreakpoint (kBreakpointId, CommandMode::AppleWin).echo;



            Press (window, POINT { bounds.left + kMenuX, bounds.top + GetRowY (2) });
            window.FocusControl (nullptr);
            host.echoes.clear();

            (void) window.OnMappedCommand ((int) DebuggerKeySchemes::Action::ToggleBreakpoint);
            Assert::AreEqual ((size_t) 1, host.echoes.size());
            Assert::AreEqual (clear, host.echoes.back(), L"cleared on RTS's line, in the document");

            window.FocusControl (window.GetCodeList (0));
            Key (window, VK_DOWN, false);
            window.FocusControl (nullptr);
            (void) window.OnMappedCommand ((int) DebuggerKeySchemes::Action::ToggleBreakpoint);
            Assert::IsTrue (host.echoes.size() == 1 || host.echoes.back() != clear, L"the disassembly, focused since");
        }


        //  Line numbers are on by default. With line numbers off the
        //  number cells are blank, and the cursor reports the line number.
        TEST_METHOD (TheLineNumbersButtonHidesTheNumbers)
        {
            CassoTheme       theme  = CassoTheme::MakeSkeuomorphic();
            SourceHost       host;
            SourceWindow     window (theme, host);
            DxuiTextView   * view   = OpenDocument (window, MakeSnapshot());
            RECT             bounds = view->GetBounds();
            RECT             button = {};



            Assert::IsFalse (view->GetRows()[1].cells[(size_t) SourceRows::kNumberCell].empty());
            Assert::IsTrue  (window.GetSourceGroup().GetDocument (0).GetBar()->TryGetEntryRect (SourceDocumentPane::kLineNumbersEntry, button));

            Press (window, POINT { (button.left + button.right) / 2, (button.top + button.bottom) / 2 });
            Assert::IsTrue  (view->GetRows()[1].cells[(size_t) SourceRows::kNumberCell].empty(), L"the number cell is blank");

            Press (window, POINT { bounds.left + kMenuX, bounds.top + GetRowY (1) });
            Assert::AreEqual (2, window.GetSourceCursor()->first, L"the cursor is on line 2");
        }


        //  The status bar has the focused line's number and the caret's
        //  column, and is empty before a line is focused.
        TEST_METHOD (TheStatusBarShowsTheCursorsLineAndColumn)
        {
            CassoTheme       theme  = CassoTheme::MakeSkeuomorphic();
            SourceHost       host;
            SourceWindow     window (theme, host);
            DxuiTextView   * view   = OpenDocument (window, MakeSnapshot());
            RECT             bounds = view->GetBounds();



            Assert::IsFalse  (window.GetSourceCursor().has_value(), L"no line focused");

            Press (window, POINT { bounds.left + kMenuX, bounds.top + GetRowY (1) });
            Assert::IsTrue   (window.GetSourceCursor().has_value());
            Assert::IsTrue   (window.GetSourceCursor()->second > 1, L"the column of the press");

            Key (window, VK_DOWN, false);
            Assert::IsTrue   (window.GetSourceCursor()->first > 1, L"the next line's number");
            Assert::IsTrue   (window.GetSourceCursor()->second > 1, L"the caret moves to the next line, in the same column");

            Key (window, VK_END, true);
            Key (window, VK_HOME, true);
            Assert::AreEqual (1, window.GetSourceCursor()->second, L"column 1 on a line the caret is not on");
        }


        //  The pointer is an arrow over a document's glyph margin and over the
        //  lanes left of its text where the branch arrow runs, and the I-beam
        //  over the text.
        TEST_METHOD (TheDocumentsPointerIsAnArrowOffItsText)
        {
            CassoTheme       theme  = CassoTheme::MakeSkeuomorphic();
            SourceHost       host;
            SourceWindow     window (theme, host);
            DxuiTextView   * view   = OpenDocument (window, MakeSnapshot());
            RECT             bounds = view->GetBounds();
            float            text   = 0.0f;
            int              y      = bounds.top + GetRowY (1);



            Assert::IsTrue (view->GetCellLeftPx (1, SourceRows::kTextCell, text));

            Assert::IsTrue (window.GetCursorForPoint (POINT { bounds.left + GetGutterX(), y }) == IDC_ARROW, L"the glyph margin");
            Assert::IsTrue (window.GetCursorForPoint (POINT { (LONG) text - 2, y }) == IDC_ARROW, L"the lanes left of the text");
            Assert::IsTrue (window.GetCursorForPoint (POINT { (LONG) text + 20, y }) == IDC_IBEAM, L"the text");
        }


        //  The same in a disassembly view: an arrow over the glyph margin and
        //  over the lanes left of the mnemonics, which overlap the label
        //  column's cells; and Ctrl+Page Down and Ctrl+Page Up select the
        //  bottom and top row in view, as in a document.
        TEST_METHOD (TheDisassemblysPointerAndPageKeysMatchADocuments)
        {
            CassoTheme                      theme    = CassoTheme::MakeSkeuomorphic();
            SourceHost                      host;
            SourceWindow                    window   (theme, host);
            auto                            snapshot = std::make_shared<DebuggerViewSnapshot>();
            DebuggerViewSnapshot::CodeLine  line;
            DxuiListView                  * list     = nullptr;
            MockDxuiPainter                 painter;
            MockDxuiTextRenderer            text;
            RECT                            bounds   = {};
            RECT                            cell     = {};
            int                             y        = 0;



            for (Word address = 0x0300; address < 0x0306; address += 2)
            {
                line.address     = address;
                line.bytes       = "A9 41";
                line.label       = "START";
                line.instruction = "LDA #$41";
                snapshot->codeViews[0].push_back (line);
            }

            snapshot->isPaused    = true;
            snapshot->codeOpen[0] = true;
            snapshot->code        = snapshot->codeViews[0];

            window.TakeSnapshot (snapshot);

            list   = window.GetCodeList (0);
            bounds = list->GetBounds();
            list->Paint (painter, text, theme);
            Assert::IsTrue (list->IsVisible() && list->GetCellTextRectPx (1, DisassemblyCells::kInstructionColumn, cell), L"the view is in front");

            y = bounds.top + (cell.top + cell.bottom) / 2;

            Assert::IsTrue (window.GetCursorForPoint (POINT { bounds.left + GetGutterX(), y }) == IDC_ARROW, L"the glyph margin");
            Assert::IsTrue (window.GetCursorForPoint (POINT { bounds.left + cell.left - 6, y }) == IDC_ARROW, L"the lanes, over the label's cell");
            Assert::IsTrue (window.GetCursorForPoint (POINT { bounds.left + cell.left + 2, y }) == IDC_IBEAM, L"the mnemonic");

            window.FocusControl (list);
            list->SetSelectedRow (1);

            Key (window, VK_NEXT, true);
            Assert::AreEqual (2, list->GetSelectedRow(), L"Ctrl+Page Down: the bottom row");

            Key (window, VK_PRIOR, true);
            Assert::AreEqual (0, list->GetSelectedRow(), L"Ctrl+Page Up: the top row");
        }


        //  A source line's operand and result that the view cuts off at its
        //  right edge are laid over their cell whole, as a disassembly row's
        //  are: the tip's text starts where the cell's does. A short one that
        //  fits has no tip.
        TEST_METHOD (ACutOffSourceOperandHasTheTipOverIt)
        {
            CassoTheme                         theme    = CassoTheme::MakeSkeuomorphic();
            SourceHost                         host;
            SourceWindow                       window   (theme, host);
            MockDxuiTextRenderer              text;
            DxuiDpiScaler                     scaler;
            auto                              snapshot   = MakeSnapshot();
            std::string                       operand;
            DxuiTextView                    * view       = nullptr;
            RECT                              cell       = {};
            float                             numberLeft = 0.0f;
            OperandResultTip::Layout          layout;
            SourceWindow::OperandTipCell      tipCell;
            SourceWindow::OperandTipScreen    screen;



            for (int i = 0; i < 40; i++)
            {
                operand += "A=00 X=01 ";
            }

            snapshot->source->lineOperands = std::make_shared<const DebuggerViewSnapshot::LineOperands> (
                                                 DebuggerViewSnapshot::LineOperands { { { 0, 2 }, { operand, "A=41" } }, { { 0, 3 }, { "S=FD", "" } } });

            scaler.SetDpi (96);
            screen.workAreas.push_back (RECT { 0, 0, 4000, 3000 });
            view = OpenDocument (window, snapshot);
            window.GetOperandTips().SetDeviceForTest (&text, screen);

            //  The default layout makes the document too narrow for a short
            //  operand to fit, so the view is widened. The long operand is cut
            //  off at any width here.
            view->Layout (RECT { view->GetBounds().left, view->GetBounds().top, view->GetBounds().left + kViewWidthPx, view->GetBounds().bottom }, scaler);

            Assert::IsTrue   (view->GetCellRectPx (1, SourceRows::kAnnotationCell, cell), L"LDA's operand is in view");
            Assert::IsTrue   (window.GetOperandTips().TryGet (POINT { cell.left + 1, (cell.top + cell.bottom) / 2 }, scaler, text, screen, layout, tipCell),
                              L"the view cuts the long operand off");
            Assert::AreEqual (2, layout.lineCount, L"the operand on one line and the result on the next");
            Assert::AreEqual (TextEncoding::NarrowToWide (operand.substr (0, operand.size() - 1)), layout.runs[0].text);
            Assert::AreEqual ((float) cell.left, layout.runs[0].leftPx, L"the tip's text starts at the cell's");
            Assert::IsTrue   (view->GetCellLeftPx (1, SourceRows::kNumberCell, numberLeft));
            Assert::AreEqual ((LONG) numberLeft, layout.rect.left, L"the line below from the line's number");

            Assert::IsTrue   (view->GetCellRectPx (2, SourceRows::kAnnotationCell, cell));
            Assert::IsFalse  (window.GetOperandTips().TryGet (POINT { cell.left + 1, (cell.top + cell.bottom) / 2 }, scaler, text, screen, layout, tipCell),
                              L"a short operand fits");
        }


        //  The tip over a source line is in the selection color over the view's
        //  background, on the focused line and any other alike.
        TEST_METHOD (ASourceLinesTipIsInTheSelectionColor)
        {
            constexpr uint32_t                 kHover   = 0x40FFFFFF;

            CassoTheme                         theme    = CassoTheme::MakeSkeuomorphic();
            SourceHost                         host;
            SourceWindow                       window   (theme, host);
            MockDxuiTextRenderer               text;
            DxuiDpiScaler                      scaler;
            auto                               snapshot = MakeSnapshot();
            std::string                        operand;
            DxuiTextView                     * view     = nullptr;
            RECT                               cell     = {};
            POINT                              at       = {};
            OperandResultTip::Layout           layout;
            SourceWindow::OperandTipCell       tipCell;
            SourceWindow::OperandTipScreen     screen;



            for (int i = 0; i < 40; i++)
            {
                operand += "A=00 X=01 ";
            }

            snapshot->source->lineOperands = std::make_shared<const DebuggerViewSnapshot::LineOperands> (
                                                 DebuggerViewSnapshot::LineOperands { { { 0, 2 }, { operand, "A=41" } } });

            theme.contentHover = kHover;

            scaler.SetDpi (96);
            screen.workAreas.push_back (RECT { 0, 0, 4000, 3000 });
            view = OpenDocument (window, snapshot);
            window.GetOperandTips().SetDeviceForTest (&text, screen);

            Assert::IsTrue      (view->GetCellRectPx (1, SourceRows::kAnnotationCell, cell));
            Assert::AreNotEqual (theme.ContentSelection(), theme.ContentHover());

            at = POINT { cell.left + 1, (cell.top + cell.bottom) / 2 };

            window.FocusControl (view);
            view->SetFocusRow (1);

            Assert::IsTrue   (window.GetFocused() == view, L"the document has the focus");
            Assert::IsTrue   (window.GetOperandTips().TryGet (at, scaler, text, screen, layout, tipCell));
            Assert::AreEqual (DxuiColor::Composite (theme.ContentSelection(), theme.TextViewBackground()), layout.fill, L"the focused line's tip");

            view->SetFocusRow (2);

            Assert::IsTrue   (window.GetOperandTips().TryGet (at, scaler, text, screen, layout, tipCell));
            Assert::AreEqual (DxuiColor::Composite (theme.ContentSelection(), theme.TextViewBackground()), layout.fill, L"another line's tip");
        }


        //  The operand's symbol is the first symbol past the mnemonic: not the
        //  label, though the label is the same symbol, and not a word in the
        //  comment.
        TEST_METHOD (OnlyTheOperandsSymbolIsTheOperandSymbol)
        {
            std::vector<SymbolInfo>  symbols (1);
            std::wstring             line    = L"loop    bne loop ; back to loop";
            int                      codeAt  = SourceLineText::FindCodeStart (line);



            symbols[0].name    = "loop";
            symbols[0].address = 0x0300;

            Assert::IsFalse (SourceLineText::IsOperandSymbolAt (line, codeAt, 1,                                  symbols), L"the label");
            Assert::IsTrue  (SourceLineText::IsOperandSymbolAt (line, codeAt, (int) line.find (L"loop", codeAt) + 1, symbols), L"the operand");
            Assert::IsFalse (SourceLineText::IsOperandSymbolAt (line, codeAt, (int) line.rfind (L"loop") + 1,       symbols), L"the comment");
            Assert::IsFalse (SourceLineText::IsOperandSymbolAt (line, codeAt, codeAt + 1,                         symbols), L"the mnemonic");
        }


        //  A source line with no comment whose operand starts past the view's
        //  right edge has the operand on the line's row, where the view
        //  would draw it, and the result below it from the same left, with
        //  the pointer anywhere on the line. The view highlights the line
        //  while the tip is up.
        TEST_METHOD (ASourceOperandPastTheViewsEdgeExtendsItsLine)
        {
            constexpr int                      kStepPx  = 50;
            constexpr int                      kLeastPx = 200;

            CassoTheme                         theme    = CassoTheme::MakeSkeuomorphic();
            SourceHost                         host;
            SourceWindow                       window   (theme, host);
            MockDxuiTextRenderer              text;
            DxuiDpiScaler                     scaler;
            auto                              snapshot   = MakeSnapshot();
            DxuiTextView                    * view       = nullptr;
            RECT                              cell       = {};
            float                             numberLeft = 0.0f;
            bool                              isPast     = false;
            DxuiMouseEvent                    move;
            SourceWindow::OperandTipScreen    screen;



            snapshot->source->lineOperands = std::make_shared<const DebuggerViewSnapshot::LineOperands> (
                                                 DebuggerViewSnapshot::LineOperands { { { 0, 2 }, { "A=00 X=01", "A=41" } } });

            scaler.SetDpi (96);
            screen.workAreas.push_back (RECT { 0, 0, 4000, 3000 });
            view = OpenDocument (window, snapshot);
            window.GetOperandTips().SetDeviceForTest (&text, screen);

            for (int width = 1400; width > kLeastPx && !isPast; width -= kStepPx)
            {
                window.Layout (RECT { 0, 0, width, 900 }, scaler);
                isPast = view->IsVisible() && view->GetCellRectPx (1, SourceRows::kAnnotationCell, cell) && cell.left >= view->GetTextAreaRightPx();
            }

            Assert::IsTrue (isPast, L"a narrower window puts LDA's operand past the view's edge");

            move.kind        = DxuiMouseEventKind::Move;
            Assert::IsTrue   (view->GetCellLeftPx (1, SourceRows::kNumberCell, numberLeft));
            move.positionDip = POINT { (LONG) numberLeft + 1, (cell.top + cell.bottom) / 2 };
            (void) window.OnMouse (move);

            Assert::IsTrue   (window.GetOperandTips().HasTip(), L"no tip after a move onto the line's start");
            Assert::AreEqual (2, window.GetOperandTips().GetLayout().lineCount, L"the operand on the line, the result below");
            Assert::AreEqual (std::wstring (L"A=00 X=01"),    window.GetOperandTips().GetLayout().runs[0].text);
            Assert::AreEqual (0,                              window.GetOperandTips().GetLayout().runs[0].line);
            Assert::AreEqual (std::wstring (L"Result: A=41"), window.GetOperandTips().GetLayout().runs[1].text);
            Assert::AreEqual (1,                              window.GetOperandTips().GetLayout().runs[1].line);
            Assert::AreEqual (cell.top, window.GetOperandTips().GetLayout().rect.top, L"from the line's own row");
            Assert::AreEqual ((LONG) numberLeft, window.GetOperandTips().GetLayout().rect.left, L"from the line's number");
            Assert::AreEqual (window.GetOperandTips().GetLayout().runs[0].leftPx, window.GetOperandTips().GetLayout().runs[1].leftPx,
                              L"the result under the operand");
            Assert::AreEqual (1, view->GetHighlightRow(), L"the view highlights the line under the tip");

            window.GetOperandTips().Hide();
            Assert::AreEqual (-1, view->GetHighlightRow(), L"the highlight goes with the tip");
        }


        //  The source window's rule: the source line itself, its comment and
        //  all, is the tip's first line, run on past the view, and the
        //  operand and then the result go below it, under the code. A line
        //  with no operand whose comment the view cuts off has the tip too.
        TEST_METHOD (ACutOffSourceLineKeepsItsCommentOnItsOwnLine)
        {
            CassoTheme                         theme    = CassoTheme::MakeSkeuomorphic();
            SourceHost                         host;
            SourceWindow                       window   (theme, host);
            MockDxuiTextRenderer               text;
            DxuiDpiScaler                      scaler;
            auto                               snapshot = MakeSnapshot();
            std::wstring                       comment  = L"; " + std::wstring (300, L'c');
            std::vector<DxuiTextView::Row>     rows;
            DxuiTextView                     * view     = nullptr;
            RECT                               cell     = {};
            float                              codeLeft = 0.0f;
            OperandResultTip::Layout           layout;
            SourceWindow::OperandTipCell       tipCell;
            SourceWindow::OperandTipScreen     screen;



            snapshot->source->lineOperands = std::make_shared<const DebuggerViewSnapshot::LineOperands> (
                                                 DebuggerViewSnapshot::LineOperands { { { 0, 2 }, { "A=00 X=01", "A=41" } } });

            scaler.SetDpi (96);
            screen.workAreas.push_back (RECT { 0, 0, 4000, 3000 });
            view = OpenDocument (window, snapshot);
            window.GetOperandTips().SetDeviceForTest (&text, screen);

            //  LDA's line with a comment longer than the view, then a line of
            //  comment alone, as long.
            rows = view->GetRows();
            rows[1].cells[(size_t) SourceRows::kTextCell] += L" " + comment;
            rows[0].cells[(size_t) SourceRows::kTextCell]  = comment;
            view->UpdateRows (std::move (rows));

            Assert::IsTrue   (view->GetCellRectPx (1, SourceRows::kTextCell, cell));
            Assert::IsTrue   (window.GetOperandTips().TryGet (POINT { cell.left + 1, (cell.top + cell.bottom) / 2 }, scaler, text, screen, layout, tipCell),
                              L"the view cuts the line off");
            Assert::AreEqual (3, layout.lineCount);
            Assert::AreEqual (view->GetRows()[1].cells[(size_t) SourceRows::kTextCell], layout.runs[0].text, L"the line, comment and all, on the tip's first line");
            Assert::AreEqual (0, layout.runs[0].line);
            Assert::AreEqual (std::wstring (L"A=00 X=01"),    layout.runs[1].text);
            Assert::AreEqual (std::wstring (L"Result: A=41"), layout.runs[2].text);
            Assert::IsTrue   (view->GetCellLeftPx (1, SourceRows::kTextCell, codeLeft));
            Assert::AreEqual (codeLeft + (float) (kCodeChar * kGlyphPx), layout.runs[1].leftPx, L"the operand under the code");

            Assert::IsTrue   (view->GetCellRectPx (0, SourceRows::kTextCell, cell));
            Assert::IsTrue   (window.GetOperandTips().TryGet (POINT { cell.left + 1, (cell.top + cell.bottom) / 2 }, scaler, text, screen, layout, tipCell),
                              L"a comment line the view cuts off has no tip");
            Assert::AreEqual (1, layout.lineCount);
            Assert::AreEqual (comment, layout.runs[0].text);
        }


        //  A source line's operand and result are in the colors the
        //  disassembly uses for an instruction's: the operand in the operand
        //  color, not the view's text color, and the result in the result
        //  color.
        TEST_METHOD (ASourceOperandIsInTheDisassemblysColors)
        {
            CassoTheme                       theme    = CassoTheme::MakeSkeuomorphic();
            SourceHost                       host;
            SourceWindow                     window   (theme, host);
            auto                             snapshot = MakeSnapshot();
            DebuggerTextColors::Set          colors   = DebuggerTextColors::MakeFor (theme);
            DisassemblyOptions               options;
            DebuggerViewSnapshot::CodeLine   lda;
            std::vector<DxuiListView::Cell>  cells (DisassemblyCells::kColumnCount);
            DxuiTextView  * view      = nullptr;
            int             resultAt  = 0;
            bool            isOperand = false;
            bool            isResult  = false;



            snapshot->source->lineOperands = std::make_shared<const DebuggerViewSnapshot::LineOperands> (
                                                 DebuggerViewSnapshot::LineOperands { { { 0, 2 }, { "A=00 X=01", "A=41" } } });

            view = OpenDocument (window, snapshot);

            lda.instruction               = "LDA #$41";
            lda.annotationParts.registers = "A=00 X=01";
            lda.effect                    = "A=41";
            (void) DisassemblyCells::FillCodeRow (cells, lda, options, colors);

            Assert::AreEqual (cells[DisassemblyCells::kOperandColumn].text, view->GetRows()[1].cells[(size_t) SourceRows::kAnnotationCell],
                              L"the same text as the disassembly's");

            resultAt = std::get<0> (cells[DisassemblyCells::kOperandColumn].colorRanges.front());

            for (const DxuiTextView::Span & span : view->GetRows()[1].spans)
            {
                isOperand = isOperand || (span.cell == SourceRows::kAnnotationCell && span.start == 0 &&
                                          span.argb == cells[DisassemblyCells::kOperandColumn].argb);
                isResult  = isResult  || (span.cell == SourceRows::kAnnotationCell && span.start == resultAt &&
                                          span.argb == std::get<2> (cells[DisassemblyCells::kOperandColumn].colorRanges.front()));
            }

            Assert::IsTrue (isOperand, L"the operand in the disassembly's operand color");
            Assert::IsTrue (isResult,  L"the result in the disassembly's result color");
        }


        //  A source line's tip follows the disassembly's rules: the result on
        //  the line below, from the operand's left, and the tip run on past
        //  the view to the end of the wider part, in the operand's color.
        TEST_METHOD (ASourceOperandsTipFollowsTheDisassemblysRules)
        {
            CassoTheme                         theme    = CassoTheme::MakeSkeuomorphic();
            SourceHost                         host;
            SourceWindow                       window   (theme, host);
            MockDxuiTextRenderer               text;
            MockDxuiPainter                    painter;
            DxuiDpiScaler                      scaler;
            auto                               snapshot = MakeSnapshot();
            std::string                        operand;
            DxuiTextView                     * view     = nullptr;
            RECT                               cell     = {};
            std::vector<float>                 lefts;
            OperandResultTip::Layout           layout;
            SourceWindow::OperandTipCell       tipCell;
            SourceWindow::OperandTipScreen     screen;



            for (int i = 0; i < 40; i++)
            {
                operand += "A=00 X=01 ";
            }

            snapshot->source->lineOperands = std::make_shared<const DebuggerViewSnapshot::LineOperands> (
                                                 DebuggerViewSnapshot::LineOperands { { { 0, 2 }, { operand, "A=41" } } });

            scaler.SetDpi (96);
            screen.workAreas.push_back (RECT { 0, 0, 4000, 3000 });
            view = OpenDocument (window, snapshot);
            window.GetOperandTips().SetDeviceForTest (&text, screen);

            Assert::IsTrue   (view->GetCellRectPx (1, SourceRows::kAnnotationCell, cell));
            Assert::IsTrue   (window.GetOperandTips().TryGet (POINT { cell.left + 1, (cell.top + cell.bottom) / 2 }, scaler, text, screen, layout, tipCell));

            Assert::AreEqual (2, layout.lineCount);
            Assert::AreEqual (std::wstring (L"Result: A=41"), layout.runs[1].text);
            Assert::AreEqual (layout.runs[0].leftPx, layout.runs[1].leftPx, L"the result from the operand's left");
            Assert::IsTrue   (layout.firstLeft  < cell.left,                      L"from the cell's padding");
            Assert::IsTrue   (layout.rect.right > view->GetTextAreaRightPx(),     L"run on past the view");
            Assert::AreEqual (DxuiColor::ComputeInkForContrast (DebuggerTextColors::MakeFor (theme).annotation, layout.fill, DebuggerTextColors::s_kMinTextContrast),
                              layout.runs[0].colors[0], L"the operand in the operand color");

            OperandResultTip::Paint (layout, painter, text);

            for (const RecordedTextCall & call : text.Calls())
            {
                if (call.kind == RecordedTextKind::DrawString)
                {
                    lefts.push_back (call.x);
                }
            }

            Assert::AreEqual ((size_t) 2, lefts.size());
            Assert::AreEqual (lefts[0], lefts[1], L"the result starts where the operand does");
        }


        //  The PC's line has the arrow beside where a breakpoint's dot goes,
        //  two squares of the glyph margin as in a disassembly view, not past
        //  them.
        TEST_METHOD (ThePcsArrowIsBesideTheDot)
        {
            CassoTheme       theme  = CassoTheme::MakeSkeuomorphic();
            SourceHost       host;
            SourceWindow     window (theme, host);
            DxuiTextView   * view   = OpenDocument (window, MakeSnapshot());



            Assert::IsNotNull (view->GetRows()[1].icon.get(), L"the PC's line");
            Assert::AreEqual  (2 * GutterGlyph::kSizePx, view->GetRows()[1].icon->width, L"the dot's square, then the arrow's");
            Assert::AreEqual  (2 * GutterGlyph::kSizePx, view->GetRows()[2].icon->width + GutterGlyph::kSizePx, L"a breakpoint's dot alone");
        }


        //  Widths a project saved for a disassembly view's glyph margin, heat
        //  strip and operand column are not applied, so the margins match a
        //  source document's and the last column fills the pane; a saved
        //  width for another column is.
        TEST_METHOD (SavedWidthsLeaveTheMarginsAndTheLastColumnAlone)
        {
            CassoTheme       theme = CassoTheme::MakeSkeuomorphic();
            SourceHost       host;
            DxuiListView   * list  = nullptr;



            host.columns = SourcePathList::WideToUtf8 (DebuggerLayout::GetCodePaneId (0)) + "=40,50,0,80,90,0,300;";

            SourceWindow  window (theme, host);

            list = window.GetCodeList (0);
            Assert::AreEqual (80, list->GetColumnOverrideWidthPx (DisassemblyCells::kBytesColumn), L"the bytes' saved width");
            Assert::AreEqual (-1, list->GetColumnOverrideWidthPx (DisassemblyCells::kGutterColumn), L"the glyph margin's is not applied");
            Assert::AreEqual (-1, list->GetColumnOverrideWidthPx (DisassemblyCells::kHeatColumn), L"nor the heat strip's");
            Assert::AreEqual (-1, list->GetColumnOverrideWidthPx (DisassemblyCells::kOperandColumn), L"nor the operand column's");
        }
    };
}