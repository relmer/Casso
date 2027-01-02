#pragma once

#include "Pch.h"

#include "SettingsPanelState.h"
#include "Core/MachineCards.h"



class IDxuiTheme;
class DxuiHwndSource;





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage
//
//  Hosts the settings sheet's "Machine" tab (GH #84 merged the old standalone
//  Machine tab in here; the class name is retained). Top to bottom:
//
//      * Machine selector (DxuiComboBox) -- the outermost control; switching
//        machines reloads the rest of the sheet.
//      * CPU speed        (DxuiComboBox: authentic / 2x / max)
//      * Accelerator      (DxuiToggle, on the //c Plus)
//      * Hardware spec    (read-only CPU / clock / memory-region rows)
//      * Device tree      (DxuiTreeView of internal devices + slots)
//
//  The tree owns a `DxuiTreeView`; `Rebuild` consumes the current
//  `HardwareEntry` list out of `SettingsPanelState` and re-flattens the
//  underlying `DxuiTreeNode` tree so the renderer can paint disabled
//  checkboxes, enabled-by-default rows, and platform-locked rows distinctly.
//
//  Mapping rules (FR-004 .. FR-008):
//      * `HardwareEntryKind::InternalDevice` -> a row at depth 0 with
//        `Internal devices` parent (collapsible).
//      * `HardwareEntryKind::Slot`           -> a row at depth 0 with
//        `Slots` parent (collapsible). The display name already
//        includes the slot number.
//      * `CapabilityFlag::Optional`          -> `DxuiTreeCapabilityFlag::Optional`.
//      * `CapabilityFlag::Required`          -> `DxuiTreeCapabilityFlag::Required`.
//      * `CapabilityFlag::PlatformLocked`    -> `DxuiTreeCapabilityFlag::PlatformLocked`
//        + lockReason copied through so the tooltip surface can render
//        the explanatory text on hover.
//
////////////////////////////////////////////////////////////////////////////////

class HardwarePage : public DxuiPropertyPage
{
public:
    explicit HardwarePage (std::wstring title = L"Machine");

    using MachineSelectFn = std::function<void (const std::string & machineName)>;

    // DxuiPropertyPage/DxuiPanel layout hook.
    void  Layout     (const RECT & rect, const DxuiDpiScaler & scaler) override;

    void  SetRect    (const RECT & rect, const DxuiDpiScaler & scaler);
    void  SetState   (SettingsPanelState * state);
    void  SetMachineList (std::vector<std::string>  machineIds,
                          std::vector<std::wstring> displayNames,
                          int                       activeIndex);
    void  SetOnMachineSelected (MachineSelectFn fn) { m_onMachineSelected = std::move (fn); }

    //  Called when a language is picked for the Apple ///'s Apple II
    //  emulation: true when the Apple II Emulation disk is downloaded, after
    //  an offer to download it when it isn't. With no function set, every
    //  pick is taken.
    void  SetOnEmulationDiskNeeded (std::function<bool()> fn) { m_onEmulationDiskNeeded = std::move (fn); }

    //  The Apple II emulation dropdown's choice: 0 is off, then Applesoft
    //  and Integer BASIC. A language whose disk isn't downloaded is changed
    //  to off.
    void  ChooseApple2Emulation (int choice);

    // Select a machine without calling the machine-selected callback.
    void  SelectMachine        (const std::string & machineId);

    // Mark the listed machines' dropdown items as having unsaved edits, and
    // clear the mark from the rest.
    void  SetEditedMachines    (const std::set<std::string> & machineIds);

    // A machine's dropdown text: its display name, then whether it is the
    // running machine and whether it has unsaved edits.
    static std::wstring  MakeMachineListLabel (const std::wstring & displayName, bool isRunning, bool isEdited);

    // Called after rows appear or go, to rebuild the tab order.
    void  SetOnLayoutChanged   (std::function<void()> fn)   { m_onLayoutChanged = std::move (fn); }


    // Routes the machine + speed dropdown menus through the supplied host's
    // popup pool so the menu HWND escapes the page's clipping bounds.
    void  SetPopupHost (DxuiHwndSource * host);

    void  Rebuild    ();

    // Updates the Memory line after a change to the auxiliary card or the Z-RAM.
    void  ShowMemoryTotal ();

    // The running machine's cards where they differ from the ones in
    // settings, for a machine running on the cards from its saved history: a
    // warning infobar, and a row with the running card and an info tip for
    // each port, and for each slot on a machine without a Slots tab. They are
    // visible while the page has that machine, and hidden with no changes.
    void  SetRunningCardChanges (const std::string                     & machineId,
                                 const std::wstring                    & machineDisplayName,
                                 const std::vector<MachineCardChange>  & changes);

    bool                 IsRunningCardsNoticeShown () const { return m_isRunningNoticeShown; }
    const DxuiInfoBar  & GetRunningCardsNotice     () const { return m_runningNotice; }
    const DxuiLabel    & GetRunningCardRow         (size_t i) const { return m_runningRows[i]; }
    const DxuiInfoTip  & GetRunningCardTip         (size_t i) const { return m_runningTips[i]; }

    // "The Apple //e is running with the slot configuration from its saved
    // history. ...", "Slot 4: Empty", and the row's tip, with the card in the
    // saved history and the one in settings. Exposed for unit tests.
    static std::wstring  MakeRunningCardsNotice (const std::wstring & machineDisplayName);
    static std::wstring  MakeRunningCardLabel   (const MachineCardChange & change);
    static std::wstring  MakeRunningCardTip     (const MachineCardChange & change, const std::wstring & machineDisplayName);

    static constexpr size_t  kMaxRunningCardRows = 8;

    DxuiComboBox                    & GetMachineDropdown    ()       { return m_machineDropdown; }
    DxuiComboBox                    & GetSpeedDropdown      ()       { return m_speed; }
    const DxuiComboBox              & GetSpeedDropdown      () const { return m_speed; }
    DxuiComboBox                    & GetMemoryDropdown     ()       { return m_memoryDropdown; }
    DxuiComboBox                    & GetZRamDropdown       ()       { return m_zramDropdown; }
    DxuiComboBox                    & GetZRamSizeDropdown   ()       { return m_zramSizeDropdown; }
    const std::wstring              & GetMemoryTotalText    () const;
    const DxuiToggle                & GetAcceleratorToggle  () const { return m_accelerator; }
    const DxuiCheckbox              & GetInterlaceCheckbox  () const { return m_interlace; }
    DxuiComboBox                    & GetEmulationDropdown  ()       { return m_emulationDropdown; }
    DxuiComboBox                    & GetJoystickDropdown   (int port)   { return m_joystickDropdowns[(size_t) port]; }
    DxuiTreeView                    & GetTree               ()       { return m_tree; }
    const DxuiTreeView              & GetTree               () const { return m_tree; }
    const std::vector<std::string>  & GetMachines           () const { return m_machines; }
    int                               GetActiveMachineIndex () const { return m_activeMachineIndex; }

    // Displays the staged text interlace switch, on a machine that has one.
    void  SyncInterlace ();

    // Displays the staged Apple II emulation setting.
    void  SyncApple2Emulation ();

    // Display name of the machine selected in the dropdown (e.g. "Apple ]["),
    // without the running and unsaved marks. Empty if none.
    std::wstring GetSelectedMachineDisplayName () const
    {
        int  idx = m_machineDropdown.GetSelectedIndex();

        return (idx >= 0 && idx < (int) m_machineDisplayNames.size()) ? m_machineDisplayNames[(size_t) idx] : std::wstring();
    }

    // Pure helper: convert one hardware-entry list into the DxuiTreeNode
    // tree the underlying DxuiTreeView consumes. Exposed for unit tests.
    // When supportsMouse is set (the //c), a synthetic checkable "Mouse" node
    // is appended, reflecting mouseConnected. When supportsNoSlotClock is set
    // (a machine with the //e family's MMU), a checkable "No-slot clock" node
    // follows it, reflecting noSlotClock.
    //
    // The second drive and the cassette recorder are not here: they connect
    // live, from the Storage menu and their right-click menus.
    static std::vector<DxuiTreeNode>  BuildNodes (const std::vector<HardwareEntry> & entries,
                                                  bool supportsMouse        = false,
                                                  bool mouseConnected       = true,
                                                  bool supportsNoSlotClock  = false,
                                                  bool noSlotClock          = true);

    // A SmartPort or hard disk card's drive row, "SCSI ID 6: Apple Hard Disk
    // 20SC (Stock hard disk.hdv)", and its real timing row. Exposed for unit
    // tests.
    static std::wstring  MakeDriveLabel    (const HardwareEntry & entry, size_t port);
    static std::wstring  MakeTimingLabel   (const HardwareEntry & entry, size_t port);
    static std::wstring  MakeFirmwareLabel (const HardwareEntry & entry);
    static void          AddDriveRows      (const HardwareEntry & entry, DxuiTreeNode & slotRow, size_t entryIndex = 0);

    // The Apple ///'s joystick port choices, "None" then the players, the
    // choice `device` selects on port `port` (0 for A), and the device a
    // choice writes, empty for the port's default. Exposed for unit tests.
    static std::vector<std::wstring>  MakeJoystickChoices ();
    static int                        GetJoystickChoice   (const std::string & device, size_t port);
    static std::string                MakeJoystickDevice  (int choice, size_t port);

    // Pure helpers: the Apple ///'s external drive choices, "None" then the
    // counts, and its ProFile placements, in SettingsProFilePlacement order.
    // Exposed for unit tests.
    static std::vector<std::wstring>  MakeProFileChoices ();

    // The CPU speed choices for a CPU clock in Hz, in SettingsSpeedMode order.
    static std::vector<std::wstring>  MakeSpeedChoices   (uint32_t cpuClockHz);

    static constexpr int  kJoystickPortCount = 2;

private:
    static RECT                    MakeRect            (int l, int t, int w, int h);
    static DxuiTreeCapabilityFlag  MapFlag             (CapabilityFlag flag);
    static std::wstring            Widen               (const std::string & narrow);
    void                           RefreshMachineItems ();
    void                           RebuildBanked       (SettingsPanelState & state);
    void                           RebuildJoysticks    (SettingsPanelState & state);
    void                           RelayoutRows        ();
    int                            PlaceJoystickRows   (int x, int controlsX, int y, int labelWidth, int dropWidth, int rowHeight, int sectionGap);
    int                            PlaceBankedRows     (int x, int controlsX, int y, int labelWidth, int dropWidth, int rowHeight, int sectionGap);
    void                           RebuildInterlace    (SettingsPanelState & state);
    void                           RebuildMemory       (SettingsPanelState & state);
    void                           RebuildZRam         (SettingsPanelState & state);
    void                           RebuildZRamSizes    (SettingsPanelState & state);
    void                           RebuildRunningCards ();
    int                            LayoutRunningNotice (int x, int y, int right);
    int                            LayoutRunningCards  (int x, int y, int right);
    uint32_t                       GetCpuClockHz       () const;
    void                           ShowClockSpeeds     ();

    IDxuiTextRenderer  * GetMeasuringRenderer() const;
    // The spec block is CPU / Clock / Memory-header (3 fixed rows) + N dynamic
    // memory-region rows (one per region). The machine identity is shown by the
    // dropdown above, so no read-only "Machine:" spec row. Cap the memory rows
    // so layout doesn't reallocate each rebuild.
    static constexpr size_t              kFixedInfoRowCount = 3;
    static constexpr size_t              kMaxMemoryRows     = 8;
    static constexpr size_t              kInfoRowCount      = kFixedInfoRowCount + kMaxMemoryRows;

    SettingsPanelState                 * m_state              = nullptr;
    std::vector<std::string>             m_machines;
    std::vector<std::wstring>            m_machineDisplayNames;
    std::set<std::string>                m_editedMachines;
    int                                  m_activeMachineIndex = -1;
    MachineSelectFn                      m_onMachineSelected;
    std::function<bool()>                m_onEmulationDiskNeeded;

    DxuiLabel                            m_machineLabel;
    DxuiLabel                            m_speedLabel;
    DxuiComboBox                         m_machineDropdown;
    DxuiComboBox                         m_speed;
    DxuiLabel                            m_acceleratorLabel;
    DxuiToggle                           m_accelerator;
    bool                                 m_showAccelerator = false;

    std::array<DxuiLabel, kInfoRowCount>  m_infoLabels;
    std::array<DxuiLabel, kInfoRowCount>  m_infoValues;
    std::array<DxuiLabel, kInfoRowCount>  m_infoExtras;
    size_t                                m_memoryRowsInUse = 0;
    int                                   m_infoTop         = 0;
    int                                   m_rowHeight       = 0;
    int                                   m_sectionGap      = 0;
    RECT                                  m_baseRect        = {};
    DxuiDpiScaler                         m_scaler;
    DxuiTreeView                          m_tree;
    DxuiHwndSource                      * m_popupHost       = nullptr;

    // The Apple ///'s joystick ports.
    std::function<void()>                                    m_onLayoutChanged;
    std::array<DxuiLabel, kJoystickPortCount>                m_joystickLabels;
    std::array<DxuiComboBox, kJoystickPortCount>             m_joystickDropdowns;
    bool                                                     m_showJoysticks  = false;

    // The Apple ///'s memory size, on the Memory row, its external drives and
    // where its ProFile is drawn.
    DxuiComboBox                                             m_memorySizeDropdown;
    DxuiLabel                                                m_proFileLabel;
    DxuiComboBox                                             m_proFileDropdown;
    DxuiLabel                                                m_emulationLabel;
    DxuiComboBox                                             m_emulationDropdown;
    bool                                                     m_showBanked  = false;

    // The Apple /// Plus's text interlace switch, on that machine only.
    DxuiCheckbox                                             m_interlace;
    bool                                                     m_showInterlace = false;

    std::string                                              m_runningMachineId;
    std::wstring                                             m_runningNoticeText;
    std::wstring                                             m_runningMachineName;
    std::vector<MachineCardChange>                           m_runningChanges;
    DxuiInfoBar                                              m_runningNotice;
    std::array<DxuiLabel, kMaxRunningCardRows>               m_runningRows;
    std::array<DxuiInfoTip, kMaxRunningCardRows>             m_runningTips;
    size_t                                                   m_runningRowsInUse     = 0;
    bool                                                     m_isRunningNoticeShown = false;

    // The //c's memory expansion size: none, then each size.
    DxuiLabel                                                m_memoryLabel;
    DxuiComboBox                                             m_memoryDropdown;
    bool                                                     m_showMemory = false;

    // The //c's Z-RAM board, and its size while a board is selected.
    DxuiLabel                                                m_zramLabel;
    DxuiComboBox                                             m_zramDropdown;
    bool                                                     m_showZRam     = false;
    DxuiLabel                                                m_zramSizeLabel;
    DxuiComboBox                                             m_zramSizeDropdown;
    bool                                                     m_showZRamSize = false;

};
