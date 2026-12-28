#pragma once

#include "Pch.h"

#include "KeyboardPageState.h"
#include "ShortcutCaptureField.h"



class DxuiHwndSource;





////////////////////////////////////////////////////////////////////////////////
//
//  KeyboardPage
//
//  Settings > Keyboard: the shortcuts of the menu commands, and the PC keys for
//  the running machine's keys.
//
//      * Search box and "Search by shortcut" button
//      * The commands under their menus' titles, with the name and shortcuts
//        of each
//      * The selected command's shortcuts, each with a Remove button
//      * A field that reads the keys of a new shortcut, and the reset buttons
//      * An infobar with the message or question about the last keys pressed
//      * The machine's Apple keys and joystick buttons at the left, and its
//        fixed keys at the right
//
//  Every control reads from and writes to a KeyboardPageState, so nothing
//  changes in the emulator until OK.
//
////////////////////////////////////////////////////////////////////////////////

class KeyboardPage : public DxuiPropertyPage
{
public:
    static constexpr size_t  kCommandColumn  = 0;
    static constexpr size_t  kNameColumn     = 1;
    static constexpr size_t  kShortcutColumn = 2;
    static constexpr size_t  kAppleKeyCount  = 2;     // in AppleKeyId's order

    explicit KeyboardPage (std::wstring title = L"Keyboard");
    ~KeyboardPage () override = default;

    void  SetState     (KeyboardPageState * state);
    void  SetPopupHost (DxuiHwndSource * host);

    //  Called when a control becomes visible or hidden, which changes the Tab
    //  order.
    void  SetOnLayoutChanged (std::function<void()> fn)                { m_onLayoutChanged = std::move (fn); }
    void  SetOnFocusRequest  (std::function<void (IDxuiControl *)> fn) { m_onFocusRequest  = std::move (fn); }

    //  Fills every control from the state.
    void  Rebuild ();

    //  Scrolls the machine keys to the top of the page and focuses the first
    //  of their controls.
    void  ShowMachineKeys ();

    void  Layout          (const RECT & rect, const DxuiDpiScaler & scaler) override;
    void  Paint           (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    void  Tick            (int64_t nowMs) override;
    bool  OnDescendantKey (const DxuiKeyEvent & ev) override;

    DxuiSearchBox         & GetSearchBox          () { return m_search; }
    ShortcutCaptureField  & GetSearchKeys         () { return m_searchKeys; }
    DxuiIconButton        & GetSearchKeysButton   () { return m_searchKeysButton; }
    DxuiListView          & GetCommandList        () { return m_list; }
    ShortcutCaptureField  & GetCaptureField       () { return m_capture; }
    DxuiButton            & GetResetCommandButton () { return m_resetCommand; }
    DxuiButton            & GetResetAllButton     () { return m_resetAll; }
    DxuiInfoBar           & GetNoticeBar          () { return m_notice; }
    DxuiLabel             & GetMachineHeading     () { return m_machineHeading; }
    DxuiComboBox          & GetAppleKeyBox        (AppleKeyId key) { return m_appleKeys[(size_t) key]; }
    ShortcutCaptureField  & GetJoystickField      (size_t button) { return m_joystickKeys[button]; }
    DxuiListView          & GetFixedKeysList      () { return m_fixedKeys; }
    DxuiButton            & GetResetMachineButton () { return m_resetMachine; }
    DxuiInfoBar           & GetMachineNoticeBar   () { return m_machineNotice; }
    size_t                  GetRemoveButtonCount  () const { return m_shownStrokes; }
    DxuiButton            & GetRemoveButton       (size_t index) { return m_strokes[index]->remove; }

private:
    //  One of the selected command's shortcuts.
    struct StrokeRow
    {
        DxuiLabel   keys;
        DxuiButton  remove;
    };

    static RECT  MakeRect      (int left, int top, int width, int height);
    static int   MeasureTextPx (const std::wstring & text, const DxuiDpiScaler & scaler);
    static int   GetButtonPx   (const DxuiButton & button, const DxuiDpiScaler & scaler);

    void  ConfigureMachineKeys ();
    void  WireCallbacks        ();
    void  WireMachineKeys      ();
    void  SyncList             ();
    void  SelectRow            (int row);
    void  OnRowSelected        (int row);
    void  SyncSelection        ();
    void  SyncNotice           ();
    void  SyncMachineKeys      ();
    void  OnMachineKeysChanged ();
    void  SetSearchByKeys      (bool isByKeys);
    void  OnCommandChanged     ();
    void  OnSearchStroke       (const DxuiKeyStroke & stroke);
    void  OnNewStroke          (const DxuiKeyStroke & stroke, bool isWindowsKeyDown);
    void  OnRemove             (size_t index);
    void  OnReset              (bool isAll);
    void  OnNoticeAnswer       (bool isAccepted);
    bool  TryGetListTip        (POINT clientPx, DxuiTip & tip) const;
    int   LayoutSearch         (int x, int y, int width);
    int   LayoutStrokes        (int x, int y, int width);
    int   LayoutCapture        (int x, int y, int width);
    int   LayoutMachineKeys    (int x, int y, int width);
    int   LayoutMachineRow     (DxuiLabel & label, IDxuiControl & control, int x, int y);
    void  PaintListFrame       (const DxuiListView & list, IDxuiPainter & painter, const IDxuiTheme & theme) const;
    void  Relayout             ();
    void  RequestFocus         (IDxuiControl & control);

    KeyboardPageState                           * m_state           = nullptr;
    std::function<void()>                         m_onLayoutChanged;
    std::function<void (IDxuiControl *)>          m_onFocusRequest;
    RECT                                          m_lastRect        = {};
    DxuiDpiScaler                                 m_lastScaler;
    bool                                          m_hasLayout       = false;

    //  The command in each of the list's rows, 0 for a title, and whether it
    //  is changed.
    std::vector<std::pair<WORD, bool>>            m_rowCommands;
    int                                           m_selectedRow     = -1;

    //  The search reads keys rather than text. It returns to text once Tab
    //  moves the focus out of m_searchKeys.
    bool                                          m_isSearchByKeys  = false;
    bool                                          m_isSearchEnding  = false;

    //  Rows are added as needed and hidden when not. They are never removed,
    //  because a Remove button's click hides the row it is in.
    std::vector<std::unique_ptr<StrokeRow>>       m_strokes;
    size_t                                        m_shownStrokes    = 0;

    DxuiLabel             m_heading;
    DxuiSearchBox         m_search;
    ShortcutCaptureField  m_searchKeys;
    DxuiIconButton        m_searchKeysButton;
    DxuiListView          m_list;
    DxuiLabel             m_selectedLabel;
    DxuiLabel             m_noShortcut;
    DxuiLabel             m_addLabel;
    ShortcutCaptureField  m_capture;
    DxuiButton            m_resetCommand;
    DxuiButton            m_resetAll;
    DxuiInfoBar           m_notice;

    DxuiLabel                                                    m_machineHeading;
    std::array<DxuiLabel, kAppleKeyCount>                        m_appleLabels;
    std::array<DxuiComboBox, kAppleKeyCount>                     m_appleKeys;
    std::array<DxuiLabel, MachineKeys::kButtonCount>             m_joystickLabels;
    std::array<ShortcutCaptureField, MachineKeys::kButtonCount>  m_joystickKeys;
    DxuiListView                                                 m_fixedKeys;
    DxuiButton                                                   m_resetMachine;
    DxuiInfoBar                                                  m_machineNotice;
};
