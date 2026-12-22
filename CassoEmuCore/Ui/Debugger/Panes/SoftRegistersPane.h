#pragma once

#include "Ui/Debugger/Panes/CInfoVisibility.h"
#include "Ui/Debugger/Panes/DebuggerPaneParts.h"
#include "Ui/Debugger/Panes/IDebuggerPane.h"
#include "Ui/Debugger/Panes/SoftRegisterGrid.h"
#include "Ui/Debugger/RegisterHistory.h"
#include "Ui/Debugger/SoftRegisterLayout.h"

class DebuggerPaneFrame;





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane
//
//  llvm-mos's imaginary registers: RC0-RC31, the bytes, and RS0-RS15, the
//  words over the same bytes. The registers fill a grid in as many columns as
//  fit the pane's width. A segmented control over the grid chooses the RC
//  registers, the RS registers, or both; the choice is a debugger setting.
//
//  Enter, F2 or a double-click on a cell edits its value in place. Only a
//  paused machine takes an edit. An RC edit is one step of the pane's undo,
//  Ctrl+Z and Ctrl+Y, as a Registers edit is.
//
//  The pane appears while llvm-mos debug info is loaded and goes away
//  otherwise. It stays closed after the user closes it until the next ELF
//  file loads.
//
////////////////////////////////////////////////////////////////////////////////

class SoftRegistersPane : public IDebuggerPane
{
public:
    SoftRegistersPane (const DebuggerPaneParts & parts);
    ~SoftRegistersPane() override;

    SoftRegisterGrid              * GetGrid        () const { return m_grid; }
    DxuiSegmentedControl          * GetSegments    () const { return m_segments; }
    DxuiTextInput                 * GetEditor      () const { return m_editor; }
    RegisterHistory               & GetHistory     () { return m_history; }
    SoftRegisterLayout::View        GetView        () const { return m_view; }
    bool                            IsEditing      () const { return m_editIndex.has_value(); }

    //  The snapshot's soft registers, and the indexes of the ones in the
    //  view, in the grid's order.
    const std::vector<DebuggerViewSnapshot::RegisterRow>  & GetRegisters () const { return m_registers; }
    const std::vector<size_t>                             & GetShownRows () const { return m_shownRows; }

    //  Chooses the registers by the control's segment, as a click does.
    void  SetView   (int segment);

    //  The edit of a register row's value in place, Enter committing it and
    //  Escape canceling it.
    void  BeginEdit (size_t index);
    void  EndEdit   (bool isCommitted);

    //  Takes back or makes again the pane's last edit.
    void  Undo      (bool redo);

    const std::wstring         & GetId             () const override { return m_id; }
    std::wstring                 GetTitle          () const override { return L"Imaginary registers"; }
    std::optional<int>           GetViewMenuRank   (const DebuggerViewSnapshot * snapshot) const override;
    void                         CreateControls    () override;
    void                         CreateOverlays    () override;
    void                         Configure         () override;
    bool                         TryGetOpened      (bool & isOpened) const override { isOpened = m_visibility.IsShown(); return true; }
    void                         Open              () override { m_visibility.Open(); }
    bool                         RequestClose      () override;
    bool                         IsFixed           () const override { return false; }
    void                         AddToDock         (DxuiDockSite & dock) override;
    IDxuiControl               * GetContent        () const override;
    std::vector<IDxuiControl *>  GetControls       () const override;
    std::vector<IDxuiControl *>  GetOverlays       () const override { return { m_editor }; }
    IDxuiControl               * GetMainControl    () const override { return m_grid; }

    //  The info button's note on what the imaginary registers are.
    std::optional<PaneColorKeySpec>  GetColorKey       () const override { return PaneColorKeySpec { m_slot.get(), ColorLegend::Pane::SoftRegisters, nullptr }; }
    void                             Apply             (const DebuggerViewSnapshot & snapshot) override;
    void                             SetTextZoom       (float zoom) override;
    bool                             Tick              (int64_t nowMs) override;
    void                             PlaceBar          () override;
    bool                             RouteBarMouse     (const DxuiMouseEvent & ev) override;
    bool                             RouteContentMouse (const DxuiMouseEvent & ev) override;
    bool                             RouteEditMouse    (const DxuiMouseEvent & ev) override;
    bool                             RouteEditKey      (const DxuiKeyEvent & ev, IDxuiControl * focused) override;

private:
    static constexpr int  kRcEditChars      = 2;
    static constexpr int  kRsEditChars      = 4;
    static constexpr int  kSegmentHeightDip = 20;

    void  RebuildCells       ();
    bool  TryGetRegisterByte (const std::string & name, Byte & value) const;

    DxuiWindow                                      & m_paneWindow;
    const DxuiDpiScaler                             & m_paneScaler;
    IDebuggerWindowHost * const                     & m_windowHost;
    IPaneLayout                                     & m_paneLayout;
    IPaneRouting                                    & m_paneRouting;
    IPaneBars                                       & m_paneBars;
    IPaneTips                                       & m_paneTips;
    IPaneFocus                                      & m_paneFocus;
    IPaneReplies                                    & m_paneReplies;
    IPaneCommands                                   & m_paneCommands;
    const LatestSnapshot                            & m_latest;
    const DebuggerPaneLook                          & m_look;
    std::wstring                                      m_id;
    CInfoVisibility                                   m_visibility;
    RegisterHistory                                   m_history;
    SoftRegisterLayout::View                          m_view     = SoftRegisterLayout::kDefaultView;
    DxuiSegmentedControl                            * m_segments = nullptr;
    SoftRegisterGrid                                * m_grid     = nullptr;
    DxuiTextInput                                   * m_editor   = nullptr;
    std::unique_ptr<DebuggerPaneFrame>                m_slot;
    std::unique_ptr<DebuggerPaneFrame>                m_frame;
    std::vector<DebuggerViewSnapshot::RegisterRow>    m_registers;
    std::vector<size_t>                               m_shownRows;
    std::optional<size_t>                             m_editIndex;
    float                                             m_zoom     = 1.0f;
    bool                                              m_isPaused = false;
    Word                                              m_pc       = 0;
    uint64_t                                          m_cycles   = 0;
};
