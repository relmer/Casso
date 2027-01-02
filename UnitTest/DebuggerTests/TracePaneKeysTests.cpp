#include "Pch.h"

#include "CaptureTests/FakeHostDialogs.h"
#include "ControllerRig.h"
#include "Debugger/TraceLookahead.h"
#include "TestHelpers.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerWindow.h"
#include "Ui/Debugger/Panes/TracePane.h"
#include "Ui/Debugger/Panes/TracePaneController.h"

#include "../Dxui/MockDxuiPainter.h"
#include "../Dxui/MockDxuiTextRenderer.h"
#include "../Dxui/MockDxuiTheme.h"

#include "CppUnitTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TraceKeysHost
    //
    //  Records each line the window runs.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class TraceKeysHost : public IDebuggerWindowHost
    {
    public:
        void  RunDebuggerCommand      (const std::string & line)                 override { lines.push_back (line); }
        void  RunDebuggerAction       (const DebuggerAction & action)            override { lines.push_back (action.echo); }
        void  PauseDebugger           ()                                         override {}
        void  SetDebuggerCodeLines    (int, int)                                 override {}
        void  SetDebuggerCodeAddress  (std::optional<Word>, int)                 override {}
        void  SetDebuggerCodeTop      (Word, int)                                override {}
        void  SetDebuggerFollowView   (int)                                      override {}
        void  CloseDebuggerCodeView   (int)                                      override {}
        void  SetDebuggerMemoryWindow (int, std::optional<Word>)                 override {}
        void  SetDebuggerTraceTop     (std::optional<uint64_t> first)            override { traceTops.push_back (first); }
        void  SetDebuggerTraceSkip    (const TraceSkip & skip)                   override { skips.push_back (skip); }
        void  GoToDebuggerMemory      (int, const std::string &)                 override {}
        void  ScrollDebuggerCode      (int, int)                                 override {}
        void  OnDebuggerWindowClosed  ()                                         override {}
        void  SetDebuggerKeyScheme    (const std::string &)                      override {}
        void  SetDebuggerLayout       (const std::string &)                      override {}
        void  SetDebuggerOpenViews    (const std::string &)                      override {}
        void  SetDebuggerPlacement    (const RECT &)                             override {}

        void  RunDebuggerCommandInMode (const std::string & line, CommandMode) override { lines.push_back (line); }

        bool  TakeDebuggerUpdate (std::shared_ptr<const DebuggerViewSnapshot> &, std::vector<std::string> &) override { return false; }
        bool  TryGetDebuggerPlacement (RECT &)                                   override { return false; }

        IHostDialogs &  GetHostDialogs()         noexcept override { return dialogs; }
        std::string     GetDebuggerKeyScheme()            override { return {}; }
        std::string     GetDebuggerLayout()               override { return {}; }
        std::string     GetDebuggerOpenViews()            override { return {}; }

        SourceLookup  FindDebuggerSource         (const DebugSourceFile &, const std::wstring &, const std::string &)                     override { return {}; }
        SourceLookup  MatchDroppedDebuggerSource (const std::vector<DebugSourceFile> &, const std::wstring &, const std::string &, int &) override { return {}; }

        void  SetDebuggerWindowState (const std::string & name, const std::string & text) override
        {
            if (name == "columns")
            {
                savedColumns = text;
            }

            if (name == "traceColumns")
            {
                traceColumns = text;
            }

            if (name == "traceProcessor")
            {
                traceProcessor = text;
            }
        }

        std::string  GetDebuggerWindowState (const std::string & name) override
        {
            return (name == "traceColumns") ? traceColumns : (name == "traceProcessor") ? traceProcessor : std::string();
        }

        FakeHostDialogs                       dialogs;
        std::vector<std::string>              lines;
        std::string                           savedColumns;
        std::string                           traceColumns;
        std::string                           traceProcessor;
        std::vector<TraceSkip>                skips;
        std::vector<std::optional<uint64_t>>  traceTops;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TraceKeysWindow
    //
    ////////////////////////////////////////////////////////////////////////////////

    class TraceKeysWindow : public DebuggerWindow
    {
    public:
        TraceKeysWindow (const CassoTheme & theme, IDebuggerWindowHost & host)
        {
            m_look.SetTheme (&theme);
            m_host  = &host;
        }

        using DebuggerWindow::OnCreate;
        using DebuggerWindow::Layout;
        using DebuggerWindow::OnKey;
        using DebuggerWindow::GetKeyRouter;
        using DebuggerWindow::FocusControl;
        using DebuggerWindow::TakeSnapshot;
        using DebuggerWindow::GetTracePane;
        using DebuggerWindow::ShowPane;
        using DebuggerWindow::GetFocusManagerForTest;
        using DebuggerWindow::GetPaneOfControl;

        //  The choices as the dialog opens with them, without the dialog: the
        //  path from Browse when isBrowsed, none when isCanceled.
        std::optional<TraceSaveDialog::Fields>  RunTraceSaveDialog (const TraceSaveDialog::Fields & initial, const TraceSaveDialog::Marks &, TraceSaveDialog::BrowseFn browse) override
        {
            TraceSaveDialog::Fields      fields = initial;
            std::optional<std::wstring>  picked;



            saveDialogs++;
            initialPath = initial.path;

            if (isBrowsed && browse)
            {
                picked      = browse (initial.path);
                fields.path = picked.value_or (fields.path);
            }

            return isCanceled ? std::nullopt : std::optional<TraceSaveDialog::Fields> (fields);
        }

        //  The columns chosen, none for Cancel.
        std::optional<TraceColumns>  RunTraceColumnsDialog (const TraceColumns & initial, bool) override
        {
            columnDialogs++;
            initialColumns = initial;
            return chosenColumns;
        }

        int                          columnDialogs = 0;
        TraceColumns                 initialColumns;
        std::optional<TraceColumns>  chosenColumns;

        int           saveDialogs = 0;
        bool          isBrowsed   = false;
        bool          isCanceled  = false;
        std::wstring  initialPath;

        bool  Press (WPARAM vk)
        {
            DxuiKeyEvent  ev = { DxuiKeyEventKind::Down, vk, false, false, false, false };

            return OnKey (ev) || GetKeyRouter().RouteMappedKey (ev);
        }

        std::vector<DxuiLabel *>  GetTraceLabels()
        {
            std::vector<DxuiLabel *>  labels;



            for (size_t i = 0; i < GetChildCount(); i++)
            {
                if (GetPaneOfControl (GetChild (i)) == DebuggerLayout::kTrace)
                {
                    labels.push_back (dynamic_cast<DxuiLabel *> (GetChild (i)));
                }
            }

            return labels;
        }

        //  The keys' line.
        std::wstring  GetTraceLabelText()
        {
            std::wstring  text;



            for (DxuiLabel * label : GetTraceLabels())
            {
                text = (label != nullptr) ? label->GetText() : text;
            }

            return text;
        }

        DxuiListView *  GetTrace()
        {
            for (size_t i = 0; i < GetChildCount(); i++)
            {
                if (GetPaneOfControl (GetChild (i)) == DebuggerLayout::kTrace)
                {
                    if (DxuiListView * list = dynamic_cast<DxuiListView *> (GetChild (i)))
                    {
                        return list;
                    }
                }
            }

            return nullptr;
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TracePaneKeysTests
    //
    //  The trace pane's key line and its keys, the instructions to run next
    //  below its rows, and its save.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (TracePaneKeysTests)
    {
    public:

        static void  Open (TraceKeysWindow & window, DxuiListView *& trace)
        {
            DxuiDpiScaler  scaler;
            auto           snapshot = std::make_shared<DebuggerViewSnapshot>();



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);

            snapshot->isPaused    = true;
            snapshot->trace.isOn  = true;
            snapshot->trace.total = 10;
            snapshot->trace.entries.resize (10);
            window.TakeSnapshot (snapshot);
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);

            trace = window.GetTrace();
            Assert::IsNotNull (trace);
            window.FocusControl (trace);
        }



        TEST_METHOD (GetKeyAction_MapsTheSingleKeys)
        {
            using Key = TracePane::KeyAction;



            Assert::IsTrue (TracePane::GetKeyAction (VK_SPACE,  false, false, false) == Key::StepInto);
            Assert::IsTrue (TracePane::GetKeyAction ('O',       false, false, false) == Key::StepOver);
            Assert::IsTrue (TracePane::GetKeyAction ('R',       false, false, false) == Key::StepOut);
            Assert::IsTrue (TracePane::GetKeyAction (VK_RETURN, false, false, false) == Key::Run);
            Assert::IsTrue (TracePane::GetKeyAction ('T',       false, false, false) == Key::ToggleTrace);
            Assert::IsTrue (TracePane::GetKeyAction ('B',       false, false, false) == Key::ToggleBytes);
            Assert::IsTrue (TracePane::GetKeyAction ('C',       false, false, false) == Key::ChooseColumns);
            Assert::IsTrue (TracePane::GetKeyAction ('K',       false, false, false) == Key::ToggleSkip);
            Assert::IsTrue (TracePane::GetKeyAction ('S',       false, false, false) == Key::Save);
            Assert::IsTrue (TracePane::GetKeyAction ('O',       true,  false, false) == Key::None, L"a chord is left to the window");
            Assert::IsTrue (TracePane::GetKeyAction ('X',       false, false, false) == Key::None);
        }



        TEST_METHOD (KeyHint_IsAPartOfThePane)
        {
            CassoTheme       theme    = CassoTheme::MakeSkeuomorphic();
            TraceKeysHost    host;
            TraceKeysWindow  window   (theme, host);
            DxuiListView   * trace    = nullptr;
            bool             hasHint  = false;



            Open (window, trace);

            for (DxuiLabel * label : window.GetTraceLabels())
            {
                if (label != nullptr)
                {
                    hasHint = label->GetText() == TracePane::GetKeyHint();
                }
            }

            Assert::IsTrue (hasHint, L"the trace pane holds its key line");
        }



        TEST_METHOD (Keys_InTheTracePane_StepRunAndSave)
        {
            CassoTheme       theme    = CassoTheme::MakeSkeuomorphic();
            TraceKeysHost    host;
            TraceKeysWindow  window   (theme, host);
            DxuiListView   * trace    = nullptr;



            Open (window, trace);
            host.dialogs.path = L"C:\\out\\trace.txt";
            window.isBrowsed  = true;

            Assert::IsTrue (window.Press (VK_SPACE));
            Assert::IsTrue (window.Press ('O'));
            Assert::IsTrue (window.Press ('R'));
            Assert::IsTrue (window.Press (VK_RETURN));
            Assert::IsTrue (window.Press ('T'));
            Assert::IsTrue (window.Press ('S'));

            Assert::AreEqual ((size_t) 6, host.lines.size());
            Assert::AreEqual (std::string ("T"),                                  host.lines[0]);
            Assert::AreEqual (std::string ("P"),                                  host.lines[1]);
            Assert::AreEqual (std::string ("RTS"),                                host.lines[2]);
            Assert::AreEqual (std::string ("G"),                                  host.lines[3]);
            Assert::AreEqual (std::string ("HISTORY OFF"),                        host.lines[4]);
            Assert::AreEqual (std::string ("HISTORY SAVE \"C:\\out\\trace.txt\" LAST"), host.lines[5], L"stopped: since the last stop");
            Assert::AreEqual (1, host.dialogs.saves, L"Browse opens the picker");
            Assert::AreEqual (1, window.saveDialogs);
            Assert::IsTrue   (window.initialPath.ends_with (L".txt"), L"a file name to start with");
        }



        TEST_METHOD (SaveKey_BackingOut_SavesNothing)
        {
            CassoTheme       theme    = CassoTheme::MakeSkeuomorphic();
            TraceKeysHost    host;
            TraceKeysWindow  window   (theme, host);
            DxuiListView   * trace    = nullptr;



            Open (window, trace);
            window.isCanceled = true;

            window.Press ('S');

            Assert::AreEqual (0, host.dialogs.saves, L"no picker without Browse");
            Assert::IsTrue   (host.lines.empty());
        }



        TEST_METHOD (BKey_HidesAndShowsTheBytesColumn)
        {
            static constexpr size_t  kBytes = 2;

            CassoTheme       theme    = CassoTheme::MakeSkeuomorphic();
            TraceKeysHost    host;
            TraceKeysWindow  window   (theme, host);
            DxuiListView   * trace    = nullptr;



            Open (window, trace);
            Assert::IsTrue  (trace->IsColumnVisible (kBytes));

            window.Press ('B');
            Assert::IsFalse (trace->IsColumnVisible (kBytes), L"B hides the bytes");
            Assert::IsTrue  (host.traceColumns.starts_with ("CYCLES,CPU,PC,-BYTES,LABEL"), L"and the choice is saved");

            window.Press ('B');
            Assert::IsTrue  (trace->IsColumnVisible (kBytes), L"and shows them again");
        }



        TEST_METHOD (TheDefaultColumnsAreVisible)
        {
            CassoTheme       theme    = CassoTheme::MakeSkeuomorphic();
            TraceKeysHost    host;
            TraceKeysWindow  window   (theme, host);
            DxuiListView   * trace    = nullptr;



            Open (window, trace);

            for (size_t c = 0; c < TraceColumns::kCount; c++)
            {
                Assert::AreEqual (c <= (size_t) TraceColumn::Access, trace->IsColumnVisible (c));
            }
        }



        //  On a machine with a Z80, the rows have the processor, and the two
        //  processors' registers.
        TEST_METHOD (WithAZ80_TheProcessorsColumnIsVisible)
        {
            CassoTheme       theme    = CassoTheme::MakeSkeuomorphic();
            TraceKeysHost    host;
            TraceKeysWindow  window   (theme, host);
            DxuiListView   * trace    = nullptr;
            auto             snapshot = std::make_shared<DebuggerViewSnapshot>();



            Open (window, trace);
            window.Press ('B');

            snapshot->isPaused    = true;
            snapshot->hasZ80      = true;
            snapshot->trace.isOn  = true;
            snapshot->trace.total = 1;
            snapshot->trace.entries.resize (1);

            snapshot->trace.entries[0].processor     = DebugProcessor::Z80;
            snapshot->trace.entries[0].processorName = "Z80";
            snapshot->trace.entries[0].z80.af        = 0x1280;
            snapshot->trace.entries[0].z80.sp        = 0x3456;
            window.TakeSnapshot (snapshot);

            Assert::IsTrue   (trace->IsColumnVisible ((size_t) TraceColumn::Cpu));
            Assert::IsFalse  (trace->IsColumnVisible ((size_t) TraceColumn::Bytes), L"the user's choice");
            Assert::AreEqual ((size_t) TraceColumn::Cpu, trace->GetColumnOrder()[1], L"after the cycles");
            Assert::AreEqual (std::wstring (L"Z80"),  trace->GetCellsOfRow (0)[(size_t) TraceColumn::Cpu].text);
            Assert::AreEqual (std::wstring (L"12"),   trace->GetCellsOfRow (0)[(size_t) TraceColumn::A].text);
            Assert::AreEqual (std::wstring (L"3456"), trace->GetCellsOfRow (0)[(size_t) TraceColumn::Sp].text);
            Assert::AreEqual (std::wstring(),         trace->GetCellsOfRow (0)[(size_t) TraceColumn::X].text);

            snapshot         = std::make_shared<DebuggerViewSnapshot> (*snapshot);
            snapshot->mode   = CommandMode::GSSquared;
            window.TakeSnapshot (snapshot);
            Assert::IsTrue   (trace->IsColumnVisible (TraceRowText::kGsCpuColumn));

            snapshot         = std::make_shared<DebuggerViewSnapshot> (*snapshot);
            snapshot->hasZ80 = false;
            window.TakeSnapshot (snapshot);
            Assert::IsFalse  (trace->IsColumnVisible (TraceRowText::kGsCpuColumn));
        }



        TEST_METHOD (CKey_ChoosesTheColumns)
        {
            CassoTheme       theme    = CassoTheme::MakeSkeuomorphic();
            TraceKeysHost    host;
            TraceKeysWindow  window   (theme, host);
            DxuiListView   * trace    = nullptr;
            TraceColumns     chosen;



            Open (window, trace);

            Assert::IsTrue   (window.Press ('C'));
            Assert::AreEqual (1, window.columnDialogs);
            Assert::IsTrue   (window.initialColumns == TraceColumns());
            Assert::IsTrue   (host.traceColumns.empty(), L"Cancel saves nothing");

            Assert::IsTrue   (TraceColumns::TryParseShown ("INSTR,PC,A", chosen));
            window.chosenColumns = chosen;
            window.Press ('C');

            Assert::IsTrue   (trace->IsColumnVisible  ((size_t) TraceColumn::A));
            Assert::IsFalse  (trace->IsColumnVisible  ((size_t) TraceColumn::Cycles));
            Assert::AreEqual ((size_t) TraceColumn::Instruction, trace->GetColumnOrder()[0]);
            chosen.TakeZ80Places (TraceColumns::GetDefault (true));
            Assert::AreEqual (chosen.FormatAll(), host.traceColumns, L"with the columns for a Z80 as they were");

            SetMode (window, CommandMode::GSSquared);
            window.Press ('C');
            Assert::AreEqual (2, window.columnDialogs, L"GSSquared's columns are fixed");

            SetMode (window, CommandMode::AppleWin);
            Assert::AreEqual ((size_t) TraceColumn::Instruction, trace->GetColumnOrder()[0], L"the chosen ones are back");
            Assert::IsFalse  (trace->IsColumnVisible ((size_t) TraceColumn::Cycles));
        }



        TEST_METHOD (SavedColumns_AreRestored)
        {
            CassoTheme       theme    = CassoTheme::MakeSkeuomorphic();
            TraceKeysHost    host;
            TraceKeysWindow  window   (theme, host);
            DxuiListView   * trace    = nullptr;



            host.traceColumns = "PC,A,-CYCLES,INSTR";
            Open (window, trace);

            Assert::AreEqual ((size_t) TraceColumn::Pc, trace->GetColumnOrder()[0]);
            Assert::AreEqual ((size_t) TraceColumn::A,  trace->GetColumnOrder()[1]);
            Assert::IsFalse  (trace->IsColumnVisible ((size_t) TraceColumn::Cycles));
            Assert::IsFalse  (trace->IsColumnVisible ((size_t) TraceColumn::Bytes), L"one the text lacks is hidden");
        }



        TEST_METHOD (HeadingsMenu_HasACheckForEachColumn)
        {
            CassoTheme                                 theme    = CassoTheme::MakeSkeuomorphic();
            TraceKeysHost                              host;
            TraceKeysWindow                            window   (theme, host);
            DxuiListView                             * trace    = nullptr;
            std::vector<std::shared_ptr<DxuiCommand>>  commands;



            Open (window, trace);
            Assert::IsTrue   (window.GetTracePane().AddColumnMenuItems (trace, commands));
            Assert::AreEqual ((size_t) TraceColumn::Cpu + 1, commands.size(), L"none for a Z80");
            Assert::AreEqual (std::wstring (L"Choose columns..."), commands.back()->label);

            commands[(size_t) TraceColumn::Flags]->dispatch();
            Assert::IsTrue (trace->IsColumnVisible ((size_t) TraceColumn::Flags));

            commands.back()->dispatch();
            Assert::AreEqual (1, window.columnDialogs);
        }



        //  A snapshot with a JSR to $FDED in its first row, whose rows skip
        //  what skip has.
        static void  TakeCall (TraceKeysWindow & window, const TraceSkip & skip)
        {
            auto  snapshot = std::make_shared<DebuggerViewSnapshot>();



            snapshot->isPaused         = true;
            snapshot->trace.isOn       = true;
            snapshot->trace.total      = 2;
            snapshot->trace.entryCount = 10;
            snapshot->trace.skip       = skip;
            snapshot->trace.entries.resize (2);

            snapshot->trace.entries[0].opcode = 0x20;
            snapshot->trace.entries[0].op1    = 0xED;
            snapshot->trace.entries[0].op2    = 0xFD;
            window.TakeSnapshot (snapshot);
        }


        static std::function<void()>  FindItem (TraceKeysWindow & window, DxuiListView * trace, int row, const std::wstring & label)
        {
            PaneMenuItems  items;



            Assert::IsTrue (window.GetTracePane().AddMenuItems (trace, row, items));

            for (const auto & [text, run] : items)
            {
                if (text == label)
                {
                    return run;
                }
            }

            return nullptr;
        }



        //  K skips every call, and lists them again once any is skipped. The
        //  keys' line reads which it does.
        TEST_METHOD (KKey_SkipsTheCallsAndShowsThem)
        {
            CassoTheme       theme    = CassoTheme::MakeSkeuomorphic();
            TraceKeysHost    host;
            TraceKeysWindow  window   (theme, host);
            DxuiListView   * trace    = nullptr;
            TraceSkip        skip;



            Open (window, trace);
            host.traceTops.clear();

            Assert::IsTrue   (window.Press ('K'));
            Assert::AreEqual ((size_t) 1, host.skips.size());
            Assert::IsTrue   (host.skips[0].areCallsSkipped);
            Assert::IsTrue   (host.traceTops == std::vector<std::optional<uint64_t>> { std::nullopt }, L"the newest rows");

            skip.routines.push_back ({ 0xFDED, 0xFDED });
            TakeCall (window, skip);
            Assert::AreEqual (KeyHintLine::JoinPairs (TracePane::GetKeyPairs (true)), window.GetTraceLabelText());

            Assert::IsTrue (window.Press ('K'));
            Assert::IsTrue (host.skips[1].IsEmpty());

            TakeCall (window, TraceSkip());
            Assert::AreEqual (TracePane::GetKeyHint(), window.GetTraceLabelText());
        }



        //  A snapshot of a machine with a Z80, or without one.
        static void  TakeZ80 (TraceKeysWindow & window, bool hasZ80, const TraceSkip & skip)
        {
            auto  snapshot = std::make_shared<DebuggerViewSnapshot>();



            snapshot->isPaused    = true;
            snapshot->hasZ80      = hasZ80;
            snapshot->name6502    = "65C02";
            snapshot->trace.isOn  = true;
            snapshot->trace.total = 2;
            snapshot->trace.skip  = skip;
            snapshot->trace.entries.resize (2);

            window.TakeSnapshot (snapshot);
        }


        //  Focuses the list of processors with Tab. False without one.
        static bool  TabToProcessors (DxuiToolbar & bar)
        {
            static constexpr int  kProcessorEntry = 3;
            DxuiKeyEvent          tab             = { DxuiKeyEventKind::Down, VK_TAB, false, false, false, false };



            bar.OnFocusEntered (true);

            while (bar.GetEntryCommandId (bar.GetFocusIndex()) != kProcessorEntry)
            {
                if (!bar.OnKey (tab))
                {
                    return false;
                }
            }

            return true;
        }


        static void  PressIn (DxuiToolbar & bar, WPARAM vk)
        {
            DxuiKeyEvent  ev = { DxuiKeyEventKind::Down, vk, false, false, false, false };



            Assert::IsTrue (bar.OnKey (ev));
        }



        TEST_METHOD (ShowList_ChoosesTheProcessorFromTheKeyboard)
        {
            CassoTheme       theme    = CassoTheme::MakeSkeuomorphic();
            TraceKeysHost    host;
            TraceKeysWindow  window   (theme, host);
            DxuiListView          * trace = nullptr;
            DxuiToolbar           * bar   = nullptr;
            MockDxuiTextRenderer    text;
            TraceSkip               skip;



            Open (window, trace);
            bar = window.GetTracePane().GetBars()[0];
            Assert::IsFalse (TabToProcessors (*bar), L"no list without a Z80");

            skip.areCallsSkipped = true;
            TakeZ80 (window, true, skip);
            Assert::IsTrue   (host.skips.empty(), L"both processors, as the rows have");
            Assert::IsTrue   (TabToProcessors (*bar));

            bar->SetTextRenderer (&text);
            PressIn (*bar, VK_DOWN);
            Assert::IsTrue   (bar->IsMenuOpen());
            PressIn (*bar, VK_END);
            PressIn (*bar, VK_RETURN);

            Assert::AreEqual ((size_t) 1, host.skips.size());
            Assert::IsTrue   (host.skips[0].processor == DebugProcessor::Z80);
            Assert::IsTrue   (host.skips[0].areCallsSkipped, L"the calls are skipped too");
            Assert::AreEqual (std::string ("Z80"), host.traceProcessor);

            //  A snapshot from before the choice doesn't send it again.
            TakeZ80 (window, true, skip);
            Assert::AreEqual ((size_t) 1, host.skips.size());

            skip.processor = DebugProcessor::Z80;
            TakeZ80 (window, true, skip);
            window.FocusControl (trace);
            Assert::IsTrue   (window.Press ('K'));
            Assert::IsTrue   (host.skips.back().processor == DebugProcessor::Z80, L"K changes only the calls");
            Assert::IsFalse  (host.skips.back().HasRoutines());

            TakeZ80 (window, true, host.skips.back());
            Assert::IsTrue   (window.Press ('K'));
            Assert::IsTrue   (host.skips.back().areCallsSkipped, L"no call was skipped, so K skips them");

            Assert::IsTrue   (window.Press ('S'));
            Assert::IsTrue   (host.lines.back().find (" CPU Z80") != std::string::npos, L"a save has the rows of the pane");
        }



        //  The choice saved is the one for any machine with a Z80. On another,
        //  every row is in the pane.
        TEST_METHOD (ShowList_TheSavedChoiceIsForAMachineWithAZ80)
        {
            CassoTheme       theme    = CassoTheme::MakeSkeuomorphic();
            TraceKeysHost    host;
            TraceKeysWindow  window   (theme, host);
            DxuiListView   * trace    = nullptr;
            TraceSkip        skip;



            host.traceProcessor = "6502";
            Open (window, trace);
            Assert::IsTrue   (host.skips.empty());

            TakeZ80 (window, true, skip);
            Assert::AreEqual ((size_t) 1, host.skips.size());
            Assert::IsTrue   (host.skips[0].processor == DebugProcessor::M6502);

            skip.processor = DebugProcessor::M6502;
            TakeZ80 (window, true, skip);
            Assert::AreEqual (KeyHintLine::JoinPairs (TracePane::GetKeyPairs (false)), window.GetTraceLabelText(), L"no call is skipped");

            TakeZ80 (window, false, skip);
            Assert::AreEqual ((size_t) 2, host.skips.size());
            Assert::IsFalse  (host.skips[1].processor.has_value());
            Assert::AreEqual (std::string ("6502"), host.traceProcessor);
            Assert::IsFalse  (TabToProcessors (*window.GetTracePane().GetBars()[0]));
        }



        TEST_METHOD (Save_StartsWithThePanesColumnsAndCalls)
        {
            CassoTheme       theme    = CassoTheme::MakeSkeuomorphic();
            TraceKeysHost    host;
            TraceKeysWindow  window   (theme, host);
            DxuiListView   * trace    = nullptr;
            TraceSkip        skip;



            Open (window, trace);
            skip.routines.push_back ({ 0xFDED, 0xFDED });
            TakeCall (window, skip);

            Assert::IsTrue (window.Press ('B'), L"hides the bytes");
            Assert::IsTrue (window.Press ('S'));

            Assert::IsFalse (host.lines.empty());
            Assert::IsTrue  (host.lines.back().starts_with ("HISTORY SAVE "));
            Assert::IsTrue  (host.lines.back().find (" COLUMNS ") != std::string::npos);
            Assert::IsTrue  (host.lines.back().find ("BYTES")     == std::string::npos);
            Assert::IsTrue  (host.lines.back().find (" SKIP $FDED") != std::string::npos);
        }


        TEST_METHOD (RowMenu_SkipsARoutineAndShowsItAgain)
        {
            CassoTheme              theme    = CassoTheme::MakeSkeuomorphic();
            TraceKeysHost           host;
            TraceKeysWindow         window   (theme, host);
            DxuiListView          * trace    = nullptr;
            TraceSkip               skip;
            std::function<void()>   run;



            Open     (window, trace);
            TakeCall (window, TraceSkip());

            Assert::IsTrue (FindItem (window, trace, 1, L"Skip calls to $FDED") == nullptr, L"not a JSR");
            Assert::IsTrue (FindItem (window, trace, 0, L"Show every call")     == nullptr, L"none is skipped");

            run = FindItem (window, trace, 0, L"Skip calls to $FDED");
            Assert::IsTrue (run != nullptr);
            run();

            skip.routines.push_back ({ 0xFDED, 0xFDED });
            Assert::IsTrue (host.skips.back() == skip);

            TakeCall (window, skip);
            run = FindItem (window, trace, 0, PaneMenu::MakeChecked (L"Skip calls to $FDED"));
            Assert::IsTrue (run != nullptr, L"checked");
            run();
            Assert::IsTrue (host.skips.back().IsEmpty());

            run = FindItem (window, trace, 1, L"Skip all calls");
            Assert::IsTrue (run != nullptr);
            run();
            Assert::IsTrue (host.skips.back().areCallsSkipped);
            Assert::AreEqual ((size_t) 1, host.skips.back().routines.size(), L"the list is there when all calls are listed again");

            run = FindItem (window, trace, 1, L"Show every call");
            Assert::IsTrue (run != nullptr);
            run();
            Assert::IsTrue (host.skips.back().IsEmpty());
        }



        //  A snapshot as Open's, in a command mode.
        static void  SetMode (TraceKeysWindow & window, CommandMode mode)
        {
            auto  snapshot = std::make_shared<DebuggerViewSnapshot>();



            snapshot->isPaused    = true;
            snapshot->mode        = mode;
            snapshot->trace.isOn  = true;
            snapshot->trace.total = 10;
            snapshot->trace.entries.resize (10);
            window.TakeSnapshot (snapshot);
        }



        TEST_METHOD (GSSquaredMode_HasItsColumns_BytesOff)
        {
            CassoTheme       theme    = CassoTheme::MakeSkeuomorphic();
            TraceKeysHost    host;
            TraceKeysWindow  window   (theme, host);
            DxuiListView   * trace    = nullptr;



            Open (window, trace);
            Assert::AreEqual (TraceRowText::GetColumnCount (TraceLayout::Casso), trace->GetColumnCount());

            SetMode (window, CommandMode::GSSquared);
            Assert::AreEqual (TraceRowText::GetColumnCount (TraceLayout::GSSquared), trace->GetColumnCount());
            Assert::IsFalse  (trace->IsColumnVisible (TraceRowText::kGsBytesColumn), L"Bytes is off at first, as in GSSquared");
            Assert::AreEqual (10, trace->GetRowCount(), L"the rows are the same ones");

            window.Press ('B');
            Assert::IsTrue (trace->IsColumnVisible (TraceRowText::kGsBytesColumn), L"B shows the bytes");

            SetMode (window, CommandMode::AppleWin);
            Assert::AreEqual (TraceRowText::GetColumnCount (TraceLayout::Casso), trace->GetColumnCount());
            Assert::IsTrue   (trace->IsColumnVisible (TraceRowText::kCassoBytesColumn), L"Casso's Bytes setting is a separate one");

            SetMode (window, CommandMode::GSSquared);
            Assert::IsTrue (trace->IsColumnVisible (TraceRowText::kGsBytesColumn), L"and GSSquared's is as B set it");
        }



        TEST_METHOD (ModeBar_IsAPartOfThePane_WithTheModeInForce)
        {
            CassoTheme       theme    = CassoTheme::MakeSkeuomorphic();
            TraceKeysHost    host;
            TraceKeysWindow  window   (theme, host);
            DxuiListView   * trace    = nullptr;
            DxuiToolbar    * bar      = nullptr;
            DxuiDpiScaler    scaler;
            int              barStop  = -1;
            int              listStop = -1;



            scaler.SetDpi (96);
            Open (window, trace);

            //  The trace's tab is behind the console's at first.
            window.ShowPane (DebuggerLayout::kTrace);
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);

            bar = window.GetTracePane().GetModeBar().GetSlot().GetBar();
            Assert::IsNotNull (bar);
            Assert::AreEqual  (std::wstring (DebuggerLayout::kTrace), window.GetPaneOfControl (bar));
            Assert::IsTrue    (bar->IsVisible(), L"the bar is on screen with the trace");
            Assert::AreEqual  (CommandModeBar::kDialectEntry, bar->GetEntryCommandId (1), L"after the Mode: label");
            Assert::AreEqual  (std::wstring (L"AppleWin"), window.GetTracePane().GetModeBar().GetModeText());

            SetMode (window, CommandMode::GSSquared);
            Assert::AreEqual (std::wstring (L"GSSquared"), window.GetTracePane().GetModeBar().GetModeText());

            //  Tab stops at the bar ahead of the rows.
            for (size_t i = 0; i < window.GetFocusManagerForTest().GetTabOrderCount(); i++)
            {
                barStop  = (window.GetFocusManagerForTest().GetTabOrderAt (i) == bar)   ? (int) i : barStop;
                listStop = (window.GetFocusManagerForTest().GetTabOrderAt (i) == trace) ? (int) i : listStop;
            }

            Assert::IsTrue (barStop >= 0, L"the bar is a tab stop");
            Assert::IsTrue (barStop < listStop);
        }


        //  A width sized in one layout is not the other layout's, and each
        //  is saved under a separate name.
        TEST_METHOD (ColumnWidths_AreSavedForEachLayout)
        {
            CassoTheme            theme    = CassoTheme::MakeSkeuomorphic();
            TraceKeysHost         host;
            TraceKeysWindow       window   (theme, host);
            DxuiListView        * trace    = nullptr;
            MockDxuiPainter       painter;
            MockDxuiTextRenderer  text;
            MockDxuiTheme         listTheme;
            int                   sizedPx  = 0;



            Open (window, trace);
            trace->FitColumnToContent (1);
            trace->Paint (painter, text, listTheme);

            sizedPx = trace->GetColumnOverrideWidthPx (1);
            Assert::IsTrue (sizedPx > 0);
            Assert::IsTrue (host.savedColumns.find ("trace=") != std::string::npos);

            SetMode (window, CommandMode::GSSquared);
            Assert::AreEqual (-1, trace->GetColumnOverrideWidthPx (1), L"GSSquared's columns are not sized");

            trace->FitColumnToContent (2);
            trace->Paint (painter, text, listTheme);
            Assert::IsTrue (host.savedColumns.find ("trace.gssquared=") != std::string::npos);
            Assert::IsTrue (host.savedColumns.find ("trace=") != std::string::npos, L"Casso's widths are saved as they were");

            SetMode (window, CommandMode::AppleWin);
            Assert::AreEqual (sizedPx, trace->GetColumnOverrideWidthPx (1), L"Casso's width is back");
            Assert::AreEqual (-1,      trace->GetColumnOverrideWidthPx (2));
        }



        TEST_METHOD (NextRows_FollowTheLastEntry)
        {
            DxuiListView                          list;
            TracePane                             pane (&list, [] (std::optional<uint64_t>) {});
            DebuggerViewSnapshot::TraceState      trace;
            std::vector<DxuiListView::Cell>       cells;



            pane.Configure();

            trace.total = 2;
            trace.entries.resize (2);
            trace.next.resize (2);
            trace.next[0].pc          = 0x0300;
            trace.next[0].instruction = "LDA #$05";
            trace.next[1].pc          = 0x0302;
            pane.Apply (trace);

            Assert::AreEqual (4, list.GetRowCount(), L"two entries and two to run next");

            pane.ProvideRow (2, cells);
            Assert::AreEqual (std::wstring (L"next"),     cells[0].text);
            Assert::AreEqual (std::wstring (L"0300"),     cells[1].text);
            Assert::AreEqual (std::wstring (L"LDA #$05"), cells[4].text);
            Assert::IsTrue   (cells[5].text.empty(), L"no registers before it runs");

            pane.ProvideRow (3, cells);
            Assert::AreEqual (std::wstring (L"0302"), cells[1].text);
        }


        TEST_METHOD (Bank_ShowsOnlyOnAMachineWithBanks)
        {
            static constexpr size_t           kBank   = TraceRowText::kCassoBankColumn;
            static constexpr size_t           kAccess = 6;
            DxuiListView                      list;
            TracePane                         pane (&list, [] (std::optional<uint64_t>) {});
            DebuggerViewSnapshot::TraceState  trace;
            std::vector<DxuiListView::Cell>   cells;



            pane.Configure();
            pane.SetHasBanks (false);
            Assert::IsFalse (list.IsColumnVisible (kBank), L"an Apple II's trace looks as before");

            trace.total = 1;
            trace.entries.resize (1);
            trace.entries[0].pc            = 0x3040;
            trace.entries[0].pcSpace       = DebugAddress::MakeBank (2, 0x3040);
            trace.entries[0].hasAccess     = true;
            trace.entries[0].accessAddress = 0x4A10;
            trace.entries[0].accessSpace   = DebugAddress::MakeBank (3, 0x4A10);

            pane.SetHasBanks (true);
            pane.Apply (trace);
            pane.ProvideRow (0, cells);

            Assert::IsTrue   (list.IsColumnVisible (kBank));
            Assert::AreEqual (std::wstring (L"BANK2"), cells[kBank].text);
            Assert::IsTrue   (cells[kAccess].text.starts_with (L"R BANK3:4A10="), cells[kAccess].text.c_str());
        }


        //  Checking every row of a long trace would freeze the window at each
        //  key typed in the find box.
        TEST_METHOD (AFindAsTypedSearchesOnlyTheRowsRead)
        {
            constexpr uint64_t                 kTotal = 40'000'000;
            constexpr uint64_t                 kFirst = 30'000'000;
            DxuiListView                       list;
            TracePane                          pane   (&list, [] (std::optional<uint64_t>) {});
            DebuggerViewSnapshot::TraceState   trace;
            std::vector<std::pair<int, int>>   expected = { { (int) kFirst, (int) kFirst + 3 }, { (int) kTotal, (int) kTotal + 1 } };
            int                                index    = 0;
            int                                count    = 0;



            pane.Configure();

            trace.total = kTotal;
            trace.first = kFirst;
            trace.entries.resize (3);
            trace.entries[2].instruction = "JSR $FD0C";
            trace.next.resize (1);
            trace.next[0].instruction    = "JSR $FD1B";
            pane.Apply (trace);

            Assert::IsTrue   (list.GetFindRows() == expected, L"the rows read and the ones to run next");

            (void) list.SelectMatchInView (L"JSR", false, true, false, index, count);
            Assert::AreEqual (2, count, L"one in the rows read and one to run next");

            Assert::IsTrue   (list.SelectMatchInView (L"K", false, true, false, index, count) == DxuiFindResult::NotFound, L"no whole word matches");
        }


        //  Every row changing to the rebuilding text and back is a flash of the
        //  whole pane, many times a second.
        TEST_METHOD (RowsStayWhileNewerOnesAreRebuilt)
        {
            DxuiListView                          list;
            TracePane                             pane (&list, [] (std::optional<uint64_t>) {});
            DebuggerViewSnapshot::TraceState      ready;
            DebuggerViewSnapshot::TraceState      rebuilding;
            std::vector<DxuiListView::Cell>       cells;



            pane.Configure();

            ready.total = 2;
            ready.entries.resize (2);
            ready.entries[1].cycles      = 105;
            ready.entries[1].instruction = "LDA #$05";
            pane.Apply (ready);

            rebuilding.total = 4;
            rebuilding.first = 2;
            rebuilding.entries.resize (2);
            rebuilding.entries[0].isAvailable  = false;
            rebuilding.entries[0].isRebuilding = true;
            rebuilding.entries[1].isAvailable  = false;
            rebuilding.entries[1].isRebuilding = true;
            pane.Apply (rebuilding);

            Assert::AreEqual (2, list.GetRowCount());
            pane.ProvideRow (1, cells);
            Assert::AreEqual (std::wstring (L"LDA #$05"), cells[4].text);

            rebuilding.entries[0].isAvailable  = true;
            rebuilding.entries[0].isRebuilding = false;
            rebuilding.entries[1].isAvailable  = true;
            rebuilding.entries[1].isRebuilding = false;
            rebuilding.entries[1].instruction  = "INX";
            pane.Apply (rebuilding);

            Assert::AreEqual (4, list.GetRowCount(), L"the newer rows, once they are ready");
            pane.ProvideRow (3, cells);
            Assert::AreEqual (std::wstring (L"INX"), cells[4].text);
        }



        //  In a trace shorter than the last one, as after a machine switch,
        //  the rows are the new ones.
        TEST_METHOD (RebuildingRowsAreDrawnWhenThereIsNothingToKeep)
        {
            DxuiListView                          list;
            TracePane                             pane (&list, [] (std::optional<uint64_t>) {});
            DebuggerViewSnapshot::TraceState      trace;
            std::vector<DxuiListView::Cell>       cells;



            pane.Configure();

            trace.total = 3;
            trace.entries.resize (3);
            pane.Apply (trace);

            trace.total = 1;
            trace.entries.resize (1);
            trace.entries[0].isAvailable  = false;
            trace.entries[0].isRebuilding = true;
            pane.Apply (trace);

            Assert::AreEqual (1, list.GetRowCount());
            pane.ProvideRow (0, cells);
            Assert::AreEqual (std::wstring (L"Rebuilding from history"), cells[4].text);
        }



        //  The row about to run, the PC's, has the PC's marker and row color,
        //  as the disassembly's does; every other row has a clear image of the
        //  marker's size in its place.
        TEST_METHOD (TheBreakpointsDotMarksThePcAtABreakpoint)
        {
            auto                               dot    = std::make_shared<DxuiIconImage>();
            auto                               marker = std::make_shared<DxuiIconImage>();
            DxuiListView                       list;
            TracePane                          pane   (&list, [] (std::optional<uint64_t>) {});
            DebuggerViewSnapshot::TraceState   trace;
            std::vector<DxuiListView::Cell>    cells;



            marker->width  = 12;
            marker->height = 10;
            marker->bgraPremul.assign (120, 0xFFFFFFFF);
            dot->width     = 8;
            dot->height    = 8;
            dot->bgraPremul.assign (64, 0xFFFF0000);

            pane.Configure();
            pane.SetPcStyle (marker, 0);
            pane.SetStopIcon (dot);

            trace.total = 2;
            trace.entries.resize (2);
            trace.entries[0].isAvailable = true;
            trace.entries[1].isAvailable = true;
            trace.next.resize (1);
            pane.Apply (trace);
            pane.SetAtBreakpoint (true);

            pane.ProvideRow (2, cells);
            Assert::IsNotNull (cells[0].icon.get());
            Assert::AreEqual (12, cells[0].icon->width, L"the marker's size, so the cycles line up");
            Assert::AreEqual (10, cells[0].icon->height);
            Assert::AreEqual (0xFFFF0000u, cells[0].icon->bgraPremul[5 * 12 + 6]);

            pane.ProvideRow (1, cells);
            Assert::AreEqual (0u, cells[0].icon->bgraPremul[5 * 12 + 6], L"the history rows have no dot");

            pane.SetAtBreakpoint (false);
            pane.ProvideRow (2, cells);
            Assert::IsTrue (cells[0].icon == marker, L"the PC's marker when nothing stopped at a breakpoint");
        }



        TEST_METHOD (TheMarksRowsReadStartAndEnd)
        {
            constexpr uint32_t                 kMarkRow  = 0xFF203050;
            constexpr uint32_t                 kMarkWord = 0xFF3080F0;
            DxuiListView                       list;
            TracePane                          pane     (&list, [] (std::optional<uint64_t>) {});
            DebuggerViewSnapshot::TraceState   trace;
            std::vector<DxuiListView::Cell>    cells;



            pane.Configure();
            pane.SetMarkRowArgb (kMarkRow, kMarkWord);

            trace.total = 3;
            trace.entries.resize (3);
            trace.entries[0].cycles = 100;
            trace.entries[1].cycles = 105;
            trace.entries[2].cycles = 110;
            trace.markStart         = 100;
            trace.markEnd           = 110;
            pane.Apply (trace);

            pane.ProvideRow (0, cells);
            Assert::IsTrue   (cells[0].text.starts_with (L"100") && cells[0].text.ends_with (L"  Start"), cells[0].text.c_str());
            Assert::AreEqual (kMarkRow, cells[4].background);
            Assert::AreEqual ((size_t) 1, cells[0].colorRanges.size());
            Assert::AreEqual ((int) cells[0].text.size() - 5, std::get<0> (cells[0].colorRanges[0]));
            Assert::AreEqual (kMarkWord, std::get<2> (cells[0].colorRanges[0]));

            pane.ProvideRow (1, cells);
            Assert::IsFalse  (cells[0].text.ends_with (L"Start"));
            Assert::AreNotEqual (kMarkRow, cells[4].background);

            pane.ProvideRow (2, cells);
            Assert::IsTrue   (cells[0].text.starts_with (L"110") && cells[0].text.ends_with (L"  End"), L"the count first, lined up with every other row");

            //  The two processors of a Premium SoftCard IIe at the same cycle.
            trace.entries[1].cycles    = 100;
            trace.entries[1].processor = DebugProcessor::Z80;
            pane.Apply (trace);

            pane.ProvideRow (0, cells);
            Assert::IsTrue   (cells[0].text.ends_with (L"  Start"));
            pane.ProvideRow (1, cells);
            Assert::IsFalse  (cells[0].text.ends_with (L"  Start"), L"only the first of them");
        }



        TEST_METHOD (TheMarkerAndTheMarksAreInTheFirstVisibleColumn)
        {
            DxuiListView                          list;
            TracePane                             pane    (&list, [] (std::optional<uint64_t>) {});
            DebuggerViewSnapshot::TraceState      trace;
            std::vector<DxuiListView::Cell>       cells;
            std::shared_ptr<const DxuiIconImage>  marker  = std::make_shared<DxuiIconImage>();
            TraceColumns                          columns;



            Assert::IsTrue (TraceColumns::TryParseShown ("PC,ACCESS", columns));
            pane.Configure();
            pane.SetPcStyle      (marker, 0);
            pane.SetTraceColumns (columns);

            trace.total = 2;
            trace.entries.resize (2);
            trace.entries[0].pc          = 0x0300;
            trace.entries[1].isAvailable = false;
            trace.next.resize (1);
            trace.markStart = 0;
            pane.Apply (trace);

            pane.ProvideRow (0, cells);
            Assert::AreEqual (std::wstring (L"0300  Start"), cells[1].text);

            pane.ProvideRow (1, cells);
            Assert::IsFalse  (cells[1].text.empty(), L"a row with no entry has its text in a visible column");

            pane.ProvideRow (2, cells);
            Assert::IsTrue   (cells[1].icon == marker);
        }



        TEST_METHOD (ThePcsRowHasThePcsMarkerAndColor)
        {
            constexpr uint32_t                     kPcRow = 0xFF403810;
            DxuiListView                           list;
            TracePane                              pane   (&list, [] (std::optional<uint64_t>) {});
            DebuggerViewSnapshot::TraceState       trace;
            std::vector<DxuiListView::Cell>        cells;
            auto                                   image  = std::make_shared<DxuiIconImage>();
            std::shared_ptr<const DxuiIconImage>   marker;



            image->width  = 9;
            image->height = 9;
            image->bgraPremul.assign (81, 0xFFFFFFFFu);
            marker = image;

            pane.Configure();
            pane.SetPcStyle (marker, kPcRow);

            trace.total = 1;
            trace.entries.resize (1);
            trace.next.resize (2);
            pane.Apply (trace);

            pane.ProvideRow (1, cells);
            Assert::IsTrue (cells[0].icon == marker, L"the marker on the PC's row");

            for (const DxuiListView::Cell & cell : cells)
            {
                Assert::AreEqual (kPcRow, cell.background, L"and its color across it");
            }

            pane.ProvideRow (2, cells);
            Assert::IsTrue   (cells[0].icon != marker,  L"not the marker on the row after it");
            Assert::IsTrue   (cells[0].icon != nullptr, L"but a clear image of its size, so every row's text starts at one column");
            Assert::AreEqual (marker->width, cells[0].icon->width);
            Assert::AreEqual (0u, cells[0].background);

            pane.ProvideRow (0, cells);
            Assert::AreEqual (0u, cells[0].background, L"nor on an entry that ran");
            Assert::IsTrue   (cells[0].icon != nullptr && cells[0].icon != marker, L"which has the clear image too");
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TraceLookaheadTests
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (TraceLookaheadTests)
    {
    public:

        static constexpr Byte  kZero  = 0x02;
        static constexpr Byte  kCarry = 0x01;

        static std::vector<Word>  Walk (std::initializer_list<std::pair<Word, std::vector<Byte>>> code, Word pc, Byte p, size_t count = 8)
        {
            std::vector<Byte>          memory (0x10000);   // heap: 64 KB overflows the frame (C6262)
            TestCpu                    cpu;
            std::vector<Word>          addresses;



            cpu.InitForTest();

            for (const auto & [at, bytes] : code)
            {
                std::copy (bytes.begin(), bytes.end(), memory.begin() + at);
            }

            for (const DisassembledInstruction & instruction :
                 TraceLookahead::FindNext (cpu.GetInstructionSet(), pc, p,
                                           [&memory] (Word address, Byte & value) { value = memory[address]; return true; }, count))
            {
                addresses.push_back (instruction.address);
            }

            return addresses;
        }



        //  With tracing on, a stopped machine's snapshot has the instructions
        //  it runs next; with tracing off, none.
        TEST_METHOD (Snapshot_WhileStopped_HoldsTheNextInstructions)
        {
            ControllerRig         rig;
            DebuggerViewSnapshot  snapshot = rig.view.Build (rig.controller.GetSession());



            Assert::IsTrue (snapshot.trace.next.empty(), L"tracing off: no preview");

            rig.controller.GetSession().ExecuteLine ("HISTORY ON");
            snapshot = rig.view.Build (rig.controller.GetSession());

            //  LDA #$41 / STA $0400 / RTS at $0300, the PC on the first.
            Assert::AreEqual ((size_t) 3,                snapshot.trace.next.size(), L"up to and including the RTS");
            Assert::AreEqual ((Word) 0x0300,             snapshot.trace.next[0].pc);
            Assert::AreEqual (std::string ("LDA #$41"),  snapshot.trace.next[0].instruction);
            Assert::AreEqual ((Word) 0x0302,             snapshot.trace.next[1].pc);
            Assert::AreEqual ((Word) 0x0305,             snapshot.trace.next[2].pc);
        }



        TEST_METHOD (Straight_StopsAtTheCount)
        {
            //  NOP x 10
            std::vector<Word>  walk = Walk ({ { 0x0300, std::vector<Byte> (10, 0xEA) } }, 0x0300, 0, 4);



            Assert::AreEqual ((size_t) 4, walk.size());
            Assert::AreEqual ((Word) 0x0303, walk[3]);
        }



        TEST_METHOD (Branch_FlagsKnown_IsFollowed)
        {
            //  $0300: BEQ $0310    $0302: NOP    $0310: RTS
            std::vector<Word>  taken    = Walk ({ { 0x0300, { 0xF0, 0x0E, 0xEA } }, { 0x0310, { 0x60 } } }, 0x0300, kZero);
            std::vector<Word>  notTaken = Walk ({ { 0x0300, { 0xF0, 0x0E, 0x60 } } },                       0x0300, 0);



            Assert::AreEqual ((size_t) 2, taken.size());
            Assert::AreEqual ((Word) 0x0310, taken[1], L"Z set: the branch is taken");

            Assert::AreEqual ((size_t) 2, notTaken.size());
            Assert::AreEqual ((Word) 0x0302, notTaken[1], L"Z clear: it falls through");
        }



        TEST_METHOD (Branch_AfterAFlagChange_EndsTheWalk)
        {
            //  $0300: LDA #$00    $0302: BEQ $0310    $0310: NOP
            std::vector<Word>  walk = Walk ({ { 0x0300, { 0xA9, 0x00, 0xF0, 0x0C } }, { 0x0310, { 0xEA } } }, 0x0300, 0);



            Assert::AreEqual ((size_t) 2, walk.size(), L"the branch is shown, and the walk ends at it");
            Assert::AreEqual ((Word) 0x0302, walk[1]);
        }



        TEST_METHOD (SecThenBcs_IsFollowed)
        {
            //  $0300: SEC    $0301: BCS $0310    $0310: RTS
            std::vector<Word>  walk = Walk ({ { 0x0300, { 0x38, 0xB0, 0x0D } }, { 0x0310, { 0x60 } } }, 0x0300, 0);



            Assert::AreEqual ((size_t) 3, walk.size());
            Assert::AreEqual ((Word) 0x0310, walk[2], L"SEC sets the carry the branch then reads");
            (void) kCarry;
        }



        TEST_METHOD (JsrAndJmp_AreFollowed)
        {
            //  $0300: JSR $0400    $0400: JMP $0500    $0500: RTS
            std::vector<Word>  walk = Walk ({ { 0x0300, { 0x20, 0x00, 0x04 } }, { 0x0400, { 0x4C, 0x00, 0x05 } }, { 0x0500, { 0x60 } } }, 0x0300, 0);



            Assert::AreEqual ((size_t) 3, walk.size());
            Assert::AreEqual ((Word) 0x0400, walk[1]);
            Assert::AreEqual ((Word) 0x0500, walk[2]);
        }
    };
}
