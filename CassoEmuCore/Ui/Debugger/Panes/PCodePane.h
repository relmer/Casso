#pragma once

#include "PCodeDisassembler.h"
#include "Debugger/Pascal/PascalPosition.h"
#include "Ui/Debugger/PaneBarSlot.h"
#include "Ui/Debugger/DisassemblyOptions.h"
#include "Ui/Debugger/Panes/DebuggerPaneParts.h"
#include "Ui/Debugger/Panes/IDebuggerPane.h"
#include "Ui/Debugger/Panes/PascalPaneVisibility.h"

class  DebuggerPaneFrame;
class  PCodeGroup;
struct PascalFrameView;
struct PascalSegmentView;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane
//
//  The p-code of the procedure that the selected frame of the Call stack pane
//  is in, the running one until another is selected, under a line with its
//  segment and number. The next instruction has the PC's arrow and row color,
//  and at the end of its row the values it takes and its result, as a row of
//  the Disassembly pane has. Each instruction has a comment with what it does,
//  in words, which a button on the toolbar turns off.
//  A click in the margin, or the breakpoint key on a row, sets or clears a
//  breakpoint on the instruction. The next instruction's arrow can be dragged to
//  another instruction.
//
//  Above the instructions of each source line is a row with that line. The heat
//  column has how often each instruction was run.
//
//  The pane is visible while a Pascal program is in memory.
//
////////////////////////////////////////////////////////////////////////////////

class PCodePane : public IDebuggerPane
{
public:
    enum Column : size_t
    {
        kGutterColumn,
        kHeatColumn,
        kOffsetColumn,
        kBytesColumn,
        kPCodeColumn,
        kOperandColumn,
        kCommentColumn,
        kValuesColumn,
        kColumnCount,
    };

    PCodePane (const DebuggerPaneParts & parts, PCodeGroup & group, int view);
    ~PCodePane() override;

    DxuiListView                  * GetList      () const { return m_list; }
    DxuiLabel                     * GetHeading   () const { return m_heading; }
    const std::vector<PCodeLine>  & GetLines     () const { return m_lines; }

    //  The instruction the frame is at, as an index in GetLines and as a row of the
    //  list, -1 for none. The list has a row for each source line too.
    int                             GetMarkedLine () const { return m_markedLine; }
    int                             GetMarkedRow  () const;

    //  The row of the instruction at an offset, -1 for none, and the same for the
    //  margin at a point.
    int                             FindRow        (int offset) const;
    int                             GetGutterRowAt (POINT clientPx) const;
    void                            SelectRow      (int row);

    //  Whether the procedure in view is the one that is running.
    bool                            IsAtRunningProcedure (const DebuggerViewSnapshot & snapshot) const;
    bool                            HasProgram   () const { return m_visibility.HasProgram(); }
    bool                            IsDragging   () const { return m_dragFrom >= 0; }

    //  The tip at a point of the window.
    bool                            TryGetTip    (POINT clientPx, DxuiTip & tip) const;

    //  The group's options were changed.
    void                            ApplyOptions ();

    //  The procedure in view, with the offset of the instruction it was opened at.
    const PascalPosition          & GetPosition  () const { return m_position; }

    //  The procedure of an instruction, with that row selected, until the next
    //  stop or until another frame is selected.
    void                            ShowPosition (const PascalPosition & position);

    //  A breakpoint on a row's instruction, set or cleared.
    void  ToggleBreakpoint (int row);

    const std::wstring             & GetId            () const override { return m_id; }
    std::wstring                     GetTitle         () const override;
    std::wstring                     GetTabTitle      () const override;
    std::optional<int>               GetViewMenuRank  (const DebuggerViewSnapshot * snapshot) const override;
    void                             CreateControls   () override;
    void                             Configure        () override;
    bool                             TryGetOpened     (bool & isOpened) const override;
    void                             Open             () override;
    bool                             RequestClose     () override;
    bool                             IsFixed          () const override { return m_view > 0; }
    void                             AddToDock        (DxuiDockSite & dock) override;
    IDxuiControl                   * GetContent       () const override;
    std::vector<IDxuiControl *>      GetControls      () const override { return { m_heading, m_list }; }
    std::vector<DxuiListView *>      GetLists         () const override { return { m_list }; }
    IDxuiControl                   * GetMainControl   () const override { return m_list; }
    IDxuiFindTarget                * GetFindView      () const override { return m_list; }
    DebuggerPaneFrame              * GetFindFrame     () const override { return m_frame.get(); }
    std::vector<DxuiToolbar *>       GetBars          () const override { return { m_bar.GetBar() }; }
    void                             PlaceBar         () override { m_bar.Place(); }
    bool                             RouteBarMouse    (const DxuiMouseEvent & ev) override { return m_bar.RouteMouse (ev); }
    std::wstring                     GetColumnSet     () const override { return L"heat and comments"; }
    std::optional<PaneColorKeySpec>  GetColorKey      () const override;
    void                             Apply            (const DebuggerViewSnapshot & snapshot) override;
    bool                             AddMenuItems     (DxuiListView * list, int row, PaneMenuItems & items) override;
    bool                             OnMappedAction   (DebuggerKeySchemes::Action action, IDxuiControl * focused) override;

    //  The selected instruction, while the pane's list has the focus.
    std::optional<DebugAddress>      GetFocusAddress  (const IDxuiControl * focused) const;
    bool                             RouteEarlyMouse  (const DxuiMouseEvent & ev) override;

private:
    static constexpr int  kHeadingDip = 20;

    //  What is looked up for an instruction: what it does, the variable it uses,
    //  where it is in memory, and its source line, with -1 for the file when it has
    //  none.
    struct LineFacts
    {
        std::wstring                 comment;
        std::string                  variable;
        std::optional<DebugAddress>  address;
        HeatMapOptions::Bank         bank       = HeatMapOptions::Bank::Cpu;
        int                          fileId     = -1;
        int                          sourceLine = 0;
        std::wstring                 sourceText;
    };

    void  ReadLines     (const DebuggerViewSnapshot & snapshot);
    void  ReadFacts     (const DebuggerViewSnapshot & snapshot);
    void  BuildRows     ();
    void  Reload        ();
    void  SetHeading    (const PascalFrameView * frame, const PascalSegmentView * segment);
    void  ShowColumns   ();
    void  ShowRows      (const DebuggerViewSnapshot & snapshot);
    void  FillSourceRow (const DisassemblyOptions::Row & row, int at, std::vector<DxuiListView::Cell> & cells) const;
    void  FillCodeRow   (const DebuggerViewSnapshot & snapshot, int at, std::vector<DxuiListView::Cell> & cells) const;
    void  MarkRow       (const DebuggerViewSnapshot & snapshot, int at, int target, std::vector<DxuiListView::Cell> & cells) const;
    void  SetHoverRow   (int row);
    void  ComeForward   (const DebuggerViewSnapshot & snapshot);
    void  GoToSource    (int row);
    void  ShowNext      ();

    //  Whether the next instruction can be set, and setting it to a line.
    bool  CanSetNext    () const;
    void  SetNext       (int line);

    bool  RouteDragMouse       (const DxuiMouseEvent & ev);
    int   GetGutterOrTextRowAt (POINT clientPx) const;

    //  The instruction of a row, which for a source row is the one below it. -1 for
    //  a row with none.
    int                                           GetLineAt      (int row) const;
    int                                           FindLine       (int offset) const;
    PascalPosition                                GetPosition    (int line) const;
    const DebuggerViewSnapshot::BreakpointLine  * FindBreakpoint (const DebuggerViewSnapshot & snapshot, int line) const;

    std::wstring  GetTipText    (int row, size_t column, int ch) const;
    std::wstring  GetTargetText (int offset) const;

    DxuiWindow                         & m_paneWindow;
    IPaneLayout                        & m_paneLayout;
    IPaneRouting                       & m_paneRouting;
    IPanePlaces                        & m_panePlaces;
    IPaneNavigator                     & m_paneNavigator;
    IPaneViews                         & m_paneViews;
    IPaneCommands                      & m_paneCommands;
    IPaneDialogs                       & m_paneDialogs;
    const LatestSnapshot               & m_latest;
    const DebuggerPaneLook             & m_look;
    PCodeGroup                         & m_group;
    int                                  m_view       = 0;
    std::wstring                         m_id;
    PaneBarSlot                          m_bar;
    PascalPaneVisibility                 m_visibility;
    DxuiLabel                          * m_heading    = nullptr;
    DxuiListView                       * m_list       = nullptr;
    std::unique_ptr<DebuggerPaneFrame>   m_frame;
    std::vector<PCodeLine>               m_lines;
    std::vector<LineFacts>               m_facts;            // one for each line
    std::vector<DisassemblyOptions::Row> m_rows;
    PascalPosition                       m_position;
    std::optional<PascalPosition>        m_shown;            // the instruction gone to, in place of the frame's
    std::optional<size_t>                m_frameIndex;
    std::wstring                         m_note;             // in place of the lines
    int                                  m_markedLine = -1;
    int                                  m_hoverLine  = -1;
    int                                  m_dragFrom   = -1;  // the line the arrow is dragged from
    int                                  m_dragOver   = -1;
    bool                                 m_wasPaused  = false;
    uint64_t                             m_cycles     = 0;
    std::wstring                         m_fittedText;
};
