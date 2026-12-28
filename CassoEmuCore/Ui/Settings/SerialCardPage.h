#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/SscSwitches.h"
#include "Ui/Settings/SerialAttachmentView.h"
#include "Ui/Settings/SscSettingsModel.h"
#include "Ui/Settings/SscSwitchesView.h"

class DxuiHwndSource;
class IHostSerialPorts;
class SettingsPanelState;





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage
//
//  Machine configuration > Slots: the Super Serial Card's firmware status, its DIP
//  switches as the settings they select (SscSettingsModel) and as a drawing
//  of the switches themselves, and what is plugged into its serial
//  connector, for the card in the slot set by SetSlot. With the ImageWriter
//  II on the connector the card is in printer mode; a change to another
//  mode empties the connector, and the reason is in a note under it.
//
//  Edits are staged in SettingsPanelState. On OK the switches are applied to the
//  running card without a reset; a change of attachment rebuilds the
//  machine, since the attachment is opened when the machine is built.
//
//  The firmware download and the file pickers are the shell's, so the
//  sheet supplies them as callbacks.
//
////////////////////////////////////////////////////////////////////////////////

class SerialCardPage : public DxuiPropertyPage
{
public:
    static constexpr int  kMaxRows = 8;

    // `forOutput` is true for the file the card sends into, false for the file sent into the card.
    using BrowseFn = SerialAttachmentView::BrowseFn;

    explicit SerialCardPage (std::wstring title = L"Serial card");

    void  SetState          (SettingsPanelState * state);
    void  SetPopupHost      (DxuiHwndSource * host);
    void  SetFirmwareStatus (const std::wstring & text, bool offerDownload);
    void  SetOnDownload     (std::function<void()> fn) { m_onDownload = std::move (fn); }
    void  SetOnBrowse       (BrowseFn fn)              { m_attachment.SetOnBrowse (std::move (fn)); }
    void  SetSerialPorts    (IHostSerialPorts * ports) { m_attachment.SetSerialPorts (ports); }
    void  SetAdapters       (SerialAttachmentView::AdaptersFn fn) { m_attachment.SetAdapters (std::move (fn)); }

    // The slot of the card the page edits, also used for the PR# and IN#
    // commands in the mode's note.
    void  SetSlot           (int slot);
    int   GetSlot           () const { return m_slot; }

    // Called after the rows change, which changes what Tab reaches.
    void  SetOnLayoutChanged (std::function<void()> fn) { m_onLayoutChanged = std::move (fn); }

    //  The sentence for an Uthernet II port the card's connector has, empty
    //  when there is none; read again by SyncListenProblem each dialog tick.
    void                  SetListenProblem  (std::function<std::wstring ()> fn) { m_listenProblem = std::move (fn); SyncListenProblem(); }
    void                  SyncListenProblem ();
    const std::wstring  & GetListenText     () const { return m_listenBanner.GetText(); }
    bool                  IsListenShown     () const { return m_listenBanner.IsVisible(); }

    void  Layout   (const RECT & rect, const DxuiDpiScaler & scaler) override;
    void  Rebuild  ();

    // Whether a switch's tip needs ticks at frame rate.
    bool  WantsTick () const { return m_switchesView.WantsTick(); }

    // Test accessors.
    int                    GetRowCount       () const { return static_cast<int> (m_rowSettings.size()); }
    SscSetting             GetRowSetting     (int row) const { return m_rowSettings[static_cast<size_t> (row)]; }
    DxuiComboBox         & GetRowDropdown    (int row) { return m_rowCombos[row]; }
    DxuiToggle           & GetRowToggle      (int row) { return m_rowToggles[row]; }
    DxuiComboBox         & GetAttachDropdown ()        { return m_attachment.GetAttachDropdown(); }
    SerialAttachmentView & GetAttachment     ()        { return m_attachment; }

    const SerialAttachmentView  & GetAttachment    () const { return m_attachment; }
    SscSwitchesView             & GetSwitchesView  ()        { return m_switchesView; }
    const std::wstring          & GetRowNote       (int row) const { return m_rowNoteText[row]; }
    const std::wstring          & GetAttachNote    () const  { return m_attachment.GetNoteText(); }
    DxuiInfoTip                 & GetRowInfoTip    (int row) { return m_rowTips[row]; }
    DxuiButton                  & GetRestoreButton ()        { return m_restore; }

    // The label column and drop-down width, measured over every setting in
    // every mode. A host that lines other controls up with these sets them
    // back with SetColumnsPx so the page uses the same ones.
    int   GetLabelColumnPx   (const DxuiDpiScaler & scaler) const;

    // The narrowest the label column and controls can be laid out in with
    // no dropdown cut short and the switches whole.
    int   GetMinWidthPx      (const DxuiDpiScaler & scaler);

    // GetMinWidthPx over every mode, so a host can size for the card once.
    int   GetLargestMinWidthPx (const DxuiDpiScaler & scaler);
    int   GetDropdownWidthPx   (const DxuiDpiScaler & scaler, int maxPx) const;
    void  SetColumnsPx         (int labelPx, int dropdownPx) { m_labelPx = labelPx; m_dropdownPx = dropdownPx; }

    // The page's height in its tallest mode and connector, with every note
    // wrapped to `widthPx`, so a host can size for it once.
    int   GetLargestHeightPx (const DxuiDpiScaler & scaler, int widthPx) const;

    // The width GetLargestHeightPx wraps the notes to.
    int   GetNoteWidthPx     (const DxuiDpiScaler & scaler, int widthPx) const;

private:
    static RECT          MakeRect          (int l, int t, int w, int h);

    IDxuiTextRenderer  * GetMeasuringRenderer () const;
    int                  GetNoteHeightPx      (const std::wstring & note, int widthPx, const DxuiDpiScaler & scaler) const;

    SscSwitches  ReadStagedSwitches  () const;
    void         StageSwitches       (const SscSwitches & switches);
    void         SyncSwitches        (const SscSwitches & switches);
    void         Relayout            ();
    void         OnRowPicked         (int row, int choice);
    void         OnAttachmentChanged (const SerialAttachmentChoice & choice);
    void         OnSwitchToggled     (SscBank bank, int number);
    void         OnRestoreDefaults   ();

    SettingsPanelState *     m_state     = nullptr;
    DxuiHwndSource *         m_popupHost = nullptr;
    std::function<void()>    m_onDownload;

    DxuiInfoBar              m_firmwareBanner;
    DxuiInfoBar              m_listenBanner;
    std::function<std::wstring ()>  m_listenProblem;
    DxuiButton               m_download;
    bool                     m_offerDownload = false;

    DxuiLabel                m_rowLabels[kMaxRows];
    DxuiComboBox             m_rowCombos[kMaxRows];
    DxuiToggle               m_rowToggles[kMaxRows];
    DxuiInfoTip              m_rowTips[kMaxRows];
    std::vector<SscSetting>  m_rowSettings;
    DxuiLabel                m_rowNotes[kMaxRows];
    std::wstring             m_rowNoteText[kMaxRows];
    SscSwitchesView          m_switchesView;

    static constexpr int     kSwitchStopCount = 2 * SscSwitches::kSwitchesPerBank;
    SscSwitchStop            m_switchStops[kSwitchStopCount];

    SerialAttachmentView     m_attachment { SerialAttachmentView::Kind::Card, L"Serial connector:" };
    int                      m_widestLabelPx    = 0;   // set by GetLargestMinWidthPx
    int                      m_widestDropdownPx = 0;   // set by GetLargestMinWidthPx
    DxuiLabel                m_switchesNote;

    DxuiButton               m_restore;

    bool           m_hasLayout  = false;
    int            m_labelPx    = 0;
    int            m_dropdownPx = 0;
    int            m_slot       = 2;
    std::function<void()>  m_onLayoutChanged;
    RECT           m_lastRect   = {};
    DxuiDpiScaler  m_lastScaler;
};
