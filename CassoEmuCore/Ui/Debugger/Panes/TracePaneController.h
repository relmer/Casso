#pragma once

#include "Ui/Debugger/Panes/CommandModeBar.h"
#include "Ui/Debugger/Panes/IDebuggerPane.h"

class DebuggerPaneFrame;
class KeyHintLine;
class TraceColumns;
class TraceFindView;
class TracePane;





////////////////////////////////////////////////////////////////////////////////
//
//  TracePaneController
//
//  The trace pane: its mode bar over its keys over its rows, with the rows from the
//  trace's model. The pane steps and runs from its own keys, without the
//  code pane or the toolbar; a click on a key's hint acts as the key does.
//
////////////////////////////////////////////////////////////////////////////////

class TracePaneController : public IDebuggerPane
{
public:
    explicit TracePaneController (const DebuggerPaneParts & parts);
    ~TracePaneController() override;

    DxuiListView                   * GetList           () const { return m_list; }
    CommandModeBar                 & GetModeBar        () { return m_modeBar; }

    //  HISTORY SAVE to a file the user picks.
    void                             Save              ();
    bool                             IsSaveEnabled     () const;

    const std::wstring             & GetId             () const override;
    std::wstring                     GetTitle          () const override { return L"Trace"; }
    void                             CreateControls    () override;
    void                             Configure         () override;
    void                             ConfigureLists    () override;
    void                             AddToDock         (DxuiDockSite & dock) override;
    IDxuiControl                   * GetContent        () const override;
    std::vector<IDxuiControl *>      GetControls       () const override;
    std::vector<DxuiListView *>      GetLists          () const override { return { m_list }; }
    IDxuiFindTarget                * GetFindView       () const override;
    DebuggerPaneFrame              * GetFindFrame      () const override { return m_frame.get(); }
    bool                             HasTextLists      () const override { return false; }   // monospace, as the disassembly is
    std::wstring                     GetColumnSet      () const override;
    void                             Apply             (const DebuggerViewSnapshot & snapshot) override;
    bool                             Tick              (int64_t nowMs) override;
    bool                             RouteContentMouse (const DxuiMouseEvent & ev) override;
    bool                             RouteEditKey      (const DxuiKeyEvent & ev, IDxuiControl * focused) override;
    void                             OnProjectSwitched () override;
    bool                             AddMenuItems      (DxuiListView * list, int row, PaneMenuItems & items) override;
    std::vector<DxuiToolbar *>       GetBars           () const override { return { m_modeBar.GetSlot().GetBar() }; }
    void                             PlaceBar          () override { m_modeBar.GetSlot().Place(); }
    bool                             RouteBarMouse     (const DxuiMouseEvent & ev) override { return m_modeBar.GetSlot().RouteMouse (ev); }

    //  A check for each column, and the dialog that also changes their order.
    bool                             AddColumnMenuItems (DxuiListView * list, std::vector<std::shared_ptr<DxuiCommand>> & commands) override;

private:
    static constexpr int  kHintDip = 20;

    //  A trace key's action, from the key or a click on its hint.
    bool                             RunTraceAction    (int action);

    //  The visible columns and their order: from the saved settings, and
    //  into them.
    void                             LoadColumns       ();
    void                             SaveColumns       (const TraceColumns & columns);
    void                             ChooseColumns     ();

    //  Changes the routines the pane skips, and goes to the newest row,
    //  since a row's place isn't the same in the new rows.
    void                             SetSkip           (const TraceSkip & skip);
    void                             ToggleSkip        ();
    void                             AddSkipItems      (int row, PaneMenuItems & items);

    IDebuggerWindowHost * const         & m_windowHost;
    DxuiWindow                          & m_paneWindow;
    IPaneDialogs                        & m_paneDialogs;
    IPaneLayout                         & m_paneLayout;
    IPaneRouting                        & m_paneRouting;
    IPaneFocus                          & m_paneFocus;
    IPaneCommands                       & m_paneCommands;
    const LatestSnapshot                & m_latest;
    const DebuggerPaneLook              & m_look;
    bool                                  m_isSkipping   = false;   // whether the keys' line reads that calls are skipped
    std::filesystem::path                 m_traceFolder;   // the folder of the last trace saved
    DxuiListView                        * m_list         = nullptr;
    KeyHintLine                         * m_hint         = nullptr;
    CommandModeBar                        m_modeBar;
    std::unique_ptr<TracePane>            m_model;
    std::unique_ptr<DebuggerPaneFrame>    m_frame;
    std::unique_ptr<TraceFindView>        m_findView;
};
