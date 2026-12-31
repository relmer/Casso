#pragma once

#include "PCodeDisassembler.h"
#include "Debugger/Pascal/PascalPosition.h"
#include "Ui/Debugger/Panes/DebuggerPaneParts.h"
#include "Ui/Debugger/Panes/IDebuggerPane.h"
#include "Ui/Debugger/Panes/PascalPaneVisibility.h"

class  DebuggerPaneFrame;
struct PascalFrameView;
struct PascalSegmentView;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane
//
//  The p-code of the procedure that the selected frame of the Call stack pane
//  is in, the running one until another is selected, under a line with its
//  segment and number. The next instruction has the PC's arrow and row color.
//  A click in the margin, or the breakpoint key on a row, sets or clears a
//  breakpoint on the instruction.
//
//  The pane is visible while a Pascal program is in memory.
//
////////////////////////////////////////////////////////////////////////////////

class PCodePane : public IDebuggerPane
{
public:
    static constexpr size_t  kGutterColumn = 0;

    explicit PCodePane (const DebuggerPaneParts & parts);
    ~PCodePane() override;

    DxuiListView                  * GetList      () const { return m_list; }
    DxuiLabel                     * GetHeading   () const { return m_heading; }
    const std::vector<PCodeLine>  & GetLines     () const { return m_lines; }

    //  The row of the instruction the frame is at, -1 for none.
    int                             GetMarkedRow () const { return m_markedRow; }

    //  The procedure in view, with the offset of the instruction it was opened at.
    const PascalPosition          & GetPosition  () const { return m_position; }

    //  The procedure of an instruction, with that row selected, until the next
    //  stop or until another frame is selected.
    void                            ShowPosition (const PascalPosition & position);

    //  A breakpoint on a row's instruction, set or cleared.
    void  ToggleBreakpoint (int row);

    const std::wstring             & GetId            () const override { return m_id; }
    std::wstring                     GetTitle         () const override { return L"P-code"; }
    std::optional<int>               GetViewMenuRank  (const DebuggerViewSnapshot * snapshot) const override;
    void                             CreateControls   () override;
    void                             Configure        () override;
    bool                             TryGetOpened     (bool & isOpened) const override { isOpened = m_visibility.IsShown(); return true; }
    void                             Open             () override { m_visibility.Open(); }
    bool                             RequestClose     () override;
    bool                             IsFixed          () const override { return false; }
    void                             AddToDock        (DxuiDockSite & dock) override;
    IDxuiControl                   * GetContent       () const override;
    std::vector<IDxuiControl *>      GetControls      () const override { return { m_heading, m_list }; }
    std::vector<DxuiListView *>      GetLists         () const override { return { m_list }; }
    IDxuiControl                   * GetMainControl   () const override { return m_list; }
    IDxuiFindTarget                * GetFindView      () const override { return m_list; }
    DebuggerPaneFrame              * GetFindFrame     () const override { return m_frame.get(); }
    bool                             HasTextLists     () const override { return false; }
    void                             Apply            (const DebuggerViewSnapshot & snapshot) override;
    bool                             AddMenuItems     (DxuiListView * list, int row, PaneMenuItems & items) override;
    bool                             OnMappedAction   (DebuggerKeySchemes::Action action, IDxuiControl * focused) override;

    //  The selected instruction, while the pane's list has the focus.
    std::optional<DebugAddress>      GetFocusAddress  (const IDxuiControl * focused) const;
    bool                             RouteEarlyMouse  (const DxuiMouseEvent & ev) override;

private:
    static constexpr int  kHeadingDip = 20;

    void                                          ReadLines      (const DebuggerViewSnapshot & snapshot);
    void                                          SetHeading     (const PascalFrameView * frame, const PascalSegmentView * segment);
    void                                          GoToSource     (int row);
    int                                           FindRow        (int offset) const;
    void                                          ShowRows       (const DebuggerViewSnapshot & snapshot);
    void                                          SetHoverRow    (int row);
    void                                          ComeForward    (const DebuggerViewSnapshot & snapshot);
    int                                           GetGutterRowAt (POINT clientPx) const;
    PascalPosition                                GetPosition    (int row) const;
    const DebuggerViewSnapshot::BreakpointLine  * FindBreakpoint (const DebuggerViewSnapshot & snapshot, int row) const;

    DxuiWindow                         & m_paneWindow;
    IPaneLayout                        & m_paneLayout;
    IPaneRouting                       & m_paneRouting;
    IPanePlaces                        & m_panePlaces;
    IPaneNavigator                     & m_paneNavigator;
    IPaneCommands                      & m_paneCommands;
    IPaneDialogs                       & m_paneDialogs;
    const LatestSnapshot               & m_latest;
    const DebuggerPaneLook             & m_look;
    std::wstring                         m_id;
    PascalPaneVisibility                 m_visibility;
    DxuiLabel                          * m_heading   = nullptr;
    DxuiListView                       * m_list      = nullptr;
    std::unique_ptr<DebuggerPaneFrame>   m_frame;
    std::vector<PCodeLine>               m_lines;
    PascalPosition                       m_position;
    std::optional<PascalPosition>        m_shown;            // the instruction gone to, in place of the frame's
    std::optional<size_t>                m_frameIndex;
    std::wstring                         m_note;             // in place of the lines
    int                                  m_markedRow = -1;
    int                                  m_hoverRow  = -1;
    bool                                 m_wasPaused = false;
    uint64_t                             m_cycles    = 0;
    std::wstring                         m_fittedText;
};
