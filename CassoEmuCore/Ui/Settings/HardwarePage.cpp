#include "Pch.h"

#include "HardwarePage.h"
#include "SettingsInfoTip.h"

#include "Core/MachineConfig.h"
#include "Core/UnicodeSymbols.h"
#include "Ui/Chrome/EmulatorCommands.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/StockHardDiskImage.h"
#include "Devices/SerialPortDevice.h"
#include "Controllers/PlayerModeRules.h"
#include "Machines/Apple2/Apple2c/ZRam.h"
#include "Machines/Apple2/Common/MemoryExpansionCard.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Anonymous helpers
//
////////////////////////////////////////////////////////////////////////////////

static constexpr int     s_kPagePadDp        = 16;        // matches Disk / Display / Theme pages
static constexpr int     s_kInfoLabelWidthDp = 140;
static constexpr int     s_kInfoRowHeightDp  = 28;
static constexpr int     s_kInfoValueGapDp   = 8;
static constexpr int     s_kBigSectionGapDp  = 14;
static constexpr int     s_kDropdownWidthDp  = 300;
static constexpr size_t  s_kCpuRow           = 0;
static constexpr size_t  s_kClockRow         = 1;
static constexpr size_t  s_kMemoryRow        = 2;

// Label of the synthetic Hardware-tree node for the //c mouse peripheral.
// Not backed by a HardwareEntry, so the tree's toggle handler matches this
// label to route it to SetMouseConnected instead of SetHardwareEnabled.
static constexpr wchar_t s_kMouseLabel[]         = L"Mouse";

// Label of the synthetic node for the no-slot clock, routed to SetNoSlotClock.
static constexpr wchar_t s_kNoSlotClockLabel[]    = L"No-slot clock";

//  The Z-RAM list's choices, in order.
struct ZRamChoice
{
    ZRam::Model      model;
    const wchar_t  * pszLabel;
};



static constexpr ZRamChoice  s_kZRamChoices[] =
{
    { ZRam::Model::kNone,   L"None"                               },
    { ZRam::Model::kZRam2,  L"Z-RAM II (memory, Z80)"             },
    { ZRam::Model::kUltra1, L"Z-RAM Ultra 1 (memory)"             },
    { ZRam::Model::kUltra2, L"Z-RAM Ultra 2 (memory, clock)"      },
    { ZRam::Model::kUltra3, L"Z-RAM Ultra 3 (memory, clock, Z80)" },
};





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::MakeRect
//
////////////////////////////////////////////////////////////////////////////////

RECT HardwarePage::MakeRect (int l, int t, int w, int h)
{
    RECT  rc = { l, t, l + w, t + h };



    return rc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::MapFlag
//
////////////////////////////////////////////////////////////////////////////////

DxuiTreeCapabilityFlag HardwarePage::MapFlag (CapabilityFlag flag)
{
    // Required is the safe default for an unmapped flag: it shows the row
    // without offering a toggle the machine may not support.
    DxuiTreeCapabilityFlag  mapped = DxuiTreeCapabilityFlag::Required;



    switch (flag)
    {
        case CapabilityFlag::Optional:        mapped = DxuiTreeCapabilityFlag::Optional;       break;
        case CapabilityFlag::Required:        mapped = DxuiTreeCapabilityFlag::Required;       break;
        case CapabilityFlag::PlatformLocked:  mapped = DxuiTreeCapabilityFlag::PlatformLocked; break;
    }

    return mapped;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::Widen
//
////////////////////////////////////////////////////////////////////////////////

std::wstring HardwarePage::Widen (const std::string & narrow)
{
    return TextEncoding::Utf8ToWide (narrow);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::HardwarePage
//
//  Registers each member widget into the page's child list via Adopt so
//  they participate in the IDxuiControl tree (Bounds, Visible, focus, parent
//  pointers). The widgets remain HardwarePage-owned members; Adopt is
//  non-owning. Layout positioning stays in SetRect() below because the
//  layout does things DxuiFormLayout cannot model (memory rows packed
//  three-wide across one row, sub-row layout under the Memory: header).
//
////////////////////////////////////////////////////////////////////////////////

HardwarePage::HardwarePage(std::wstring title)
    : DxuiPropertyPage (std::move (title))
{
    size_t  i = 0;



    Adopt (m_machineLabel);
    Adopt (m_speedLabel);
    Adopt (m_machineDropdown);
    Adopt (m_speed);
    Adopt (m_acceleratorLabel);
    Adopt (m_accelerator);

    for (i = 0; i < kInfoRowCount; ++i)
    {
        Adopt (m_infoLabels[i]);
        Adopt (m_infoValues[i]);
        Adopt (m_infoExtras[i]);
    }

    Adopt (m_tree);

    // Set once, not in Rebuild: a pick rebuilds this page from inside the
    // callback, and replacing the callback there would destroy it while it
    // runs.
    m_machineDropdown.SetSelect ([this] (int idx)
    {
        if (idx >= 0 && idx < (int) m_machines.size())
        {
            m_activeMachineIndex = idx;
            if (m_onMachineSelected)
            {
                m_onMachineSelected (m_machines[(size_t) idx]);
            }
        }
    });


    for (i = 0; i < (size_t) kJoystickPortCount; ++i)
    {
        Adopt (m_joystickLabels[i]);
        Adopt (m_joystickDropdowns[i]);
    }

    Adopt (m_memorySizeDropdown);
    Adopt (m_proFileLabel);
    Adopt (m_proFileDropdown);
    Adopt (m_emulationLabel);
    Adopt (m_emulationDropdown);
    Adopt (m_interlace);

    m_runningNotice.SetSeverity (DxuiInfoBar::Severity::Warning);
    Adopt (m_runningNotice);

    for (DxuiLabel & row : m_runningRows)
    {
        Adopt (row);
    }

    for (DxuiInfoTip & tip : m_runningTips)
    {
        Adopt (tip);
    }

    Adopt (m_memoryLabel);
    Adopt (m_memoryDropdown);
    Adopt (m_zramLabel);
    Adopt (m_zramDropdown);
    Adopt (m_zramSizeLabel);
    Adopt (m_zramSizeDropdown);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::SetMachineList
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::SetMachineList (std::vector<std::string>  machineIds,
                                   std::vector<std::wstring> displayNames,
                                   int                       activeIndex)
{
    m_machines           = std::move (machineIds);
    m_activeMachineIndex = activeIndex;

    if (displayNames.size() != m_machines.size())
    {
        // Caller mismatch — fall back to ids as labels.
        displayNames.clear();
        for (const std::string & id : m_machines)
        {
            displayNames.emplace_back (id.begin(), id.end());
        }
    }

    m_machineDisplayNames = displayNames;
    m_editedMachines.clear();

    RefreshMachineItems();
    m_machineDropdown.SetSelected (m_activeMachineIndex);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::SelectMachine
//
//  Select a machine in the dropdown without calling the machine-selected
//  callback, for a pick that is taken back.
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::SelectMachine (const std::string & machineId)
{
    auto  found = std::find (m_machines.begin(), m_machines.end(), machineId);



    if (found != m_machines.end())
    {
        m_activeMachineIndex = (int) (found - m_machines.begin());
        m_machineDropdown.SetSelected (m_activeMachineIndex);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::SetEditedMachines
//
//  Called on every dialog tick, so the items are set only when the set of
//  edited machines changes. The selected item doesn't change.
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::SetEditedMachines (const std::set<std::string> & machineIds)
{
    if (machineIds != m_editedMachines)
    {
        m_editedMachines = machineIds;
        RefreshMachineItems();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::RefreshMachineItems
//
//  Sets the dropdown's text for every machine. The selection doesn't change.
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::RefreshMachineItems()
{
    std::vector<std::wstring>  labels;
    int                        selected  = m_machineDropdown.GetSelectedIndex();
    size_t                     i         = 0;
    bool                       isRunning = false;
    bool                       isEdited  = false;



    for (i = 0; i < m_machines.size(); ++i)
    {
        isRunning = m_machines[i] == m_runningMachineId;
        isEdited  = m_editedMachines.contains (m_machines[i]);
        labels.push_back (MakeMachineListLabel (m_machineDisplayNames[i], isRunning, isEdited));
    }

    m_machineDropdown.SetItems    (labels);
    m_machineDropdown.SetSelected (selected);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::MakeMachineListLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring HardwarePage::MakeMachineListLabel (const std::wstring & displayName, bool isRunning, bool isEdited)
{
    std::wstring  label = displayName;



    if (isRunning && isEdited)
    {
        label += L" (running, unsaved)";
    }
    else if (isRunning)
    {
        label += L" (running)";
    }
    else if (isEdited)
    {
        label += L" (unsaved)";
    }

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::Layout
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::Layout (const RECT & rect, const DxuiDpiScaler & scaler)
{
    SetRect (rect, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::SetRect
//
//  Lays out the page: the machine and speed selectors, the read-only spec
//  block, and the hardware tree below them.
//
//  The spec block has TWO row shapes, and that is what most of this function
//  is about. Fixed rows -- CPU, clock, memory -- are label plus value across
//  the page width. Memory sub-rows are a three-column breakdown (name, size,
//  address range) indented under the Memory header, whose own value column
//  carries the total.
//
//  Sub-rows are positioned from the memory header's index plus one rather than
//  from the running y, so the breakdown stays anchored to its header no matter
//  how many regions there are.
//
//  The name column is sized for the longest region label ("RAM (main,
//  bank-switched)") so it never wraps; the size and address columns are placed
//  relative to it, so widening the name shifts them rather than overlapping.
//
//  Layout state -- base rect, row height, gap, scaler -- is cached because the
//  page relayouts itself when the tree grows or shrinks and must reproduce
//  exactly this geometry without being called again.
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::SetRect (const RECT & rect, const DxuiDpiScaler & scaler)
{
    int     pad        = scaler.ToPx (s_kPagePadDp);
    int     labelWidth = scaler.ToPx (s_kInfoLabelWidthDp);
    int     rowHeight  = scaler.ToPx (s_kInfoRowHeightDp);
    int     valueGap   = scaler.ToPx (s_kInfoValueGapDp);
    int     sectionGap = scaler.ToPx (s_kBigSectionGapDp);
    int     dropWidth  = scaler.ToPx (s_kDropdownWidthDp);
    int     x          = rect.left + pad;
    int     controlsX  = x + labelWidth;
    int     valueX     = x + labelWidth + valueGap;
    int     y          = rect.top + pad;
    size_t  i          = 0;
    RECT    treeRect   = rect;



    m_baseRect   = rect;
    m_rowHeight  = rowHeight;
    m_sectionGap = sectionGap;
    m_scaler     = scaler;

    // The running cards' infobar is above everything else on the page.
    y = LayoutRunningNotice (x, y, rect.right);

    // Machine + CPU-speed selectors above the read-only spec block.
    m_machineLabel.SetRect (MakeRect (x, y, labelWidth, rowHeight));
    m_machineLabel.SetText (L"Machine:");
    m_machineDropdown.SetRect (MakeRect (controlsX, y, dropWidth, rowHeight));
    y += rowHeight + sectionGap;

    m_speedLabel.SetRect (MakeRect (x, y, labelWidth, rowHeight));
    m_speedLabel.SetText (L"CPU speed:");
    m_speed.SetRect  (MakeRect (controlsX, y, dropWidth, rowHeight));
    m_speed.SetItems (MakeSpeedChoices (GetCpuClockHz()));
    y += rowHeight + sectionGap;

    // The //c Plus's accelerator, below the speed. The label column has the
    // words, so the toggle's label is only its accessible name.
    m_acceleratorLabel.SetText    (L"4 MHz accelerator:");
    m_acceleratorLabel.SetVisible (m_showAccelerator);
    m_accelerator.SetLabel        (L"4 MHz accelerator");
    m_accelerator.SetLabelVisible (false);
    m_accelerator.SetVisible      (m_showAccelerator);

    if (m_showAccelerator)
    {
        m_acceleratorLabel.SetRect (MakeRect (x, y, labelWidth, rowHeight));
        m_accelerator.SetRect      (MakeRect (controlsX, y, dropWidth, rowHeight));
        y += rowHeight + sectionGap;
    }

    m_acceleratorLabel.Layout (m_acceleratorLabel.GetBounds(), scaler);
    m_accelerator.Layout      (m_accelerator.GetBounds(), scaler);

    y = PlaceJoystickRows (x, controlsX, y, labelWidth, dropWidth, rowHeight, sectionGap);
    y = PlaceBankedRows   (x, controlsX, y, labelWidth, dropWidth, rowHeight, sectionGap);

    // The Apple /// Plus's text interlace switch.
    m_interlace.SetLabel           (L"Text interlace");
    m_interlace.SetSingleLineLabel (true);
    m_interlace.SetVisible         (m_showInterlace);

    if (m_showInterlace)
    {
        m_interlace.SetRect (MakeRect (controlsX, y, dropWidth, rowHeight));
        y += rowHeight + sectionGap;
    }

    m_interlace.Layout (m_interlace.GetBounds(), scaler);

    // A //c's memory expansion.
    m_memoryLabel.SetText       (L"Memory expansion:");
    m_memoryLabel.SetVisible    (m_showMemory);
    m_memoryDropdown.SetVisible (m_showMemory);
    m_memoryLabel.Layout        (m_memoryLabel.GetBounds(), scaler);
    m_memoryDropdown.Layout     (m_memoryDropdown.GetBounds(), scaler);

    if (m_showMemory)
    {
        m_memoryLabel.SetRect    (MakeRect (x, y, labelWidth, rowHeight));
        m_memoryDropdown.SetRect (MakeRect (controlsX, y, dropWidth, rowHeight));
        y += rowHeight + sectionGap;
    }

    // A //c's Z-RAM, in a box wide enough for its longest choice, and its size.
    m_zramLabel.SetText           (L"Z-RAM:");
    m_zramLabel.SetVisible        (m_showZRam);
    m_zramDropdown.SetVisible     (m_showZRam);
    m_zramLabel.Layout            (m_zramLabel.GetBounds(), scaler);
    m_zramDropdown.Layout         (m_zramDropdown.GetBounds(), scaler);
    m_zramSizeLabel.SetText       (L"Z-RAM size:");
    m_zramSizeLabel.SetVisible    (m_showZRamSize);
    m_zramSizeDropdown.SetVisible (m_showZRamSize);
    m_zramSizeLabel.Layout        (m_zramSizeLabel.GetBounds(), scaler);
    m_zramSizeDropdown.Layout     (m_zramSizeDropdown.GetBounds(), scaler);

    if (m_showZRam)
    {
        m_zramLabel.SetRect    (MakeRect (x, y, labelWidth, rowHeight));
        m_zramDropdown.SetRect (MakeRect (controlsX, y, std::max (dropWidth, m_zramDropdown.GetWidthForItemsPx()), rowHeight));
        y += rowHeight + sectionGap;
    }

    if (m_showZRamSize)
    {
        m_zramSizeLabel.SetRect    (MakeRect (x, y, labelWidth, rowHeight));
        m_zramSizeDropdown.SetRect (MakeRect (controlsX, y, dropWidth, rowHeight));
        y += rowHeight + sectionGap;
    }

    // Hardware spec block starts below the selectors.
    m_infoTop = y;

    // CPU is a heading over the clock speed and memory rows. It has no value.
    m_infoLabels[s_kCpuRow].SetText     (L"CPU");
    m_infoLabels[s_kCpuRow].SetTextRole (DxuiTextRole::Heading);
    m_infoValues[s_kCpuRow].SetVisible  (false);

    m_infoLabels[s_kClockRow].SetText  (L"Clock speed:");
    m_infoLabels[s_kMemoryRow].SetText (L"Memory:");

    for (i = 0; i < kInfoRowCount; ++i)
    {
        if (i >= kFixedInfoRowCount)
        {
            // Memory sub-rows stack UNDER the "Memory:" header, which now
            // carries the RAM total ("128K RAM") in its value column. So the
            // per-region breakdown starts one row below the header (+1). The
            // name column is wide enough for the longest region label
            // ("RAM (main, bank-switched)") to stay on one line -- there is
            // ample dialog margin to the right, and the size/addr columns are
            // positioned relative to it.
            int  nameW    = scaler.ToPx (200);
            int  sizeW    = scaler.ToPx (55);
            int  addrW    = scaler.ToPx (130);
            int  subIndex = (int) (i - kFixedInfoRowCount);
            int  rowY     = m_infoTop + ((int) s_kMemoryRow + 1 + subIndex) * rowHeight;

            m_infoLabels[i].SetRect (MakeRect (valueX,                 rowY, nameW, rowHeight));
            m_infoValues[i].SetRect (MakeRect (valueX + nameW,         rowY, sizeW, rowHeight));
            m_infoExtras[i].SetRect (MakeRect (valueX + nameW + sizeW, rowY, addrW, rowHeight));
        }
        else
        {
            m_infoLabels[i].SetRect (MakeRect (x, y, labelWidth, rowHeight));
            m_infoValues[i].SetRect (MakeRect (valueX, y, rect.right - valueX, rowHeight));
            m_infoExtras[i].SetRect (MakeRect (rect.right, y, 0, rowHeight));
            y += rowHeight;
        }

        m_infoLabels[i].Layout (m_infoLabels[i].GetBounds(), scaler);
        m_infoValues[i].Layout (m_infoValues[i].GetBounds(), scaler);
        m_infoExtras[i].Layout (m_infoExtras[i].GetBounds(), scaler);
    }

    // The Apple ///'s memory size is chosen on the Memory row itself.
    m_memorySizeDropdown.SetVisible (m_showBanked);
    m_memorySizeDropdown.SetRect    (MakeRect (controlsX, m_infoTop + (int) s_kMemoryRow * rowHeight, dropWidth, rowHeight));
    m_memorySizeDropdown.Layout     (m_memorySizeDropdown.GetBounds(), scaler);

    // y now sits one row PAST the Memory header (which holds the RAM total).
    // Every region row stacks below that header now, so bump down by the full
    // region count to clear them before the device tree.
    if (m_memoryRowsInUse > 0)
    {
        y += (int) m_memoryRowsInUse * rowHeight;
    }

    y = LayoutRunningCards (x, y, rect.right - pad);

    treeRect.left = x;
    treeRect.top  = y + sectionGap;
    m_tree.SetRect (treeRect);
    m_tree.Layout (m_tree.GetBounds(), scaler);

    m_machineLabel.Layout (m_machineLabel.GetBounds(), scaler);
    m_speedLabel.Layout (m_speedLabel.GetBounds(), scaler);
    m_machineDropdown.Layout (m_machineDropdown.GetBounds(), scaler);
    m_speed.Layout (m_speed.GetBounds(), scaler);

    // Mirror the page's footprint into the IDxuiControl tree so future
    // centralized walks see this page as a panel covering `rect`.
    DxuiPanel::SetBounds (rect);

    // The tree is given the rest of the page, so its rows, not its rect, are
    // where the content ends.
    SetContentHeightPx (treeRect.top + m_tree.GetVisibleCount() * m_tree.GetRowHeight() + pad - rect.top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::SetState
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::SetState (SettingsPanelState * state)
{
    m_state = state;
    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::SetPopupHost
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::SetPopupHost (DxuiHwndSource * host)
{
    m_popupHost = host;

    m_machineDropdown.SetPopupHost (host);
    m_speed.SetPopupHost           (host);

    for (DxuiComboBox & dropdown : m_joystickDropdowns)
    {
        dropdown.SetPopupHost (host);
    }

    m_memorySizeDropdown.SetPopupHost (host);
    m_proFileDropdown.SetPopupHost    (host);
    m_emulationDropdown.SetPopupHost  (host);
    m_memoryDropdown.SetPopupHost     (host);
    m_zramDropdown.SetPopupHost       (host);
    m_zramSizeDropdown.SetPopupHost   (host);

    for (DxuiInfoTip & tip : m_runningTips)
    {
        tip.SetPopupHost (host);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::MakeSpeedChoices
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> HardwarePage::MakeSpeedChoices (uint32_t cpuClockHz)
{
    return { EmulatorCommands::FormatMhz (cpuClockHz, 1),
             EmulatorCommands::FormatMhz (cpuClockHz, 2),
             std::wstring (L"Maximum (full afterburner ") + s_kpszRocket + L")" };
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::GetCpuClockHz
//
//  The selected machine's CPU clock, or a 1 MHz Apple II's before a machine
//  with one is loaded. With the accelerator turned off it is the machine's
//  clock.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t HardwarePage::GetCpuClockHz() const
{
    uint32_t  clockHz = (m_state != nullptr) ? m_state->GetMachineInfo().GetCpuClockHz() : 0;



    if (m_state != nullptr && m_state->IsAcceleratorAvailable() && !m_state->GetPrefs().accelerator)
    {
        clockHz = m_state->GetMachineInfo().clockSpeed;
    }


    return (clockHz != 0) ? clockHz : kAppleCpuClock;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::GetMemoryTotalText
//
////////////////////////////////////////////////////////////////////////////////

const std::wstring & HardwarePage::GetMemoryTotalText() const
{
    return m_infoValues[s_kMemoryRow].GetText();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::ShowClockSpeeds
//
//  The speed choices and the clock row, both of which follow the accelerator
//  toggle.
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::ShowClockSpeeds()
{
    std::wstring  hz = std::to_wstring (GetCpuClockHz());
    int           i  = (int) hz.size() - 3;



    // Comma-grouped, "1,020,484 Hz", built by hand since the "L" format flag
    // requires a locale.
    while (i > 0)
    {
        hz.insert ((size_t) i, L",");
        i -= 3;
    }

    m_speed.SetItems    (MakeSpeedChoices (GetCpuClockHz()));
    m_speed.SetSelected ((int) m_state->GetPrefs().speedMode);

    m_infoValues[s_kClockRow].SetText (hz + L" Hz");
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::ShowMemoryTotal
//
//  The RAM total on the Memory line, or none beside the Apple ///'s size
//  dropdown. It changes with the auxiliary card and the Z-RAM.
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::ShowMemoryTotal()
{
    if (m_state != nullptr)
    {
        m_infoValues[s_kMemoryRow].SetText (m_showBanked ? std::wstring() : m_state->GetRamSummary());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::Rebuild
//
//  Sync the machine + speed selectors to the state, then walk the state's
//  hardware list and rebuild the tree-view nodes. Hook the tree's toggle
//  callback through to `SettingsPanelState::SetHardwareEnabled` so user
//  toggles route back into the canonical state-machine.
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::Rebuild()
{
    std::vector<HardwareEntry>    entries;
    std::vector<DxuiTreeNode>     nodes;
    SettingsPanelState          * state   = m_state;
    const SettingsMachineInfo   * info    = nullptr;



    if (state != nullptr)
    {
        size_t  rowsInUse = 0;
        size_t  i         = 0;

        // Machine + CPU-speed selectors.
        m_speed.SetItems              (MakeSpeedChoices (GetCpuClockHz()));
        m_speed.SetSelected           ((int) state->GetPrefs().speedMode);
        m_machineDropdown.SetSelected (m_activeMachineIndex);

        m_speed.SetSelect ([state] (int idx) { state->SetSpeedMode ((SettingsSpeedMode) idx); });

        info    = &state->GetMachineInfo();
        entries = state->GetHardware();

        m_accelerator.SetChecked  (state->GetPrefs().accelerator);
        m_accelerator.SetOnChange ([this, state] (bool checked)
        {
            state->SetAccelerator (checked);
            ShowClockSpeeds();
        });

        if (m_showAccelerator != state->IsAcceleratorAvailable())
        {
            m_showAccelerator = state->IsAcceleratorAvailable();
            SetRect (m_baseRect, m_scaler);
        }

        RebuildJoysticks   (*state);
        RebuildBanked      (*state);
        RebuildInterlace   (*state);
        RebuildRunningCards();
        RebuildMemory      (*state);
        RebuildZRam        (*state);

        ShowClockSpeeds();
        ShowMemoryTotal();

        // The total is all the page lists of memory; the regions, main and
        // auxiliary RAM, ROM and the banks, are the debugger's.
        rowsInUse = 0;
        for (i = 0; i < kMaxMemoryRows; ++i)
        {
            size_t  slotIdx = kFixedInfoRowCount + i;

            m_infoLabels[slotIdx].SetText (L"");
            m_infoValues[slotIdx].SetText (L"");
            m_infoExtras[slotIdx].SetText (L"");
        }

        if (rowsInUse != m_memoryRowsInUse)
        {
            m_memoryRowsInUse = rowsInUse;
            // Re-run layout with the new row count so the tree shifts down to
            // make space. Only fires when the count changes.
            SetRect (m_baseRect, m_scaler);
        }
    }

    {
        // The //c is the machine with a mouse port; supportsExternalDrive is
        // the flag that distinguishes it.
        bool  supportsMouse  = (info != nullptr) && info->supportsExternalDrive;
        bool  mouseConnected = (state == nullptr) || state->GetPrefs().mouseConnected;
        bool  hasClockRow    = (state != nullptr) && state->IsNoSlotClockAvailable();
        bool  clockOn        = (state == nullptr) || state->GetPrefs().noSlotClock;

        // On a machine with slots, the cards are on the Slots tab.
        if (info != nullptr && !info->supportsExternalDrive)
        {
            std::erase_if (entries, [] (const HardwareEntry & e) { return e.kind == HardwareEntryKind::Slot; });
        }

        nodes = BuildNodes (entries, supportsMouse, mouseConnected, hasClockRow, clockOn);
    }

    m_tree.SetNodes (std::move (nodes));

    m_tree.SetOnToggle ([this, state] (const std::wstring & label, bool checked)
    {
        size_t  i = 0;

        if (state == nullptr)
        {
            return;
        }

        // The synthetic mouse node is not a HardwareEntry -- it is a live UI
        // pref, so route it to SetMouseConnected (no reset) rather than the
        // hardware-enable path.
        if (label == s_kMouseLabel)
        {
            state->SetMouseConnected (checked);
            return;
        }

        // The no-slot clock is a machine-document setting, applied at the
        // next restart, so it too is not a HardwareEntry.
        if (label == s_kNoSlotClockLabel)
        {
            state->SetNoSlotClock (checked);
            return;
        }

        for (i = 0; i < state->GetHardware().size(); ++i)
        {
            const HardwareEntry  & entry = state->GetHardware()[i];

            if (label == MakeFirmwareLabel (entry))
            {
                HRESULT  hr = state->SetCassoFirmware (i, checked);

                IGNORE_RETURN_VALUE (hr, S_OK);
                return;
            }

            for (size_t port = 0; port < entry.ports.size(); ++port)
            {
                if (label == MakeTimingLabel (entry, port))
                {
                    HRESULT  hr = state->SetPortRealTiming (i, port, checked);

                    IGNORE_RETURN_VALUE (hr, S_OK);
                    return;
                }
            }
        }

        for (i = 0; i < state->GetHardware().size(); ++i)
        {
            std::wstring  candidate = Widen (state->GetHardware()[i].displayName);

            if (candidate == label)
            {
                HRESULT  hr = state->SetHardwareEnabled (i, checked);

                IGNORE_RETURN_VALUE (hr, S_OK);

                return;
            }
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::BuildNodes
//
//  Projects the machine's hardware entries into the tree the page displays:
//  internal devices and slots, each under its own group.
//
//  An EMPTY group is omitted entirely rather than shown with no children. A
//  //c has no slots at all, and a "Slots" heading with nothing under it reads
//  as a bug rather than as an accurate description of the machine.
//
//  The group rows themselves are marked Required so they cannot be unchecked.
//  They are organizational headings, not devices; letting one be toggled would
//  imply the machine could have its internal devices removed as a set.
//
//  Groups start EXPANDED, since the whole point of the page is seeing what the
//  machine has -- a collapsed tree would hide it behind two clicks.
//
//  Each row carries its lock reason through to the tree, so the UI can explain
//  why a platform-locked device cannot be removed instead of merely showing it
//  grayed.
//
//  Written as a static function over plain entries so the projection is
//  unit-testable without a page, a window, or a machine.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiTreeNode> HardwarePage::BuildNodes (const std::vector<HardwareEntry> & entries,
                                                    bool supportsMouse,
                                                    bool mouseConnected,
                                                    bool supportsNoSlotClock,
                                                    bool noSlotClock)
{
    std::vector<DxuiTreeNode>  out;
    DxuiTreeNode               internalGroup;
    DxuiTreeNode               slotsGroup;
    size_t                     i             = 0;
    bool                       anyInternal   = false;
    bool                       anySlot       = false;



    internalGroup.label          = L"Internal devices";
    internalGroup.capabilityFlag = DxuiTreeCapabilityFlag::Required;
    internalGroup.checked        = true;
    internalGroup.expanded       = true;

    slotsGroup.label             = L"Slots";
    slotsGroup.capabilityFlag    = DxuiTreeCapabilityFlag::Required;
    slotsGroup.checked           = true;
    slotsGroup.expanded          = true;

    for (i = 0; i < entries.size(); ++i)
    {
        const HardwareEntry  & e   = entries[i];
        DxuiTreeNode           row;

        // A card taken out of its slot in this visit is not listed.
        if (e.kind == HardwareEntryKind::Slot && e.type.empty() && e.displayName.empty())
        {
            continue;
        }

        row.id             = std::format (L"entry:{}", i);
        row.label          = Widen (e.displayName);
        row.lockReason     = Widen (e.lockReason);
        row.capabilityFlag = MapFlag (e.capability);
        row.checked        = e.enabled;
        row.expanded       = true;

        AddDriveRows (e, row, i);

        if (e.kind == HardwareEntryKind::InternalDevice)
        {
            internalGroup.children.push_back (std::move (row));
            anyInternal = true;
        }
        else
        {
            slotsGroup.children.push_back (std::move (row));
            anySlot = true;
        }
    }

    if (anyInternal)
    {
        out.push_back (std::move (internalGroup));
    }

    if (anySlot)
    {
        out.push_back (std::move (slotsGroup));
    }

    // //c mouse peripheral: a top-level checkable leaf, connectable and
    // connected by default. Unlike the hardware rows this is not a config
    // device -- toggling it is a live change, so the tree's OnToggle routes
    // this label specially.
    if (supportsMouse)
    {
        DxuiTreeNode  mouse;

        mouse.label          = s_kMouseLabel;
        mouse.capabilityFlag = DxuiTreeCapabilityFlag::Optional;
        mouse.checked        = mouseConnected;
        mouse.expanded       = false;   // leaf: no children, no twisty
        out.push_back (std::move (mouse));
    }

    // The no-slot clock: a top-level checkable leaf on a machine with the MMU
    // device. Toggling it changes the machine document, and the machine is
    // rebuilt at the next restart.
    if (supportsNoSlotClock)
    {
        DxuiTreeNode  clock;

        clock.label          = s_kNoSlotClockLabel;
        clock.capabilityFlag = DxuiTreeCapabilityFlag::Optional;
        clock.checked        = noSlotClock;
        clock.expanded       = false;
        out.push_back (std::move (clock));
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::AddDriveRows
//
//  A SmartPort or hard disk card's drives, as rows under its slot row, each
//  with its image; a hard disk has a real timing row under it. The drive
//  rows cannot be unchecked: a drive is removed by emptying its port.
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::AddDriveRows (const HardwareEntry & entry, DxuiTreeNode & slotRow, size_t entryIndex)
{
    const BlockCardSpec  * card = BlockDeviceCatalog::FindPortCard (entry.type);



    if (card == nullptr)
    {
        return;
    }

    if (card->hasCassoFirmware)
    {
        DxuiTreeNode  firmware;



        firmware.label          = MakeFirmwareLabel (entry);
        firmware.capabilityFlag = DxuiTreeCapabilityFlag::Optional;
        firmware.checked        = entry.cassoFirmware;
        firmware.expanded       = false;
        firmware.lockReason     = L"Casso's firmware copies each block straight into memory, much faster than Apple's ROM. Casso uses it whenever Apple's ROM for the card isn't installed.";

        slotRow.children.push_back (std::move (firmware));
    }

    for (size_t port = 0; port < entry.ports.size(); ++port)
    {
        const BlockDriveSpec  * drive = BlockDeviceCatalog::FindDrive (entry.ports[port]);
        DxuiTreeNode            driveRow;



        if (drive == nullptr)
        {
            continue;
        }

        driveRow.id             = std::format (L"drive:{}:{}", entryIndex, port);
        driveRow.label          = MakeDriveLabel (entry, port);
        driveRow.capabilityFlag = DxuiTreeCapabilityFlag::Required;
        driveRow.checked        = true;
        driveRow.expanded       = true;

        if (drive->hasRealTiming)
        {
            DxuiTreeNode  timing;



            timing.label          = MakeTimingLabel (entry, port);
            timing.capabilityFlag = DxuiTreeCapabilityFlag::Optional;
            timing.checked        = port < entry.portRealTiming.size() && entry.portRealTiming[port];
            timing.expanded       = false;
            timing.lockReason     = L"The drive's spin-up and seek times, which make the firmware wait as a real drive does.";

            driveRow.children.push_back (std::move (timing));
        }

        slotRow.children.push_back (std::move (driveRow));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::MakeDriveLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring HardwarePage::MakeDriveLabel (const HardwareEntry & entry, size_t port)
{
    const BlockDriveSpec  * drive  = BlockDeviceCatalog::FindDrive (port < entry.ports.size() ? entry.ports[port] : std::string());
    std::string             image  = port < entry.portImages.size() ? entry.portImages[port] : std::string();
    std::wstring            unit   = (entry.type == kpszAppleScsiCardDevice) ? std::format (L"SCSI ID {}", port)
                                                                             : std::format (L"Drive {}", port + 1);
    std::wstring            name   = drive != nullptr ? Widen (drive->label) : std::wstring();
    std::wstring            file   = image.empty()          ? std::wstring (L"no image")
                                   : image == kpszStockImage ? Widen (StockHardDiskImage::kpszFileName)
                                                             : std::filesystem::path (Widen (image)).filename().wstring();



    return std::format (L"{}: {} ({})", unit, name, file);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::MakeFirmwareLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring HardwarePage::MakeFirmwareLabel (const HardwareEntry & entry)
{
    return std::format (L"Casso's fast firmware, slot {}", entry.slot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::MakeTimingLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring HardwarePage::MakeTimingLabel (const HardwareEntry & entry, size_t port)
{
    std::wstring  unit = (entry.type == kpszAppleScsiCardDevice) ? std::format (L"SCSI ID {}", port)
                                                                 : std::format (L"drive {}", port + 1);



    return std::format (L"Real timing, slot {} {}", entry.slot, unit);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::RebuildJoysticks
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::RebuildJoysticks (SettingsPanelState & state)
{
    bool  show = state.HasJoystickPorts();



    for (int port = 0; port < kJoystickPortCount; port++)
    {
        DxuiComboBox  & dropdown = m_joystickDropdowns[(size_t) port];

        dropdown.SetItems    (MakeJoystickChoices());
        dropdown.SetSelected (GetJoystickChoice (state.GetJoystickPortDevice (port), (size_t) port));
        dropdown.SetSelect   ([statePtr = &state, port] (int choice)
        {
            statePtr->SetJoystickPortDevice (port, MakeJoystickDevice (choice, (size_t) port));
        });
    }

    if (show != m_showJoysticks)
    {
        m_showJoysticks = show;
        RelayoutRows();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::RelayoutRows
//
//  Rows came or went, so the page is laid out again and the tab order
//  rebuilt.
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::RelayoutRows()
{
    SetRect (m_baseRect, m_scaler);

    if (m_onLayoutChanged)
    {
        m_onLayoutChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::PlaceJoystickRows
//
//  The Apple ///'s joystick ports A and B. Returns the top of the next row.
//
////////////////////////////////////////////////////////////////////////////////

int HardwarePage::PlaceJoystickRows (int x, int controlsX, int y, int labelWidth, int dropWidth, int rowHeight, int sectionGap)
{
    static constexpr const wchar_t *  s_kpszLabels[kJoystickPortCount] = { L"Joystick port A:", L"Joystick port B:" };



    for (size_t i = 0; i < (size_t) kJoystickPortCount; i++)
    {
        m_joystickLabels[i].SetText       (s_kpszLabels[i]);
        m_joystickLabels[i].SetVisible    (m_showJoysticks);
        m_joystickDropdowns[i].SetVisible (m_showJoysticks);

        if (m_showJoysticks)
        {
            m_joystickLabels[i].SetRect    (MakeRect (x, y, labelWidth, rowHeight));
            m_joystickDropdowns[i].SetRect (MakeRect (controlsX, y, dropWidth, rowHeight));
            y += rowHeight + sectionGap;
        }

        m_joystickLabels[i].Layout    (m_joystickLabels[i].GetBounds(), m_scaler);
        m_joystickDropdowns[i].Layout (m_joystickDropdowns[i].GetBounds(), m_scaler);
    }

    return y;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::MakeJoystickChoices
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> HardwarePage::MakeJoystickChoices()
{
    return { L"None", PlayerModeRules::GetPlayerLabel (0), PlayerModeRules::GetPlayerLabel (1) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::GetJoystickChoice
//
////////////////////////////////////////////////////////////////////////////////

int HardwarePage::GetJoystickChoice (const std::string & device, size_t port)
{
    std::optional<size_t>  player = MachineConfig::GetJoystickPortPlayer (device, port);



    return player.has_value() ? (int) *player + 1 : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::MakeJoystickDevice
//
////////////////////////////////////////////////////////////////////////////////

std::string HardwarePage::MakeJoystickDevice (int choice, size_t port)
{
    std::string  device = kpszJoystickNone;



    if (choice == (int) port + 1)
    {
        device.clear();
    }
    else if (choice == 1)
    {
        device = kpszJoystickPlayer1;
    }
    else if (choice == 2)
    {
        device = kpszJoystickPlayer2;
    }

    return device;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::RebuildBanked
//
//  The Apple ///'s memory size and ProFile placement. A change in whether the
//  machine has them moves every row below, so the page is laid out again.
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::RebuildBanked (SettingsPanelState & state)
{
    const SettingsMachineInfo       & info    = state.GetMachineInfo();
    const SettingsUiPrefs           & prefs   = state.GetPrefs();
    bool                              show    = state.HasMemoryChoice();
    std::vector<std::wstring>         sizes;
    std::vector<std::wstring>         languages;
    int                               current = 0;



    for (size_t i = 0; i < info.memoryOptions.size(); i++)
    {
        sizes.push_back (Widen (info.memoryOptions[i]));

        if (info.memoryOptions[i] == prefs.memory)
        {
            current = (int) i;
        }
    }

    m_memorySizeDropdown.SetItems    (sizes);
    m_memorySizeDropdown.SetSelected (current);
    m_memorySizeDropdown.SetSelect   ([this, statePtr = &state] (int choice)
    {
        const std::vector<std::string>  & options = statePtr->GetMachineInfo().memoryOptions;

        if (choice >= 0 && choice < (int) options.size())
        {
            HRESULT  hr = statePtr->SetMemory (options[(size_t) choice]);

            IGNORE_RETURN_VALUE (hr, S_OK);
        }
    });

    m_proFileDropdown.SetItems    (MakeProFileChoices());
    m_proFileDropdown.SetSelected ((int) prefs.proFilePlacement);
    m_proFileDropdown.SetSelect   ([statePtr = &state] (int choice)
    {
        statePtr->SetProFilePlacement ((SettingsProFilePlacement) choice);
    });

    for (Apple2EmulationLanguage language : Apple2EmulationLanguages::kChoices)
    {
        languages.push_back (Apple2EmulationLanguages::GetLabel (language));
    }

    m_emulationDropdown.SetItems  (languages);
    m_emulationDropdown.SetSelect ([this] (int choice) { ChooseApple2Emulation (choice); });
    SyncApple2Emulation();

    if (show != m_showBanked)
    {
        m_showBanked = show;
        SetRect (m_baseRect, m_scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::RebuildInterlace
//
//  A change in whether the machine has the switch moves the rows below it, so
//  the page is laid out again.
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::RebuildInterlace (SettingsPanelState & state)
{
    m_interlace.SetOnChange ([statePtr = &state] (bool checked) { statePtr->SetTextInterlace (checked); });

    if (m_showInterlace != state.IsTextInterlaceAvailable())
    {
        m_showInterlace = state.IsTextInterlaceAvailable();
        RelayoutRows();
    }

    SyncInterlace();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::SyncInterlace
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::SyncInterlace()
{
    if (m_state != nullptr && m_state->IsTextInterlaceAvailable())
    {
        m_interlace.SetChecked (*m_state->GetPrefs().textInterlace);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::SyncApple2Emulation
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::SyncApple2Emulation()
{
    const Apple2EmulationLanguage  * choice = nullptr;



    if (m_state != nullptr)
    {
        choice = std::ranges::find (Apple2EmulationLanguages::kChoices, m_state->GetPrefs().apple2Emulation);
        m_emulationDropdown.SetSelected ((int) std::distance (std::begin (Apple2EmulationLanguages::kChoices), choice));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::PlaceBankedRows
//
//  The Apple ///'s ProFile placement and Apple II emulation rows, below the
//  joystick ports. Returns the top of the next row.
//
////////////////////////////////////////////////////////////////////////////////

int HardwarePage::PlaceBankedRows (int x, int controlsX, int y, int labelWidth, int dropWidth, int rowHeight, int sectionGap)
{
    m_proFileLabel.SetText       (L"ProFile placement:");
    m_proFileLabel.SetVisible    (m_showBanked);
    m_proFileDropdown.SetVisible (m_showBanked);

    if (m_showBanked)
    {
        m_proFileLabel.SetRect    (MakeRect (x, y, labelWidth, rowHeight));
        m_proFileDropdown.SetRect (MakeRect (controlsX, y, dropWidth, rowHeight));
        y += rowHeight + sectionGap;
    }

    m_proFileLabel.Layout    (m_proFileLabel.GetBounds(), m_scaler);
    m_proFileDropdown.Layout (m_proFileDropdown.GetBounds(), m_scaler);

    m_emulationLabel.SetText        (L"Apple II emulation:");
    m_emulationLabel.SetVisible     (m_showBanked);
    m_emulationDropdown.SetVisible  (m_showBanked);

    if (m_showBanked)
    {
        m_emulationLabel.SetRect    (MakeRect (x, y, labelWidth, rowHeight));
        m_emulationDropdown.SetRect (MakeRect (controlsX, y, dropWidth, rowHeight));
        y += rowHeight + sectionGap;
    }

    m_emulationLabel.Layout    (m_emulationLabel.GetBounds(), m_scaler);
    m_emulationDropdown.Layout (m_emulationDropdown.GetBounds(), m_scaler);

    return y;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::ChooseApple2Emulation
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::ChooseApple2Emulation (int choice)
{
    Apple2EmulationLanguage  language = Apple2EmulationLanguage::None;



    if (m_state == nullptr || choice < 0 || choice >= (int) std::size (Apple2EmulationLanguages::kChoices))
    {
        return;
    }

    language = Apple2EmulationLanguages::kChoices[(size_t) choice];

    if (language != Apple2EmulationLanguage::None && m_onEmulationDiskNeeded && !m_onEmulationDiskNeeded())
    {
        language = Apple2EmulationLanguage::None;
        m_emulationDropdown.SetSelected (0);
    }

    m_state->SetApple2Emulation (language);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::MakeProFileChoices
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> HardwarePage::MakeProFileChoices()
{
    return { L"On the computer", L"To the side", L"Hidden" };
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::RebuildMemory
//
//  The //c's memory expansion sizes, after None. A change in whether the
//  machine has the row moves every row below it, so the page is laid out
//  again. A //c with a Z-RAM has no room for the expansion, so its list is
//  disabled.
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::RebuildMemory (SettingsPanelState & state)
{
    std::span<const int>       sizes    = MemoryExpansionCard::GetMemorySizes (MemoryExpansionCard::Form::BuiltIn);
    std::vector<std::wstring>  labels   = { L"None" };
    int                        selected = 0;
    bool                       show     = state.IsMemoryExpansionAvailable();



    for (size_t i = 0; i < sizes.size(); i++)
    {
        labels.push_back (MemoryExpansionCard::GetSizeText (sizes[i]));
        selected = (sizes[i] == state.GetPrefs().memoryExpansionKB) ? (int) i + 1 : selected;
    }

    m_memoryDropdown.SetItems    (labels);
    m_memoryDropdown.SetSelected (selected);
    m_memoryDropdown.SetEnabled  (state.GetPrefs().zramModel == 0);
    m_memoryDropdown.SetSelect ([statePtr = &state, sizes] (int choice)
    {
        if (choice >= 0 && choice <= (int) sizes.size())
        {
            statePtr->SetMemoryExpansionKB (choice > 0 ? sizes[(size_t) choice - 1] : 0);
        }
    });

    if (show != m_showMemory)
    {
        m_showMemory = show;
        SetRect (m_baseRect, m_scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::RebuildZRam
//
//  The //c's Z-RAM boards, after None. A choice updates the memory expansion
//  and size lists.
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::RebuildZRam (SettingsPanelState & state)
{
    std::vector<std::wstring>  labels;
    int                        selected = 0;
    bool                       show     = state.IsZRamAvailable();



    for (size_t i = 0; i < std::size (s_kZRamChoices); i++)
    {
        labels.push_back (s_kZRamChoices[i].pszLabel);
        selected = ((int) s_kZRamChoices[i].model == state.GetPrefs().zramModel) ? (int) i : selected;
    }

    m_zramDropdown.SetItems    (labels);
    m_zramDropdown.SetSelected (selected);
    m_zramDropdown.SetSelect ([this, statePtr = &state] (int choice)
    {
        if (choice >= 0 && choice < (int) std::size (s_kZRamChoices))
        {
            statePtr->SetZRam ((int) s_kZRamChoices[choice].model, statePtr->GetPrefs().zramKB);
            RebuildMemory    (*statePtr);
            RebuildZRamSizes (*statePtr);
            ShowMemoryTotal();
        }
    });

    if (show != m_showZRam)
    {
        m_showZRam = show;
        SetRect (m_baseRect, m_scaler);
    }

    RebuildZRamSizes (state);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::RebuildZRamSizes
//
//  The sizes that the selected Z-RAM was sold in. With no board, the row is
//  hidden.
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::RebuildZRamSizes (SettingsPanelState & state)
{
    int                        model    = state.GetPrefs().zramModel;
    std::span<const int>       sizes    = ZRam::GetMemorySizes ((ZRam::Model) model);
    std::vector<std::wstring>  labels;
    int                        selected = 0;
    bool                       show     = state.IsZRamAvailable() && model != 0;



    for (size_t i = 0; i < sizes.size(); i++)
    {
        labels.push_back (MemoryExpansionCard::GetSizeText (sizes[i]));
        selected = (sizes[i] == state.GetPrefs().zramKB) ? (int) i : selected;
    }

    m_zramSizeDropdown.SetItems    (labels);
    m_zramSizeDropdown.SetSelected (selected);
    m_zramSizeDropdown.SetSelect ([this, statePtr = &state, model, sizes] (int choice)
    {
        if (choice >= 0 && choice < (int) sizes.size())
        {
            statePtr->SetZRam (model, sizes[(size_t) choice]);
            ShowMemoryTotal();
        }
    });

    if (show != m_showZRamSize)
    {
        m_showZRamSize = show;
        SetRect (m_baseRect, m_scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::SetRunningCardChanges
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::SetRunningCardChanges (
    const std::string                     & machineId,
    const std::wstring                    & machineDisplayName,
    const std::vector<MachineCardChange>  & changes)
{
    m_runningMachineId   = machineId;
    m_runningNoticeText  = MakeRunningCardsNotice (machineDisplayName);
    m_runningMachineName = machineDisplayName;
    m_runningChanges     = changes;

    RefreshMachineItems();
    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::RebuildRunningCards
//
//  The infobar and rows are visible only while the page has the running
//  machine. A machine with a Slots tab has its slots' running cards there,
//  so only its ports have rows here. Past the last row, the rest of the
//  changes aren't listed.
//
////////////////////////////////////////////////////////////////////////////////

void HardwarePage::RebuildRunningCards()
{
    constexpr const char *          kpszSlotPlace    = "Slot ";
    constexpr const char *          kpszAuxPlace     = "Auxiliary slot";
    bool                            isRunningMachine = m_state != nullptr && m_state->GetMachineName() == m_runningMachineId;
    bool                            hasSlotsTab      = m_state != nullptr && !m_state->GetMachineInfo().supportsExternalDrive;
    bool                            isNoticeShown    = isRunningMachine && !m_runningChanges.empty();
    std::vector<MachineCardChange>  rows;
    size_t                          rowsInUse        = 0;
    size_t                          i                = 0;



    for (const MachineCardChange & change : m_runningChanges)
    {
        bool  isSlot = change.place.starts_with (kpszSlotPlace) || change.place == kpszAuxPlace;

        if (isRunningMachine && !(hasSlotsTab && isSlot))
        {
            rows.push_back (change);
        }
    }

    rowsInUse = std::min (rows.size(), kMaxRunningCardRows);

    m_runningNotice.SetText    (m_runningNoticeText);
    m_runningNotice.SetVisible (isNoticeShown);

    for (i = 0; i < kMaxRunningCardRows; ++i)
    {
        m_runningRows[i].SetText    ((i < rowsInUse) ? MakeRunningCardLabel (rows[i]) : std::wstring());
        m_runningRows[i].SetVisible (i < rowsInUse);
        m_runningTips[i].SetText    ((i < rowsInUse) ? MakeRunningCardTip (rows[i], m_runningMachineName) : std::wstring());
        m_runningTips[i].SetVisible (i < rowsInUse);
    }

    if (rowsInUse != m_runningRowsInUse || isNoticeShown != m_isRunningNoticeShown)
    {
        m_runningRowsInUse     = rowsInUse;
        m_isRunningNoticeShown = isNoticeShown;
        SetRect (m_baseRect, m_scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::LayoutRunningNotice
//
//  The infobar is as tall as its wrapped text, with a section gap below it.
//  Returns the y below the gap, or y when the infobar is hidden.
//
////////////////////////////////////////////////////////////////////////////////

int HardwarePage::LayoutRunningNotice (int x, int y, int right)
{
    int  noticeH = 0;



    if (m_isRunningNoticeShown)
    {
        noticeH = (int) std::ceil (m_runningNotice.GetPreferredHeightPx ((float) (right - x), m_scaler));
        m_runningNotice.SetRect (MakeRect (x, y, right - x, noticeH));
        y += noticeH + m_sectionGap;
    }

    m_runningNotice.Layout (m_runningNotice.GetBounds(), m_scaler);

    return y;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::LayoutRunningCards
//
//  A row for each listed change, with an info tip just past the end of each
//  row's text. Returns the y below them, or y when there are none.
//
////////////////////////////////////////////////////////////////////////////////

int HardwarePage::LayoutRunningCards (int x, int y, int right)
{
    size_t  i = 0;



    if (m_runningRowsInUse > 0)
    {
        y += m_sectionGap;
    }

    for (i = 0; i < m_runningRowsInUse; ++i)
    {
        m_runningRows[i].SetRect (MakeRect (x, y, right - x, m_rowHeight));
        m_runningTips[i].SetRect (SettingsInfoTip::GetRect (m_runningRows[i], m_scaler, GetMeasuringRenderer()));
        y += m_rowHeight;
    }

    for (DxuiLabel & row : m_runningRows)
    {
        row.Layout (row.GetBounds(), m_scaler);
    }

    for (DxuiInfoTip & tip : m_runningTips)
    {
        tip.Layout (tip.GetBounds(), m_scaler);
    }

    return y;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::MakeRunningCardsNotice
//
////////////////////////////////////////////////////////////////////////////////

std::wstring HardwarePage::MakeRunningCardsNotice (const std::wstring & machineDisplayName)
{
    return std::format (L"The {} is running with the slot configuration from its history. Changes take effect when it's power-cycled.",
                        machineDisplayName);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::MakeRunningCardLabel
//
//  The slot or port and its running card. A change lists the running card as
//  saved and the one in settings as current.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring HardwarePage::MakeRunningCardLabel (const MachineCardChange & change)
{
    return std::format (L"{}: {}", Widen (change.place), Widen (change.saved));
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::MakeRunningCardTip
//
//  The card in the saved history, then the one in settings that the next
//  power cycle builds. A slot contains a card; a port has a device attached.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring HardwarePage::MakeRunningCardTip (
    const MachineCardChange  & change,
    const std::wstring       & machineDisplayName)
{
    constexpr const char *  kpszEmpty     = "Empty";
    constexpr const char *  kpszPortPlace = "Port ";



    bool          isPort        = change.place.starts_with (kpszPortPlace);
    bool          isSavedEmpty  = change.saved == kpszEmpty;
    bool          isFutureEmpty = change.current == kpszEmpty;
    std::wstring  saved         = Widen (change.saved);
    std::wstring  current       = Widen (change.current);
    std::wstring  now;
    std::wstring  next;



    if (isPort)
    {
        now  = isSavedEmpty  ? std::wstring (L"Nothing is attached to this port")
                             : std::format (L"{} is attached to this port", saved);
        next = isFutureEmpty ? std::wstring (L"nothing will be attached to this port")
                             : std::format (L"{} will be attached to this port", current);
    }
    else
    {
        now  = isSavedEmpty  ? std::wstring (L"This slot is empty")
                             : std::format (L"This slot contains {}", saved);
        next = isFutureEmpty ? std::wstring (L"this slot will be empty")
                             : std::format (L"this slot will contain {}", current);
    }

    return std::format (L"{} in the history that loaded with this machine. When the {} is power-cycled, {}.",
                        now,
                        machineDisplayName,
                        next);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePage::GetMeasuringRenderer
//
//  The popup host's renderer, which Layout measures a row's text with to
//  place its info tip. Null before the host has one.
//
////////////////////////////////////////////////////////////////////////////////

IDxuiTextRenderer * HardwarePage::GetMeasuringRenderer() const
{
    return (m_popupHost != nullptr) ? m_popupHost->GetTextRenderer() : nullptr;
}
