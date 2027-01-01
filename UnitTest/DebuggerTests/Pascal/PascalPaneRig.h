#pragma once

#include "CaptureTests/FakeHostDialogs.h"
#include "Debugger/Pascal/PascalView.h"
#include "DebuggerTests/ClassicDebuggerLayout.h"
#include "DebuggerTests/Pascal/PascalSessionRig.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerViewState.h"
#include "Ui/Debugger/DebuggerWindow.h"
#include "Ui/Debugger/Panes/CallStackPane.h"
#include "Ui/Debugger/Panes/LocalsPane.h"
#include "Ui/Debugger/Panes/PCodePane.h"
#include "Ui/Debugger/Panes/PascalRegistersPane.h"
#include "Ui/Debugger/Panes/PascalStackPane.h"
#include "Ui/Debugger/Panes/SourceDocumentPanes.h"
#include "Ui/Debugger/Panes/SourcePane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPaneHost
//
//  A host with lists of the commands and actions the window sends.
//
////////////////////////////////////////////////////////////////////////////////

class PascalPaneHost : public IDebuggerWindowHost
{
public:
    void  RunDebuggerCommand      (const std::string &)                      override {}
    void  PauseDebugger           ()                                         override {}
    void  SetDebuggerCodeLines    (int, int)                                 override {}
    void  SetDebuggerCodeAddress  (std::optional<Word>, int)                 override {}
    void  SetDebuggerCodeTop      (Word, int)                                override {}
    void  SetDebuggerFollowView   (int)                                      override {}
    void  CloseDebuggerCodeView   (int)                                      override {}
    void  SetDebuggerMemoryWindow (int, std::optional<Word>)                 override {}
    void  SetDebuggerTraceTop     (std::optional<uint64_t>)                  override {}
    void  GoToDebuggerMemory      (int, const std::string &)                 override {}
    void  ScrollDebuggerCode      (int, int)                                 override {}
    void  OnDebuggerWindowClosed  ()                                         override {}
    void  SetDebuggerKeyScheme    (const std::string &)                      override {}
    void  SetDebuggerLayout       (const std::string &)                      override {}
    void  SetDebuggerOpenViews    (const std::string &)                      override {}
    void  SetDebuggerPlacement    (const RECT &)                             override {}

    void  RunDebuggerCommandInMode (const std::string & line, CommandMode mode) override { lines.push_back ({ line, mode }); }
    void  RunDebuggerAction        (const DebuggerAction & action)            override { actions.push_back (action); }

    bool  TakeDebuggerUpdate      (std::shared_ptr<const DebuggerViewSnapshot> &, std::vector<std::string> &) override { return false; }
    bool  TryGetDebuggerPlacement (RECT &)                                   override { return false; }

    IHostDialogs  & GetHostDialogs       ()         noexcept override { return dialogs; }
    std::string     GetDebuggerKeyScheme ()            override { return {}; }
    std::string     GetDebuggerLayout    ()               override { return ClassicDebuggerLayout::MakeText(); }
    std::string     GetDebuggerOpenViews ()            override { return {}; }

    SourceLookup  FindDebuggerSource         (const DebugSourceFile &, const std::wstring &, const std::string &)                     override { return {}; }
    SourceLookup  MatchDroppedDebuggerSource (const std::vector<DebugSourceFile> &, const std::wstring &, const std::string &, int &) override { return {}; }

    std::vector<DebuggerAction>                       actions;
    std::vector<std::pair<std::string, CommandMode>>  lines;
    FakeHostDialogs                                   dialogs;
    std::optional<size_t>                             frame;

    void         SetDebuggerCFrame       (size_t index)             override { frame = index; }
    std::string  GetDebuggerPCodeOptions ()                         override { return pcodeOptions; }
    void         SetDebuggerPCodeOptions (const std::string & text) override { pcodeOptions = text; }

    std::string  pcodeOptions;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPaneWindow
//
//  The debugger window with its controls built and no HWND, over a snapshot of a
//  session stopped in a Pascal program.
//
////////////////////////////////////////////////////////////////////////////////

class PascalPaneWindow : public DebuggerWindow
{
public:
    CassoTheme      theme;
    PascalPaneHost  host;

    PascalPaneWindow()
    {
        m_look.SetTheme (&theme);
        m_host = &host;
    }

    using DebuggerWindow::OnCreate;
    using DebuggerWindow::FindPaneForTest;
    using DebuggerWindow::Layout;
    using DebuggerWindow::TakeSnapshot;
    using DebuggerWindow::OnKey;
    using DebuggerWindow::OnMappedCommand;
    using DebuggerWindow::OnMouse;
    using DebuggerWindow::FocusPaneForTest;
    using DebuggerWindow::GetCodeOnScreenForTest;
    using DebuggerWindow::SyncCodeOnScreen;
    using DebuggerWindow::ClosePane;
    using DebuggerWindow::GetFocused;
    using DebuggerWindow::GetPascalNoticeForTest;
    using DebuggerWindow::GetSourceGroup;
    using DebuggerWindow::GetPCodeGroup;
    using DebuggerWindow::GetCursorForPoint;
    using DebuggerWindow::IsPaneShown;
    using DebuggerWindow::ShowPane;
    using DebuggerWindow::IsAnyHeatColumnOn;
    using DebuggerWindow::GetProfilerPane;
    using DebuggerWindow::FocusControl;

    DebuggerViewState  view;

    //  The label dialog's choices, and what the user picks: an index, an identifier
    //  and a type.
    std::vector<std::string> RunPascalLabelDialog (const PascalLabelChoices & choices) override
    {
        labelChoices = choices;
        return pickLabel ? pickLabel (choices) : std::vector<std::string>();
    }

    PascalLabelChoices                                                   labelChoices;
    std::function<std::vector<std::string> (const PascalLabelChoices &)>  pickLabel;

    std::shared_ptr<DebuggerViewSnapshot> MakeSnapshot (DebugSession & session)
    {
        return std::make_shared<DebuggerViewSnapshot> (view.Build (session));
    }

    //  The actions the window sent since the last call, run on the session.
    std::vector<std::string> RunActions (DebugSession & session)
    {
        std::vector<std::string>  lines;



        for (const DebuggerAction & action : std::exchange (host.actions, {}))
        {
            lines.append_range (view.GetCommands().ExecuteAction (session, action));
        }

        return lines;
    }

    void Show (std::shared_ptr<DebuggerViewSnapshot> snapshot)
    {
        static constexpr RECT  kBounds = { 0, 0, 1400, 900 };
        DxuiDpiScaler          scaler;



        Layout       (kBounds, scaler);
        TakeSnapshot (std::move (snapshot));
        Layout       (kBounds, scaler);
    }

    PCodePane            * GetPCode     () const { return static_cast<PCodePane *>           (FindPaneForTest (DebuggerLayout::kPCode)); }
    //  A cell of the P-code pane.
    std::wstring GetPCodeText (int row, PCodePane::Column column) const
    {
        return GetPCode()->GetList()->GetCellsOfRow (row)[column].text;
    }

    PascalRegistersPane  * GetRegisters () const { return static_cast<PascalRegistersPane *> (FindPaneForTest (DebuggerLayout::kPascalRegisters)); }
    PascalStackPane      * GetStack     () const { return static_cast<PascalStackPane *>     (FindPaneForTest (DebuggerLayout::kPascalStack)); }
    LocalsPane           * GetLocals    () const { return static_cast<LocalsPane *>          (FindPaneForTest (DebuggerLayout::kLocals)); }
};
