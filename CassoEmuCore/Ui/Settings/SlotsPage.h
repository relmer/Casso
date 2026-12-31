#pragma once

#include "Pch.h"

#include "SettingsPanelState.h"
#include "Core/MachineCards.h"
#include "Ui/Settings/SerialCardPage.h"
#include "Ui/Settings/NetworkPage.h"
#include "Ui/Settings/ParallelCardPane.h"
#include "Ui/Settings/SettingsDetailGroup.h"
#include "Ui/Settings/SettingsRowPanel.h"



class DxuiHwndSource;





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage
//
//  The settings sheet's "Slots" tab, on a machine with slots. The slots are
//  listed down the left, each with a dropdown of cards that reads as plain
//  text until its slot is selected, and a note icon when the card is
//  in a slot software doesn't expect. Tab goes through the slots in order,
//  and through the selected slot's options right after it. The selected slot's card options are on the right: how many drives are connected to a
//  storage or Disk II card, or which kind of drive is on each SCSI ID, the
//  firmware a storage card runs, a Super Serial Card's switches and
//  connection, and what is attached to a parallel printer card. Images are
//  inserted and ejected from the drives themselves, not here. A change of
//  card or drive takes a machine reset to apply.
//
//  On a //e the last row is the auxiliary slot, a separate connector with a
//  choice of two cards.
//
////////////////////////////////////////////////////////////////////////////////

class SlotsPage : public DxuiPropertyPage
{
public:
    explicit SlotsPage (std::wstring title = L"Slots");

    static constexpr int     kFirstSlot = 0;     // the Language Card's
    static constexpr int     kLastSlot  = 7;
    static constexpr int     kAuxSlot   = 8;     // the row for a //e's auxiliary slot, which has no number
    static constexpr size_t  kMaxPorts  = 8;

    // Called with a card's device once the card is put in a slot.
    using CardChosenFn = std::function<void (const std::string & device)>;

    void  Layout          (const RECT & rect, const DxuiDpiScaler & scaler) override;
    void  Paint           (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse         (const DxuiMouseEvent & ev) override;
    void  SetState        (SettingsPanelState * state);
    void  SetPopupHost    (DxuiHwndSource * host);
    void  SetOnCardChosen (CardChosenFn fn) { m_onCardChosen = std::move (fn); }
    void  SetOnAnimate    (std::function<void()> fn) { m_onAnimate = std::move (fn); }
    void  Rebuild         ();

    // The Super Serial Card's switches and connection, on the card's slot.
    SerialCardPage  & GetSerialPage () { return m_serial; }

    // The Uthernet II's settings, on the card's slot.
    NetworkPage     & GetNetworkPage () { return m_network; }

    // A parallel printer card's connector, on the card's slot.
    ParallelCardPane  & GetParallelPane () { return m_parallel; }

    // Selects a slot and moves the focus to its card dropdown.
    void  FocusRow (int slot);

    // Whether the Super Serial Card's connector has an error, so its options
    // aren't staged, and a move of the focus to the control to correct.
    bool  HasSerialError   () const;
    void  FocusSerialError ();

    // The outline around the selected slot's options.
    const RECT  & GetPanelRect () const { return m_panelRect; }

    // The edits, exposed for unit tests.
    void                  SelectSlot       (int slot);
    void                  ChooseCard       (int choice);
    void                  ChoosePortDrive  (size_t port, int choice);
    void                  ChooseDriveCount (int choice);
    void                  SetAppleFirmware (bool isApple);
    int                   GetSelectedSlot  () const { return m_selectedSlot; }
    const std::wstring  & GetStoragePrompt () const { return m_prompt; }
    std::wstring          GetPromptText    () const { return m_promptLabel.GetText(); }
    const DxuiInfoTip   & GetAdviceTip     (int slot) const { return m_adviceTips[(size_t) (slot - kFirstSlot)]; }
    DxuiInfoTip         & GetAdviceTip     (int slot)       { return m_adviceTips[(size_t) (slot - kFirstSlot)]; }

    // Called when a control is shown or hidden, which changes what Tab reaches.
    void  SetOnLayoutChanged (std::function<void()> fn) { m_onLayoutChanged = std::move (fn); }

    // Called to move the keyboard focus to a control on the page.
    void  SetOnFocusRequest  (std::function<void (IDxuiControl *)> fn) { m_onFocusRequest = std::move (fn); }

    // A slot's card dropdown; the selected slot's is the card dropdown.
    DxuiComboBox        & GetSlotDropdown  (int slot) { return m_rowDropdowns[(size_t) (slot - kFirstSlot)]; }
    DxuiComboBox        & GetCardDropdown  ()       { return GetSlotDropdown (m_selectedSlot); }
    size_t                GetPortRowCount  () const { return m_portRows; }
    DxuiComboBox        & GetPortDropdown  (size_t port) { return m_portDropdowns[port]; }
    DxuiComboBox        & GetCountDropdown ()       { return m_countDropdown; }

    const DxuiSegmentedControl  & GetFirmwareChoice () const { return m_firmware; }

    // Whether a control on the page is moving and wants frame-rate ticks.
    bool  IsAnimating () const { return m_firmware.WantsTick() || m_serial.WantsTick(); }

    // A slot's line in the list, "Slot 5: Apple II SCSI Card" or "Slot 2:
    // Empty". Exposed for unit tests.
    static std::wstring  MakeSlotLabel (const std::vector<HardwareEntry> & entries, int slot);

    // The running machine's cards where they differ from the ones in
    // settings, for a machine running on the cards from its saved history.
    // While the page has that machine, a warning infobar is above the list,
    // each such slot lists its running card, and an info tip beside it
    // contains the card in settings. An edit changes the settings.
    void  SetRunningCardChanges (const std::string                     & machineId,
                                 const std::wstring                    & machineDisplayName,
                                 const std::vector<MachineCardChange>  & changes);

    const DxuiInfoBar  & GetRunningCardsNotice () const { return m_runningNotice; }
    const DxuiInfoTip  & GetRunningTip         (int slot) const { return m_runningTips[(size_t) (slot - kFirstSlot)]; }

    // The change for a slot, or -1 when its running card matches settings.
    // Exposed for unit tests.
    static int  FindRunningChange (const std::vector<MachineCardChange> & changes, int slot);

    // The choice for a running card's description, "Empty" included, or -1
    // when none of the choices is that card. Exposed for unit tests.
    static int  FindRunningChoice (const std::vector<SlotCardChoice> & choices, const std::string & running);

    // A slot's tip with a running card: the running card's tip, then the
    // slot's note after a blank line. Exposed for unit tests.
    static std::wstring  MakeRunningSlotTip (const std::wstring & runningTip, const std::wstring & note);

private:
    static RECT          MakeRect               (int l, int t, int w, int h);
    static std::wstring  Widen                  (const std::string & narrow);
    static std::wstring  GetPortLabel           (bool isScsi, size_t port);
    static std::wstring  GetCardName            (const HardwareEntry & entry);
    static int           FindInstalled          (const std::vector<HardwareEntry> & entries, int slot);
    static void          BuildAuxChoices        (const std::string & device, std::vector<SlotCardChoice> & outChoices, int & outIndex);
    bool                 HasAuxSlot             () const;
    int                  GetLastRow             () const;
    void                 UpdateRowQuiet         ();
    void                 RemoveRunningChange    ();
    int                  GetSelectedEntry       () const;
    bool                 IsDiskIiSelected       () const;
    bool                 IsSerialSelected       () const;
    bool                 IsNetworkSelected      () const;
    bool                 IsParallelSelected     () const;
    bool                 IsMemorySelected       () const;
    bool                 IsRamWorksSelected     () const;
    LPCWSTR              GetAuxCardNote         () const;
    void                 RebuildList            ();
    void                 RebuildDetail          ();
    void                 ApplyCard              (const std::string & device);
    void                 OnEdited               (HRESULT hr, const std::wstring & error = std::wstring());
    void                 Relayout               ();
    void                 OnCardLayoutChanged    ();
    void                 BuildChoices           (int slot, std::vector<SlotCardChoice> & outChoices, int & outIndex, bool & outLocked) const;
    void                 ApplyRunningCard       (int slot, std::vector<SlotCardChoice> & choices, int & index) const;
    int                  GetRunningChange       (int slot) const;
    void                 LayoutRunningNotice    ();
    void                 DisableSecondCards     (int slot, std::vector<SlotCardChoice> & choices) const;
    void                 PlaceAdviceTips        (IDxuiTextRenderer & text);
    void                 MeasureColumns         ();
    int                  GetDetailLabelColumnPx () const;
    int                  GetPanelMinWidthPx     ();
    int                  GetFirstShownSlot      () const;
    int                  GetLastShownSlot       () const;
    bool                 IsSlotShown            (int slot) const { return slot >= GetFirstShownSlot() && slot <= GetLastRow(); }
    int                  FindSlotOf             (const char * device) const;
    int                  MeasureCardsPx         (int widthPx);

    SettingsPanelState            * m_state          = nullptr;
    CardChosenFn                    m_onCardChosen;
    std::function<void()>           m_onAnimate;
    RECT                            m_baseRect       = {};
    RECT                            m_panelRect      = {};
    DxuiDpiScaler                   m_scaler;
    SettingsRowPanel                m_rows;

    static constexpr size_t  kSlotCount = kAuxSlot - kFirstSlot + 1;

    std::array<DxuiLabel,    kSlotCount>  m_rowLabels;      // "Slot n:", or "Auxiliary:"
    std::array<DxuiComboBox, kSlotCount>  m_rowDropdowns;   // each slot's card
    std::array<DxuiInfoTip,  kSlotCount>  m_adviceTips;     // each slot's note icon, just past its card's name
    std::array<DxuiInfoTip,  kSlotCount>  m_runningTips;    // each slot's card in settings and its note, in place of its note icon
    DxuiInfoBar                           m_runningNotice;
    DxuiLabel                             m_promptLabel;
    std::function<void()>                 m_onLayoutChanged;
    std::function<void (IDxuiControl *)>  m_onFocusRequest;
    DxuiSegmentedControl                  m_firmware;
    DxuiLabel                             m_firmwareNote;
    DxuiLabel                             m_countLabel;
    DxuiComboBox                          m_countDropdown;
    std::array<DxuiLabel,    kMaxPorts>   m_portLabels;
    std::array<DxuiComboBox, kMaxPorts>   m_portDropdowns;
    std::array<DxuiCheckbox, kMaxPorts>   m_timingBoxes;
    SerialCardPage                        m_serial;
    NetworkPage                           m_network;
    ParallelCardPane                      m_parallel;

    // Last, so they are destroyed before the controls they list.
    SettingsDetailGroup                   m_detailGroup;

    std::vector<SlotCardChoice>     m_cardChoices;
    std::wstring                    m_prompt;
    int                             m_selectedSlot   = kFirstSlot + 1;   // slot 1, past the Language Card's
    int                             m_countBase      = 0;
    size_t                          m_portRows       = 0;
    bool                            m_isCounted      = false;

    RECT                            m_pageRect       = {};
    std::string                     m_runningMachineId;
    std::wstring                    m_runningMachineName;
    std::vector<MachineCardChange>  m_runningChanges;
};
