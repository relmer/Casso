#pragma once

#include "Debugger/HeatMapRangeSets.h"
#include "Debugger/HeatMapSymbols.h"
#include "Ui/Debugger/PaneBarSlot.h"
#include "Ui/Debugger/Panes/HeatMapView.h"
#include "Ui/Debugger/Panes/IDebuggerPane.h"

class HeatMapBarCommands;
class MemoryAddressEntry;





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane
//
//  The heat map: its bar of how it counts, over the map, with the set of
//  ranges, the bank and the view in a strip beside the map's tabs. The
//  options are kept and sent on to the machine as each is chosen; a cell
//  clicked is shown in memory, and with Ctrl its last access is looked up;
//  the machine is told which cell the mouse is over, for that cell's last
//  writer and reader.
//
////////////////////////////////////////////////////////////////////////////////

class HeatMapPane : public IDebuggerPane
{
public:
    //  What the pane reads of the sets of ranges, which the ranges pane
    //  edits: the sets, the symbols they read against, and the step that
    //  builds the range set drop-down on the strip.
    struct Ranges
    {
        std::function<const HeatMapRangeSets & ()>   sets;
        std::function<const HeatMapSymbols & ()>     symbols;
        std::function<void ()>                       buildMenu;
    };

    HeatMapPane (const DebuggerPaneParts & parts, Ranges ranges);
    ~HeatMapPane() override;

    HeatMapView                        * GetView      () const { return m_view; }
    DxuiToolbar                        * GetBar       () const { return m_bar.GetBar(); }
    DxuiToolbar                        * GetViewBar   () const { return m_viewBar; }

    //  A choice made on the bar: shown at once, kept, and sent on to the
    //  machine with the spans of the set whose reads before written are left
    //  out.
    void                                 SetOptions   (const HeatMapOptions & options);
    void                                 SetBarMenus  ();
    void                                 SendIgnore   ();

    //  A set renamed: the set left out of the reads before written follows
    //  the new name when it was that set.
    void          RenameIgnoreSet (const std::string & from, const std::string & to);
    void          RunBarEntry     (int id);
    bool          IsBarEnabled    (int id) const;
    void          GoToByte        (Word address);
    bool          IsBarChecked    (int id) const;
    std::wstring  GetBarLabel     (int id) const;

    //  The rows a menu on a byte or a cell gets for its last write and read:
    //  show each in the disassembly, or go back to it.
    void                                 AddAccessItems (Word address, HeatMapOptions::Bank bank, PaneMenuItems & items);

    //  The banks the machine has, and the one shown.
    std::vector<HeatMapOptions::Bank>    GetBanks     () const;
    HeatMapOptions::Bank                 GetShownBank () const;

    //  The drop-downs' rows, as last built.
    const std::vector<std::shared_ptr<DxuiCommand>> &  GetFadeCommands   () const { return m_fadeCommands; }
    const std::vector<std::shared_ptr<DxuiCommand>> &  GetViewCommands   () const { return m_viewCommands; }
    const std::vector<std::shared_ptr<DxuiCommand>> &  GetBankCommands   () const { return m_bankCommands; }
    const std::vector<std::shared_ptr<DxuiCommand>> &  GetIgnoreCommands () const { return m_ignoreCommands; }

    const std::wstring             & GetId               () const override;
    std::wstring                     GetTitle            () const override { return L"Heat map"; }
    void                             CreateControls      () override;
    void                             Configure           () override;
    void                             AddToDock           (DxuiDockSite & dock) override;
    void                             OnDocked            () override;
    IDxuiControl                   * GetContent          () const override;
    std::vector<IDxuiControl *>      GetControls         () const override;
    std::vector<DxuiToolbar *>       GetBars             () const override { return { m_bar.GetBar(), m_viewBar }; }
    std::optional<PaneColorKeySpec>  GetColorKey         () const override;
    void                             Apply               (const DebuggerViewSnapshot & snapshot) override;

    //  The theme's heat colors into the map, as at a snapshot: a theme chosen
    //  while the machine is stopped comes with no snapshot.
    void                             ApplyPalette        ();
    bool                             Tick                (int64_t nowMs) override;
    void                             OnProjectSwitched   () override;
    void                             PlaceBar            () override;
    bool                             RouteBarMouse       (const DxuiMouseEvent & ev) override;
    bool                             RouteContentMouse   (const DxuiMouseEvent & ev) override;
    bool                             ZoomContent         (float notches, std::optional<POINT> clientPx) override;
    bool                             ResetContentZoom    () override;
    bool                             TryGetTipAt         (POINT clientPx, DxuiTip & tip);
    void                             AddContentMenuItems (POINT clientPx, PaneMenuItems & items) override;

    //  A byte's tip as the pointer resting on the middle of its cell gets it,
    //  and that point; false where the cell isn't in view. RequestByteAccess
    //  requests the byte's last reader and writer from the machine, and the
    //  tip lists them once HasByteAccess is true. EndByteAccess ends the
    //  request.
    bool                             TryGetByteTip       (Word address, DxuiTip & tip, POINT & clientPx);
    void                             RequestByteAccess   (Word address) { SendHover (address); }
    bool                             HasByteAccess       (Word address) const { return m_hover != nullptr && m_hover->address == address; }
    void                             EndByteAccess       ()             { SendHover (std::nullopt); }
    std::vector<IDxuiControl *>      GetPressTargets     () const override { return { m_box }; }
    std::vector<DxuiTextInput *>     GetTextBoxes        () const override { return { m_box }; }
    bool                             SubmitTextBox       (DxuiTextInput * box) override;

    //  The address box on the bar. Enter moves the map to its address.
    DxuiTextInput                  * GetAddressBox       () const { return m_box; }

    //  An access row's label and whether it is on, for the cell's accesses
    //  as the machine looked them up, or none yet. Only a machine behind
    //  live, at `cycles`, can go forward to an access.
    static std::wstring  GetAccessLabel     (HeatMapView::PickAction action, const HeatAccessHover * hover, uint64_t cycles, bool isBehindLive);
    static bool          IsAccessRowEnabled (const HeatAccessHover * hover, bool isWrite, bool isRewind);

private:
    void  SetIgnoreMenu  ();
    void  RequestAccess  (Word address, HeatMapView::PickAction action, HeatMapOptions::Bank bank);
    void  SendHover      (std::optional<Word> address);
    void  SaveOptions    (const HeatMapOptions & options);
    void  SetBarEntries  (bool isCumulative);
    void  ApplyGoTo      (const DebuggerViewSnapshot & snapshot);
    void  ShowAddress    (Word address);
    bool  IsFetched      (Word address) const;

    DebugProcessor  GetShownProcessor() const;

    IDebuggerWindowHost * const                & m_windowHost;
    const DxuiDpiScaler                        & m_paneScaler;
    DxuiWindow                                 & m_paneWindow;
    IPaneReplies                               & m_paneReplies;
    IPaneLayout                                & m_paneLayout;
    IPaneTips                                  & m_paneTips;
    IPaneBars                                  & m_paneBars;
    IPaneRouting                               & m_paneRouting;
    IPaneFocus                                 & m_paneFocus;
    IPaneNavigator                             & m_paneNavigator;
    const DebuggerPaneLook                     & m_look;
    const LatestSnapshot                       & m_latest;
    Ranges                                       m_ranges;
    PaneBarSlot                                  m_bar;
    HeatMapView                                * m_view           = nullptr;
    DxuiToolbar                                * m_viewBar        = nullptr;
    std::unique_ptr<DebuggerPaneFrame>           m_frame;
    std::unique_ptr<HeatMapBarCommands>          m_commands;
    std::vector<std::shared_ptr<DxuiCommand>>    m_fadeCommands;
    std::vector<std::shared_ptr<DxuiCommand>>    m_viewCommands;
    std::vector<std::shared_ptr<DxuiCommand>>    m_bankCommands;
    std::vector<std::shared_ptr<DxuiCommand>>    m_ignoreCommands;
    std::vector<std::pair<Word, Word>>           m_ignoreSpans;
    bool                                         m_isIgnoreSent   = false;
    std::vector<HeatMapOptions::Bank>            m_banks;
    bool                                         m_isPremiumZ80   = false;
    uint64_t                                     m_appliedSerial  = 0;
    bool                                         m_isCleared      = false;

    //  The address box, its entry on the bar, and the last Go to it acted on.
    DxuiTextInput                              * m_box           = nullptr;
    std::unique_ptr<MemoryAddressEntry>          m_addressEntry;
    uint32_t                                     m_goToSerial    = 0;

    //  The point the tip over the map is for, and whether it is pending until
    //  a snapshot brings the cell's last writer and reader.
    std::optional<POINT>                         m_tipAt;

    //  The last cell's accesses the machine looked up, and the CPU's cycle
    //  at the last snapshot and whether it was behind live, for the access
    //  rows of a menu.
    std::shared_ptr<const HeatAccessHover>       m_hover;
    uint64_t                                     m_cycles        = 0;
    bool                                         m_isBehindLive  = false;

    //  When the wheel last zoomed the map. TryGetTip returns false for
    //  kZoomQuietMs after, since each notch moves every cell under the pointer and a tip
    //  following them jumped from cell to cell.
    static constexpr int64_t                     kZoomQuietMs    = 400;
    int64_t                                      m_zoomedAtMs    = 0;
};
