#pragma once

#include "Ui/Debugger/Panes/IDebuggerPane.h"
#include "Ui/Debugger/PascalLabelChoices.h"

class CallStackPane;
class DebuggerPaneFrame;
class MemoryWindowGroup;





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackController
//
//  The call stack pane: its list, with the rows from the call stack's model,
//  the BASIC frames ahead of the machine's while a program is stopped. The
//  pane is always in hybrid mode; CALLS MODE picks another (FR-068), so the
//  button that cycled them is hidden.
//
////////////////////////////////////////////////////////////////////////////////

class CallStackController : public IDebuggerPane
{
public:
    CallStackController (const DebuggerPaneParts & parts, MemoryWindowGroup & memory);
    ~CallStackController() override;

    DxuiListView                   * GetList         () const { return m_list; }

    const std::wstring             & GetId           () const override;
    std::wstring                     GetTitle        () const override { return L"Call stack"; }
    bool                           IsForOneProcessor () const override { return true; }
    void                           CreateControls    () override;
    void                           Configure         () override;
    void                           AddToDock         (DxuiDockSite & dock) override;
    IDxuiControl                 * GetContent        () const override;
    std::vector<IDxuiControl *>    GetControls       () const override { return { m_button, m_list }; }
    std::vector<DxuiListView *>    GetLists          () const override { return { m_list }; }

    //  The columns always fit the frames: a width the user drags is neither
    //  saved nor used past the next change of frames.
    bool                           HasOwnColumnWidths () const override { return true; }
    IDxuiFindTarget              * GetFindView        () const override { return m_list; }
    DebuggerPaneFrame            * GetFindFrame       () const override { return m_frame.get(); }
    std::vector<IDxuiControl *>    GetPressTargets    () const override { return { m_button }; }
    void                           Apply              (const DebuggerViewSnapshot & snapshot) override;
    bool                           AddMenuItems       (DxuiListView * list, int row, PaneMenuItems & items) override;
    bool                           OnMappedAction     (DebuggerKeySchemes::Action action, IDxuiControl * focused) override;

private:
    PascalLabelChoices  FindLabels (int row) const;

    DxuiWindow                          & m_paneWindow;
    IDebuggerWindowHost * const         & m_windowHost;
    IPaneReplies                        & m_paneReplies;
    IPaneRouting                        & m_paneRouting;
    IPaneNavigator                      & m_paneNavigator;
    IPanePlaces                         & m_panePlaces;
    IPaneCommands                       & m_paneCommands;
    IPaneDialogs                        & m_paneDialogs;
    const LatestSnapshot                & m_latest;
    const DebuggerPaneLook              & m_look;
    MemoryWindowGroup                   & m_memory;
    DxuiListView                        * m_list          = nullptr;
    DxuiButton                          * m_button        = nullptr;
    std::unique_ptr<CallStackPane>        m_model;
    std::unique_ptr<DebuggerPaneFrame>    m_frame;
};
