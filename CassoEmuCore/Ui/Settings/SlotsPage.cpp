#include "Pch.h"

#include "SlotsPage.h"

#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Machines/Apple2/Common/MemoryExpansionCard.h"
#include "Ui/Settings/HardwarePage.h"
#include "Ui/Settings/SlotCards.h"





static constexpr int  s_kPagePadDp      = 16;
static constexpr int  s_kListWidthDp    = 300;
static constexpr int  s_kAdviceIconDp   = 16;     // the note icon's box
static constexpr int  s_kAdviceGapDp    = 4;      // between a card's name and its note icon, and after a row's label
static constexpr int  s_kChevronRoomDp  = 24;     // a dropdown's arrow and the space around it
static constexpr int  s_kSlotLabelDp    = 48;     // "Slot n:"
static constexpr int  s_kRowPitchDp     = 32;     // from one slot's row to the next
static constexpr int  s_kPanelGapDp     = 16;
static constexpr int  s_kRowHeightDp    = 28;
static constexpr int  s_kRowGapDp       = 8;
static constexpr int  s_kLabelGapDp     = 12;     // after the widest option label
static constexpr int  s_kCheckboxBoxDp  = 24;     // a checkbox's box and the gap before its label (16 + 6, rounded up)
static constexpr int  s_kIndentDp       = 20;
static constexpr int  s_kPanelRadiusDp  = 6;
static constexpr int  s_kRowInsetDp     = 2;
static constexpr float s_kTextDip       = 13.0f;  // the size the row labels and dropdowns draw their text in
static constexpr int      s_kLanguageCardSlot    = 0;
static constexpr LPCWSTR  s_kpszLanguageCardName = L"Language Card";
static constexpr LPCWSTR  s_kpszDrivesLabel      = L"Drives:";
static constexpr LPCWSTR  s_kpszMemoryLabel      = L"Memory:";
static constexpr float s_kOutlineBrighten = 0.3f;   // how far the outline is mixed from the selection color toward the text color





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::MakeRect
//
////////////////////////////////////////////////////////////////////////////////

RECT SlotsPage::MakeRect (int l, int t, int w, int h)
{
    RECT  rc = { l, t, l + w, t + h };



    return rc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::Widen
//
////////////////////////////////////////////////////////////////////////////////

std::wstring SlotsPage::Widen (const std::string & narrow)
{
    return TextEncoding::Utf8ToWide (narrow);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::GetPortLabel
//
//  The label of a card's port row: a SCSI ID from 0, or a drive from 1.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring SlotsPage::GetPortLabel (bool isScsi, size_t port)
{
    return isScsi ? std::format (L"SCSI ID {}:", port) : std::format (L"Drive {}:", port + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::GetCardName
//
//  The card's name without the "Slot N: " its display name starts with.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring SlotsPage::GetCardName (const HardwareEntry & entry)
{
    std::string  name  = entry.displayName;
    size_t       colon = name.find (": ");



    return Widen ((colon != std::string::npos) ? name.substr (colon + 2) : name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::FindInstalled
//
//  The slot's card, or -1 when the slot is empty or its card is turned off.
//  A machine can ship with a card in a slot turned off, such as the
//  Uthernet II, and the page lists that slot as empty.
//
////////////////////////////////////////////////////////////////////////////////

int SlotsPage::FindInstalled (const std::vector<HardwareEntry> & entries, int slot)
{
    int  found = SlotCards::FindSlot (entries, slot);



    return (found >= 0 && entries[(size_t) found].enabled) ? found : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::MakeSlotLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring SlotsPage::MakeSlotLabel (const std::vector<HardwareEntry> & entries, int slot)
{
    int  found = FindInstalled (entries, slot);



    return std::format (L"Slot {}: {}", slot, (found >= 0) ? GetCardName (entries[(size_t) found]) : std::wstring (L"Empty"));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::FindRunningChange
//
////////////////////////////////////////////////////////////////////////////////

int SlotsPage::FindRunningChange (const std::vector<MachineCardChange> & changes, int slot)
{
    std::string  place = std::format ("Slot {}", slot);



    for (size_t i = 0; i < changes.size(); i++)
    {
        if (changes[i].place == place)
        {
            return (int) i;
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::FindRunningChoice
//
//  A description is the card's name, then " (turned off)" for a card that
//  is, then ": " and the devices on its ports. A card turned off is listed
//  as an empty slot. A card whose settings differ has " (different
//  settings)" after all of it.
//
////////////////////////////////////////////////////////////////////////////////

int SlotsPage::FindRunningChoice (const std::vector<SlotCardChoice> & choices, const std::string & running)
{
    constexpr std::string_view  kDifferent = " (different settings)";
    constexpr std::string_view  kTurnedOff = " (turned off)";
    constexpr std::string_view  kPorts     = ": ";
    constexpr std::string_view  kEmpty     = "Empty";
    std::string                 name       = running;
    size_t                      cut        = 0;



    if (name.ends_with (kDifferent))
    {
        name.resize (name.size() - kDifferent.size());
    }

    if (name.find (kTurnedOff) != std::string::npos)
    {
        name = kEmpty;
    }

    cut = name.find (kPorts);

    if (cut != std::string::npos)
    {
        name.resize (cut);
    }

    for (size_t i = 0; i < choices.size(); i++)
    {
        bool  isMatch = (name == kEmpty) ? choices[i].device.empty() : choices[i].label == Widen (name);

        if (!choices[i].isHeading && isMatch)
        {
            return (int) i;
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::MakeRunningSlotTip
//
//  The running card's tip, then a blank line and the slot's note.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring SlotsPage::MakeRunningSlotTip (const std::wstring & runningTip, const std::wstring & note)
{
    return note.empty() ? runningTip : runningTip + L"\n\n" + note;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::SetRunningCardChanges
//
////////////////////////////////////////////////////////////////////////////////

void SlotsPage::SetRunningCardChanges (
    const std::string                     & machineId,
    const std::wstring                    & machineDisplayName,
    const std::vector<MachineCardChange>  & changes)
{
    m_runningMachineId   = machineId;
    m_runningMachineName = machineDisplayName;
    m_runningChanges     = changes;

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::GetRunningChange
//
//  The slot's change while the page has the running machine, or -1.
//
////////////////////////////////////////////////////////////////////////////////

int SlotsPage::GetRunningChange (int slot) const
{
    bool  isRunningMachine = m_state != nullptr && m_state->GetMachineName() == m_runningMachineId;



    return isRunningMachine ? FindRunningChange (m_runningChanges, slot) : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::ApplyRunningCard
//
//  A slot whose running card differs from settings lists the running card.
//  A running card that isn't among the choices is listed last, and can't be
//  chosen.
//
////////////////////////////////////////////////////////////////////////////////

void SlotsPage::ApplyRunningCard (int slot, std::vector<SlotCardChoice> & choices, int & index) const
{
    int             change = GetRunningChange (slot);
    int             found  = -1;
    SlotCardChoice  running;



    if (change < 0)
    {
        return;
    }

    found = FindRunningChoice (choices, m_runningChanges[(size_t) change].saved);

    if (found < 0)
    {
        running.label   = Widen (m_runningChanges[(size_t) change].saved);
        running.allowed = false;
        running.tip     = HardwarePage::MakeRunningCardTip (m_runningChanges[(size_t) change], m_runningMachineName);

        choices.push_back (std::move (running));
        found = (int) choices.size() - 1;
    }

    index = found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::LayoutRunningNotice
//
//  The infobar across the top of the page, as tall as its wrapped text, with
//  its right edge at the panel's right edge. The list and the panel start
//  below it. The panel's outline is half a pad above its first row, so the
//  gap between the infobar and the outline is the gap between the list and
//  the panel.
//
////////////////////////////////////////////////////////////////////////////////

void SlotsPage::LayoutRunningNotice()
{
    int  pad     = m_scaler.ToPx (s_kPagePadDp);
    int  width   = (int) (m_pageRect.right - m_pageRect.left) - pad;
    int  noticeH = 0;



    m_baseRect = m_pageRect;

    if (!m_runningNotice.IsVisible() || width <= 0)
    {
        return;
    }

    noticeH = (int) std::ceil (m_runningNotice.GetPreferredHeightPx ((float) width, m_scaler));

    m_runningNotice.Layout (MakeRect (m_pageRect.left + pad, m_pageRect.top + pad, width, noticeH), m_scaler);
    m_baseRect.top += pad + noticeH + m_scaler.ToPx (s_kPanelGapDp) - pad / 2;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::SlotsPage
//
////////////////////////////////////////////////////////////////////////////////

SlotsPage::SlotsPage (std::wstring title)
    : DxuiPropertyPage (std::move (title))
{
    // The note icons are adopted after the dropdowns, so the pointer reaches
    // an icon before the dropdown it lies inside.
    for (size_t i = 0; i < kSlotCount; i++)
    {
        int  slot = kFirstSlot + (int) i;

        Adopt (m_rowLabels[i]);
        Adopt (m_rowDropdowns[i]);

        m_rowLabels[i].SetText (std::format (L"Slot {}:", slot));
        m_rowDropdowns[i].SetQuiet          (slot != m_selectedSlot);
        m_rowDropdowns[i].SetElide          (DxuiElide::Tail);
        m_rowDropdowns[i].SetMaxVisibleRows (0);
        m_rowDropdowns[i].SetSelect ([this, slot] (int index)
        {
            if (slot != m_selectedSlot)
            {
                SelectSlot (slot);
            }

            ChooseCard (index);
        });
        m_rowDropdowns[i].SetOnFocusChanged ([this, slot] (bool focused)
        {
            if (focused && slot != m_selectedSlot)
            {
                m_newlyFocused = slot;
                SelectSlot (slot);
            }
        });
        m_rowDropdowns[i].SetOnHighlightChange ([this] (int index)
        {
            bool  isBlocked = index >= 0 && index < (int) m_cardChoices.size() && !m_cardChoices[(size_t) index].allowed;

            if (isBlocked)
            {
                m_prompt = m_cardChoices[(size_t) index].tip;
                m_promptLabel.SetText (m_prompt);
            }
        });

    }

    for (size_t i = 0; i < kSlotCount; i++)
    {
        Adopt (m_adviceTips[i]);
        m_adviceTips[i].SetVisible       (false);
        m_adviceTips[i].SetTabStopAnchor (&m_rowDropdowns[i]);
    }

    // Each running card's tip is an ordinary tab stop, and its text appears on focus.
    for (size_t i = 0; i < kSlotCount; i++)
    {
        Adopt (m_runningTips[i]);
        m_runningTips[i].SetVisible      (false);
        m_runningTips[i].SetShowsOnFocus (true);
    }

    Adopt (m_runningNotice);
    m_runningNotice.SetSeverity (DxuiInfoBar::Severity::Warning);
    m_runningNotice.SetVisible  (false);

    m_detailGroup.Adopt (m_promptLabel);
    m_detailGroup.Adopt (m_firmware);
    m_detailGroup.Adopt (m_firmwareNote);
    m_detailGroup.Adopt (m_countLabel);
    m_detailGroup.Adopt (m_countDropdown);

    for (size_t i = 0; i < kMaxPorts; i++)
    {
        m_detailGroup.Adopt (m_portLabels[i]);
        m_detailGroup.Adopt (m_portDropdowns[i]);
        m_detailGroup.Adopt (m_timingBoxes[i]);

        m_timingBoxes[i].SetLabel (L"Real spin-up and seek times");

        m_portDropdowns[i].SetSelect ([this, i] (int choice) { ChoosePortDrive (i, choice); });
        m_timingBoxes[i].SetOnChange ([this, i] (bool checked)
        {
            int  entry = GetSelectedEntry();

            if (entry >= 0)
            {
                OnEdited (m_state->SetPortRealTiming ((size_t) entry, i, checked));
            }
        });
    }

    m_detailGroup.Adopt (m_serial);
    m_detailGroup.Adopt (m_network);

    Adopt (m_detailGroup);

    m_countLabel.SetText        (s_kpszDrivesLabel);
    m_firmware.SetSegments      ({ L"Casso's fast firmware", L"Apple's ROM" });
    m_firmwareNote.SetText      (L"Casso's firmware moves each block straight into memory, as a card with "
                                 L"DMA would, so disks load at once. Apple's ROM moves each byte through "
                                 L"the 6502, as slowly as the real card did.");
    m_firmwareNote.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    m_firmwareNote.SetTextRole  (DxuiTextRole::Muted);

    m_countDropdown.SetSelect  ([this] (int index)    { ChooseDriveCount (index); });
    m_firmware.SetOnChange     ([this] (int index)
    {
        // The pill slides on the sheet's ticks, which run fast only while a
        // page reports a control moving.
        if (m_onAnimate)
        {
            m_onAnimate();
        }

        SetAppleFirmware (index == 1);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::SetState
//
////////////////////////////////////////////////////////////////////////////////

void SlotsPage::SetState (SettingsPanelState * state)
{
    m_state = state;
    m_serial.SetState (state);
    m_serial.SetOnLayoutChanged ([this] () { if (m_onLayoutChanged) { m_onLayoutChanged(); } });
    m_network.SetState (state);
    m_network.SetOnLayoutChanged ([this] () { if (m_onLayoutChanged) { m_onLayoutChanged(); } });
    m_network.SetOnFocusRequest  ([this] (IDxuiControl * control) { if (m_onFocusRequest) { m_onFocusRequest (control); } });
    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::SetPopupHost
//
////////////////////////////////////////////////////////////////////////////////

void SlotsPage::SetPopupHost (DxuiHwndSource * host)
{
    for (size_t i = 0; i < kSlotCount; i++)
    {
        m_rowDropdowns[i].SetPopupHost (host);
        m_adviceTips[i].SetPopupHost   (host);
        m_runningTips[i].SetPopupHost  (host);
    }

    m_countDropdown.SetPopupHost (host);
    m_serial.SetPopupHost        (host);
    m_network.SetPopupHost       (host);

    for (DxuiComboBox & dropdown : m_portDropdowns)
    {
        dropdown.SetPopupHost (host);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::Rebuild
//
////////////////////////////////////////////////////////////////////////////////

void SlotsPage::Rebuild()
{
    // A machine with fewer slots leaves the selection on one it has.
    if (!IsSlotShown (m_selectedSlot))
    {
        m_selectedSlot = std::clamp (m_selectedSlot, GetFirstShownSlot(), GetLastShownSlot());

        for (int other = kFirstSlot; other <= kLastSlot; other++)
        {
            GetSlotDropdown (other).SetQuiet (other != m_selectedSlot);
        }
    }

    RebuildList();
    RebuildDetail();
    MeasureColumns();
    LayoutRunningNotice();
    Relayout();

    if (m_onLayoutChanged)
    {
        m_onLayoutChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::RebuildList
//
////////////////////////////////////////////////////////////////////////////////

void SlotsPage::RebuildList()
{
    bool  isNoticeShown = m_state != nullptr && m_state->GetMachineName() == m_runningMachineId && !m_runningChanges.empty();



    m_runningNotice.SetText    (HardwarePage::MakeRunningCardsNotice (m_runningMachineName));
    m_runningNotice.SetVisible (isNoticeShown);

    // Each slot's card, and the note about it, whether or not the slot is
    // selected. A slot whose card the machine requires lists the other
    // cards unavailable, so the dropdown stays a tab stop.
    for (int slot = kFirstSlot; slot <= kLastSlot; slot++)
    {
        size_t                       i        = (size_t) (slot - kFirstSlot);
        DxuiInfoTip                & tip      = m_adviceTips[i];
        DxuiComboBox               & dropdown = m_rowDropdowns[i];
        SlotAdvice                   advice   = (m_state != nullptr) ? m_state->GetSlotAdvice (slot) : SlotAdvice();
        std::vector<SlotCardChoice>  choices;
        std::vector<std::wstring>    items;
        std::vector<bool>            enabled;
        std::vector<bool>            headings;
        int                          index    = 0;
        int                          change   = GetRunningChange (slot);
        DxuiInfoBar::Severity        severity = DxuiInfoBar::Severity::Info;
        bool                         hasIcon  = false;
        bool                         isLocked = false;
        bool                         isShown  = IsSlotShown (slot);



        m_rowLabels[i].SetVisible (isShown);
        dropdown.SetVisible       (isShown);

        if (!isShown)
        {
            tip.SetVisible (false);
            continue;
        }

        BuildChoices     (slot, choices, index, isLocked);
        ApplyRunningCard (slot, choices, index);

        for (size_t c = 0; c < choices.size(); c++)
        {
            items.push_back    (choices[c].label);
            enabled.push_back  (choices[c].isHeading || (!isLocked && choices[c].allowed) || (int) c == index);
            headings.push_back (choices[c].isHeading);
        }

        dropdown.SetItems        (items);
        dropdown.SetItemsEnabled (enabled);
        dropdown.SetItemHeadings (headings);
        dropdown.SetSelected     (index);

        // Slot 0 is the Language Card's, which only the ][ and ][+ can be
        // without.
        if (slot == s_kLanguageCardSlot)
        {
            dropdown.SetEnabled (!isLocked);
            m_rowLabels[i].SetTextRole (isLocked ? DxuiTextRole::Disabled : DxuiTextRole::Body);
        }

        // A slot with a running card has one tip, which includes the note.
        severity = (advice.level == SlotAdvice::Level::Warning) ? DxuiInfoBar::Severity::Warning : DxuiInfoBar::Severity::Info;
        hasIcon  = change >= 0 || !advice.text.empty();

        tip.SetSeverity (severity);
        tip.SetText     (advice.text);
        tip.SetVisible  (change < 0 && !advice.text.empty());

        m_runningTips[i].SetSeverity (severity);
        m_runningTips[i].SetText     ((change >= 0) ? MakeRunningSlotTip (HardwarePage::MakeRunningCardTip (m_runningChanges[(size_t) change], m_runningMachineName), advice.text) : std::wstring());
        m_runningTips[i].SetVisible  (change >= 0);

        dropdown.SetTrailingReserveDip (hasIcon ? s_kAdviceIconDp + s_kAdviceGapDp : 0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::DisableSecondCards
//
//  A card Casso supports one of can't be picked for `slot` while another slot
//  has it.
//
////////////////////////////////////////////////////////////////////////////////

void SlotsPage::DisableSecondCards (int slot, std::vector<SlotCardChoice> & choices) const
{
    struct SingleCard
    {
        const char *     device;
        const wchar_t *  reason;
    };

    static constexpr SingleCard  s_kSingleCards[] =
    {
        { SettingsPanelState::kpszNetworkCardDevice, L"Casso connects one Uthernet II to the network, and it's in slot {}."     },
        { kpszSuperSerialCardDevice,                 L"Settings has options for one Super Serial Card, and it's in slot {}."    },
    };



    for (int other = kFirstSlot + 1; other <= kLastSlot && m_state != nullptr; other++)
    {
        int  found = FindInstalled (m_state->GetHardware(), other);

        if (other == slot || found < 0)
        {
            continue;
        }

        for (const SingleCard & card : s_kSingleCards)
        {
            for (SlotCardChoice & choice : choices)
            {
                if (choice.device == card.device && m_state->GetHardware()[(size_t) found].type == card.device)
                {
                    choice.allowed = false;
                    choice.tip     = std::vformat (card.reason, std::make_wformat_args (other));
                }
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::BuildChoices
//
//  The cards a slot's dropdown lists, the one in the slot, and whether the
//  machine requires that card. A card in the slot that isn't among the
//  choices is listed last.
//
////////////////////////////////////////////////////////////////////////////////

void SlotsPage::BuildChoices (int slot, std::vector<SlotCardChoice> & outChoices, int & outIndex, bool & outLocked) const
{
    int                    entry    = (m_state != nullptr) ? FindInstalled (m_state->GetHardware(), slot) : -1;
    const HardwareEntry  * selected = (entry >= 0) ? &m_state->GetHardware()[(size_t) entry] : nullptr;
    SlotCardChoice         empty;
    SlotCardChoice         languageCard;



    if (slot == s_kLanguageCardSlot)
    {
        empty.label         = L"Empty";
        languageCard.device = kpszLanguageCardDevice;
        languageCard.label  = s_kpszLanguageCardName;

        outLocked  = m_state == nullptr || !m_state->IsLanguageCardRemovable();
        outIndex   = (outLocked || (m_state != nullptr && m_state->GetPrefs().languageCard)) ? 1 : 0;
        outChoices = { empty, languageCard };
        return;
    }

    outIndex   = 0;
    outLocked  = selected != nullptr && selected->capability != CapabilityFlag::Optional;
    outChoices = (m_state != nullptr) ? m_state->GetCardChoices() : std::vector<SlotCardChoice>();

    DisableSecondCards (slot, outChoices);

    if (selected != nullptr && BlockDeviceCatalog::FindCard (selected->type) == nullptr &&
        std::none_of (outChoices.begin(), outChoices.end(), [&] (const SlotCardChoice & c) { return c.device == selected->type; }))
    {
        SlotCardChoice  current;



        current.device = selected->type;
        current.label  = GetCardName (*selected);
        outChoices.push_back (std::move (current));
    }

    for (size_t i = 0; i < outChoices.size() && selected != nullptr; i++)
    {
        if (!outChoices[i].isHeading && outChoices[i].device == selected->type)
        {
            outIndex = (int) i;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::RebuildDetail
//
//  The selected slot's card and the options that card has. A card the
//  machine requires can't be changed; the prompt has the reason. A card
//  that takes one kind of drive, and the Disk II, have a number of drives
//  connected; a card with a choice of drives, or SCSI IDs, has a kind of
//  drive, or none, on each port.
//
//  The Disk II's first drive can't be disconnected, so its count starts at
//  one.
//
////////////////////////////////////////////////////////////////////////////////

void SlotsPage::RebuildDetail()
{
    int                          cardIndex = 0;
    int                          entry     = GetSelectedEntry();
    const HardwareEntry        * selected  = nullptr;
    const BlockCardSpec        * card      = nullptr;
    bool                         isLocked  = false;



    m_portRows  = 0;
    m_isCounted = false;
    m_countBase = 0;

    if (m_state == nullptr)
    {
        return;
    }

    selected      = (entry >= 0) ? &m_state->GetHardware()[(size_t) entry] : nullptr;
    card          = (selected != nullptr) ? BlockDeviceCatalog::FindPortCard (selected->type) : nullptr;
    BuildChoices     (m_selectedSlot, m_cardChoices, cardIndex, isLocked);
    ApplyRunningCard (m_selectedSlot, m_cardChoices, cardIndex);

    m_promptLabel.SetText ((selected != nullptr && isLocked && m_prompt.empty()) ? Widen (selected->lockReason) : m_prompt);

    if (m_selectedSlot == s_kLanguageCardSlot && m_prompt.empty())
    {
        m_promptLabel.SetText (isLocked ? L"This machine has the Language Card's 16K of RAM built into its main board, so it can't be removed."
                                        : L"The Language Card adds 16K of RAM for 64K in all. ProDOS and most later software need it.");
    }

    if (m_promptLabel.GetText().empty() && selected != nullptr && card == nullptr && !IsDiskIiSelected() && !IsSerialSelected() && !IsNetworkSelected() && !IsMemorySelected())
    {
        m_promptLabel.SetText (std::format (L"The {} has no options.", GetCardName (*selected)));
    }

    m_countLabel.SetText (IsMemorySelected() ? s_kpszMemoryLabel : s_kpszDrivesLabel);

    if (selected != nullptr && IsMemorySelected())
    {
        std::span<const int>       sizes  = MemoryExpansionCard::GetMemorySizes (MemoryExpansionCard::Form::SlotCard);
        std::vector<std::wstring>  items;
        int                        choice = 0;



        for (size_t i = 0; i < sizes.size(); i++)
        {
            items.push_back (MemoryExpansionCard::GetSizeText (sizes[i]));
            choice = (sizes[i] == selected->memoryKB) ? (int) i : choice;
        }

        m_countDropdown.SetItems    (items);
        m_countDropdown.SetSelected (choice);
    }

    if (selected != nullptr && IsDiskIiSelected())
    {
        bool  hasSecond = selected->ports.size() < 2 || !selected->ports[1].empty();

        m_countBase = 1;
        m_countDropdown.SetItems    ({ L"1", L"2" });
        m_countDropdown.SetSelected (hasSecond ? 1 : 0);
    }

    if (card != nullptr)
    {
        std::vector<std::wstring>  driveItems = { L"Not connected" };
        std::vector<std::wstring>  countItems;
        bool                       isScsi     = std::string (card->device) == kpszAppleScsiCardDevice;
        size_t                     connected  = 0;



        for (const char * device : card->drives)
        {
            const BlockDriveSpec  * drive = BlockDeviceCatalog::FindDrive (device);

            driveItems.push_back (Widen ((drive != nullptr) ? drive->label : device));
        }

        // Only when it differs: a selection set here jumps the pill, which
        // would cut short the slide a click started.
        if (m_firmware.GetSelected() != (selected->cassoFirmware ? 0 : 1))
        {
            m_firmware.SetSelected (selected->cassoFirmware ? 0 : 1);
        }

        m_isCounted = card->isChain || (card->drives.size() == 1 && !isScsi);
        m_portRows  = m_isCounted ? 0 : std::min ((size_t) card->portCount, kMaxPorts);

        for (const std::string & device : selected->ports)
        {
            connected += device.empty() ? 0 : 1;
        }

        for (int count = 0; count <= card->portCount; count++)
        {
            countItems.push_back (std::to_wstring (count));
        }

        if (m_isCounted)
        {
            m_countDropdown.SetItems    (countItems);
            m_countDropdown.SetSelected ((int) connected);
        }

        for (size_t port = 0; port < m_portRows; port++)
        {
            std::string             device = (port < selected->ports.size()) ? selected->ports[port] : std::string();
            const BlockDriveSpec  * drive  = BlockDeviceCatalog::FindDrive (device);
            int                     choice = 0;

            for (size_t i = 0; i < card->drives.size(); i++)
            {
                choice = (device == card->drives[i]) ? (int) i + 1 : choice;
            }

            m_portLabels[port].SetText        (GetPortLabel (isScsi, port));
            m_portDropdowns[port].SetItems    (driveItems);
            m_portDropdowns[port].SetSelected (choice);
            m_timingBoxes[port].SetChecked    (port < selected->portRealTiming.size() && selected->portRealTiming[port]);
            m_timingBoxes[port].SetVisible    (drive != nullptr && drive->hasRealTiming);
        }
    }

    if (IsSerialSelected())
    {
        m_serial.SetSlot (m_selectedSlot);
        m_serial.Rebuild();
    }

    if (IsNetworkSelected())
    {
        m_network.Rebuild();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::Layout
//
////////////////////////////////////////////////////////////////////////////////

void SlotsPage::Layout (const RECT & rect, const DxuiDpiScaler & scaler)
{
    m_pageRect = rect;
    m_baseRect = rect;
    m_scaler   = scaler;

    MeasureColumns();
    LayoutRunningNotice();
    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::Relayout
//
//  The list at the left, the selected slot's card at the top of the right,
//  and below it the card's options. Controls a card doesn't have are hidden.
//
////////////////////////////////////////////////////////////////////////////////

void SlotsPage::Relayout()
{
    const DxuiDpiScaler  & s           = m_scaler;
    const RECT           & rect        = m_baseRect;
    UINT                   dpi         = s.GetDpi();
    int                    pad         = s.ToPx (s_kPagePadDp);
    int                    rowH        = s.ToPx (s_kRowHeightDp);
    int                    gap         = s.ToPx (s_kRowGapDp);
    int                    listW       = GetListWidthPx();
    int                    labelW      = GetDetailLabelColumnPx();
    int                    indent      = s.ToPx (s_kIndentDp);
    int                    x           = rect.left + pad + listW + s.ToPx (s_kPanelGapDp);
    int                    right       = rect.right - pad;
    int                    y           = rect.top + pad;
    int                    controlsX   = x + labelW;
    int                    dropW       = right - controlsX;
    int                    colRight    = controlsX + dropW;
    int                    largest     = m_serial.GetLargestHeightPx (s, right - x + 2 * pad);
    int                    panelBottom = 0;
    int                    entry       = GetSelectedEntry();
    const HardwareEntry  * selected    = (m_state != nullptr && entry >= 0) ? &m_state->GetHardware()[(size_t) entry] : nullptr;
    const BlockCardSpec  * card        = (selected != nullptr) ? BlockDeviceCatalog::FindPortCard (selected->type) : nullptr;
    bool                   showBlock   = card != nullptr;
    bool                   showCount   = (showBlock && m_isCounted) || IsDiskIiSelected() || IsMemorySelected();
    bool                   showSerial  = IsSerialSelected();
    bool                   showNetwork = IsNetworkSelected();
    int                    listBottom  = 0;
    int                    top         = rect.top + pad;



    if (rect.right <= rect.left)
    {
        return;
    }

    // Each row: its label, then its dropdown, placed so the dropdown's text
    // starts just past the label. Each note icon starts where the dropdown's
    // text would end if cut short; Paint moves it to where the text ends.
    for (size_t i = 0; i < kSlotCount; i++)
    {
        RECT  row      = GetRowRect ((int) i);
        RECT  label    = GetRowLabelRect ((int) i);
        int   boxTop   = (row.top + row.bottom - rowH) / 2;
        int   boxLeft  = label.right + s.ToPx (s_kAdviceGapDp) - s.ToPx (DxuiComboBox::kTextInsetDip);
        int   boxRight = row.right - s.ToPx (s_kRowInsetDp) * 2;
        int   side     = s.ToPx (s_kAdviceIconDp);
        int   tipLeft  = boxRight - s.ToPx (s_kChevronRoomDp) - side;

        m_rowLabels[i].Layout    (m_rowLabels[i].GetBounds(), s);
        m_rowDropdowns[i].Layout (m_rowDropdowns[i].GetBounds(), s);
        m_rowLabels[i].SetRect    (label);
        m_rowDropdowns[i].SetRect (MakeRect (boxLeft, boxTop, boxRight - boxLeft, rowH));
        m_adviceTips[i].Layout    (MakeRect (tipLeft, boxTop, side, rowH), s);
        m_runningTips[i].Layout   (MakeRect (tipLeft, boxTop, side, rowH), s);
    }

    listBottom = GetRowRect (GetLastShownSlot() - kFirstSlot).bottom;

    //  The note wraps to as many lines as it takes, and the rows under it
    //  start below the last.
    {
        float    promptDip = 0.0f;
        int      promptH   = rowH;
        HRESULT  hrPrompt  = S_OK;

        m_promptLabel.Layout     (m_promptLabel.GetBounds(), s);
        m_promptLabel.SetVisible (!m_promptLabel.GetText().empty());

        if (m_promptLabel.IsVisible())
        {
            hrPrompt = m_promptLabel.MeasureWrappedDip ((float) (right - x) * (float) DxuiDpiScaler::kBaseDpi / (float) dpi, promptDip);
            promptH  = SUCCEEDED (hrPrompt) ? std::max (rowH, (int) std::ceil (s.ToPxf (promptDip))) : rowH;
        }

        m_promptLabel.SetRect (MakeRect (x, y, right - x, promptH));

        if (m_promptLabel.IsVisible())
        {
            y += promptH + gap;
        }
    }

    // A storage card's firmware, and the difference between the two under
    // the choice.
    {
        bool  showFirmware = showBlock && card->hasCassoFirmware;

        m_firmwareNote.Layout (m_firmwareNote.GetBounds(), s);
        m_firmware.SetVisible     (showFirmware);
        m_firmwareNote.SetVisible (showFirmware);
        m_firmware.Layout         (MakeRect (x, y, right - x, rowH), s);

        if (showFirmware)
        {
            float    noteDip  = 0.0f;
            float    widthDip = (float) (right - x) * (float) DxuiDpiScaler::kBaseDpi / (float) dpi;
            int      noteH    = 3 * rowH;
            HRESULT  hrNote   = m_firmwareNote.MeasureWrappedDip (widthDip, noteDip);



            y += rowH + gap;

            if (SUCCEEDED (hrNote))
            {
                noteH = (int) std::ceil (s.ToPxf (noteDip));
            }

            m_firmwareNote.SetRect (MakeRect (x, y, right - x, noteH));
            y += noteH + 2 * gap;
        }
    }

    m_countLabel.Layout (m_countLabel.GetBounds(), s);
    m_countDropdown.Layout (m_countDropdown.GetBounds(), s);
    m_countLabel.SetVisible    (showCount);
    m_countDropdown.SetVisible (showCount);
    m_countLabel.SetRect       (MakeRect (x, y, labelW, rowH));
    m_countDropdown.SetRect    (MakeRect (controlsX, y, colRight - controlsX, rowH));

    if (showCount)
    {
        y += rowH + gap;
    }

    for (size_t port = 0; port < kMaxPorts; port++)
    {
        bool  isShown = showBlock && port < m_portRows;

        m_portLabels[port].Layout (m_portLabels[port].GetBounds(), s);
        m_portDropdowns[port].Layout (m_portDropdowns[port].GetBounds(), s);
        m_timingBoxes[port].Layout (m_timingBoxes[port].GetBounds(), s);
        m_portLabels[port].SetVisible    (isShown);
        m_portDropdowns[port].SetVisible (isShown);

        if (!isShown)
        {
            m_timingBoxes[port].SetVisible (false);
            continue;
        }

        m_portLabels[port].SetRect    (MakeRect (x, y, labelW, rowH));
        m_portDropdowns[port].SetRect (MakeRect (controlsX, y, colRight - controlsX, rowH));
        y += rowH + gap;

        if (m_timingBoxes[port].IsVisible())
        {
            m_timingBoxes[port].SetRect (MakeRect (controlsX + indent, y, right - controlsX - indent, rowH));
            y += rowH + gap;
        }
    }

    // The Super Serial Card: its switches and connection, under the card.
    m_serial.SetVisible (showSerial);

    // Every card's options line up with the serial card's columns, and the
    // panel is the serial card's tallest layout, so it is one size.
    m_serial.SetColumnsPx (labelW, dropW);
    panelBottom = std::max ({ (int) rect.top + largest, listBottom + pad / 2, y + pad / 2 });

    if (showSerial)
    {
        RECT  serialRect = { x - pad, y - pad, right + pad, panelBottom };

        m_serial.Layout (serialRect, s);
        y += m_serial.GetContentHeightPx();
    }

    // The Uthernet II: its address, LAN access and port forwards.
    m_network.SetVisible   (showNetwork);
    m_network.SetColumnsPx (labelW, dropW);

    if (showNetwork)
    {
        m_network.Layout (RECT { x - pad, y - pad, right + pad, panelBottom }, s);
    }

    // The surface the selected slot's controls sit on, which the selected
    // row in the list joins.
    m_panelRect = { x - pad, top - pad / 2, right + pad, panelBottom };

    // Tab reaches the selected slot's options right after the slot: their
    // group sorts level with the slot's dropdown, to the right of its note
    // icon, and before the next slot.
    m_detailGroup.SetBounds (m_panelRect);
    m_detailGroup.SetPlace  (MakeRect (x, GetSlotDropdown (m_selectedSlot).GetBounds().top, colRight - x, rowH));

    DxuiPanel::SetBounds (m_pageRect);
    SetContentHeightPx (panelBottom + pad - m_pageRect.top);

    //  The sheet's minimum width is the list and the widest card's options,
    //  so the sheet opens wide enough for every slot and card.
    SetMinContentWidthPx (pad + listW + s.ToPx (s_kPanelGapDp) + GetPanelMinWidthPx() + pad);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::GetFirstShownSlot
//
//  The machine's first slot: 0, the Language Card's, on an Apple II, and 1
//  on the Apple ///.
//
////////////////////////////////////////////////////////////////////////////////

int SlotsPage::GetFirstShownSlot() const
{
    return (m_state != nullptr) ? std::clamp (m_state->GetMachineInfo().firstSlot, kFirstSlot, kLastSlot) : kFirstSlot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::GetLastShownSlot
//
////////////////////////////////////////////////////////////////////////////////

int SlotsPage::GetLastShownSlot() const
{
    return (m_state != nullptr) ? std::clamp (m_state->GetMachineInfo().lastSlot, GetFirstShownSlot(), kLastSlot) : kLastSlot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::GetRowRect
//
//  A slot's row in the list, in page coordinates. The rows touch, so the
//  selected one joins the panel's outline.
//
////////////////////////////////////////////////////////////////////////////////

RECT SlotsPage::GetRowRect (int row) const
{
    const DxuiDpiScaler  & s     = m_scaler;
    int                    shown = row - (GetFirstShownSlot() - kFirstSlot);
    int                    left  = m_baseRect.left + s.ToPx (s_kPagePadDp);
    int                    top   = m_baseRect.top  + s.ToPx (s_kPagePadDp) + shown * s.ToPx (s_kRowPitchDp);



    return MakeRect (left, top, GetListWidthPx(), s.ToPx (s_kRowPitchDp));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::GetRowLabelRect
//
//  Where a row's "Slot n:" is, inside the row's left end.
//
////////////////////////////////////////////////////////////////////////////////

RECT SlotsPage::GetRowLabelRect (int row) const
{
    RECT  rect = GetRowRect (row);
    int   left = rect.left + m_scaler.ToPx (DxuiComboBox::kTextInsetDip);



    int   width = (m_slotLabelPx > 0) ? m_slotLabelPx : m_scaler.ToPx (s_kSlotLabelDp);



    return MakeRect (left, rect.top, width, rect.bottom - rect.top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::PlaceAdviceTips
//
//  Each note icon just past where its dropdown's text ends, cut short or
//  not, inside the dropdown's frame.
//
////////////////////////////////////////////////////////////////////////////////

void SlotsPage::PlaceAdviceTips (IDxuiTextRenderer & text)
{
    for (size_t i = 0; i < kSlotCount; i++)
    {
        RECT  box  = m_rowDropdowns[i].GetBounds();
        int   left = (int) std::ceil (m_rowDropdowns[i].GetTextRightPx (text)) + m_scaler.ToPx (s_kAdviceGapDp);

        if (m_adviceTips[i].IsVisible())
        {
            m_adviceTips[i].Layout (MakeRect (left, box.top, m_scaler.ToPx (s_kAdviceIconDp), box.bottom - box.top), m_scaler);
            left += m_scaler.ToPx (s_kAdviceIconDp) + m_scaler.ToPx (s_kAdviceGapDp);
        }

        if (m_runningTips[i].IsVisible())
        {
            m_runningTips[i].Layout (MakeRect (left, box.top, m_scaler.ToPx (s_kAdviceIconDp), box.bottom - box.top), m_scaler);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::MeasureColumns
//
//  The width of "Slot n:" and of the list, measured in the face the theme
//  draws the page in. Every row's box is the width at which the longest card
//  in any slot's list is drawn whole (GetWidthForTextPx) with the arrow, and
//  a note icon after it on a row that has one. The list is that wide
//  whichever slot is selected and whichever card is in it, so selecting a
//  slot or changing a card never moves the panel. Nothing caps the list: the page's minimum width grows
//  instead.
//
////////////////////////////////////////////////////////////////////////////////

void SlotsPage::MeasureColumns()
{
    const DxuiDpiScaler  & s       = m_scaler;
    int                    labelPx = 0;
    int                    boxPx   = 0;
    float                  textPx  = 0.0f;



    for (size_t i = 0; i < kSlotCount; i++)
    {
        DxuiComboBox  & box = m_rowDropdowns[i];

        box.Layout (box.GetBounds(), s);
        labelPx = std::max (labelPx, MeasureTextPx (m_rowLabels[i].GetText()));

        for (const std::wstring & item : box.GetItems())
        {
            textPx = std::max (textPx, box.MeasureTextPx (item));
        }
    }

    //  A row with a note has the icon's room in its box's width.
    for (size_t i = 0; i < kSlotCount; i++)
    {
        boxPx = std::max (boxPx, m_rowDropdowns[i].GetWidthForTextPx (textPx, true));
    }

    //  The label is inset by the dropdown's text inset, and the box starts
    //  the advice gap past it (Relayout), so the list is the label, the gap,
    //  the widest box and the row's insets.
    labelPx       = std::max (labelPx + s.ToPx (DxuiComboBox::kTextInsetDip), s.ToPx (s_kSlotLabelDp));
    m_slotLabelPx = labelPx;
    m_listWidthPx = labelPx + s.ToPx (s_kAdviceGapDp) + boxPx + 2 * s.ToPx (s_kRowInsetDp);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::GetPanelMinWidthPx
//
//  The narrowest the panel can be with no control of any card clipped or cut
//  short: the Super Serial Card in every mode, the Uthernet II, the Disk II,
//  and every storage card in the catalog, whichever card is selected. Each
//  is its label column, then its widest control. A dropdown fits its longest
//  item whole; a drive's timing checkbox fits its indent and label; the
//  firmware choice, which spans the panel, fits each label on one line.
//
////////////////////////////////////////////////////////////////////////////////

int SlotsPage::GetPanelMinWidthPx()
{
    const DxuiDpiScaler  & s         = m_scaler;
    DxuiComboBox         & probe     = m_countDropdown;
    int                    labelGap  = s.ToPx (s_kLabelGapDp);
    int                    labelMin  = s.ToPx (s_kSlotLabelDp);
    int                    countPx   = MeasureTextPx (m_countLabel.GetText());
    int                    timingPx  = s.ToPx (s_kIndentDp) + s.ToPx (s_kCheckboxBoxDp) + MeasureTextPx (m_timingBoxes[0].GetLabel());
    int                    widest    = 0;



    probe.Layout (probe.GetBounds(), s);

    widest = std::max (m_serial.GetLargestMinWidthPx (s), m_network.GetMinWidthPx (s));

    //  The Disk II: its number of drives.
    widest = std::max (widest, std::max (countPx, labelMin) + labelGap + probe.GetWidthForTextPx (probe.MeasureTextPx (L"2"), true));

    //  The memory expansion card: its size.
    for (int size : MemoryExpansionCard::GetMemorySizes (MemoryExpansionCard::Form::SlotCard))
    {
        int  sizePx = probe.GetWidthForTextPx (probe.MeasureTextPx (MemoryExpansionCard::GetSizeText (size)), true);

        widest = std::max (widest, std::max (MeasureTextPx (s_kpszMemoryLabel), labelMin) + labelGap + sizePx);
    }

    for (const BlockCardSpec & card : BlockDeviceCatalog::GetCards())
    {
        bool   isScsi    = std::string (card.device) == kpszAppleScsiCardDevice;
        bool   hasTiming = false;
        int    labelPx   = countPx;
        int    need      = 0;
        float  textPx    = std::max (probe.MeasureTextPx (L"Not connected"), probe.MeasureTextPx (std::to_wstring (card.portCount)));

        for (int port = 0; port < card.portCount && port < (int) kMaxPorts; port++)
        {
            labelPx = std::max (labelPx, MeasureTextPx (GetPortLabel (isScsi, (size_t) port)));
        }

        for (const char * device : card.drives)
        {
            const BlockDriveSpec  * drive = BlockDeviceCatalog::FindDrive (device);

            textPx    = std::max (textPx, probe.MeasureTextPx (Widen ((drive != nullptr) ? drive->label : device)));
            hasTiming = hasTiming || (drive != nullptr && drive->hasRealTiming);
        }

        need   = std::max (probe.GetWidthForTextPx (textPx, true), hasTiming ? timingPx : 0);
        widest = std::max (widest, std::max (labelPx, labelMin) + labelGap + need);

        if (card.hasCassoFirmware)
        {
            widest = std::max (widest, m_firmware.GetMinWidthPx (s));
        }
    }

    return widest;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::GetDetailLabelColumnPx
//
//  The label column of the selected card's options: the serial or network
//  page's column, or the widest visible drive count or port label plus the
//  gap before the controls.
//
////////////////////////////////////////////////////////////////////////////////

int SlotsPage::GetDetailLabelColumnPx() const
{
    int  widest = 0;



    if (IsSerialSelected())
    {
        return m_serial.GetLabelColumnPx (m_scaler);
    }

    if (IsNetworkSelected())
    {
        return m_network.GetLabelColumnPx (m_scaler);
    }

    widest = MeasureTextPx (m_countLabel.GetText());

    for (size_t port = 0; port < m_portRows; port++)
    {
        widest = std::max (widest, MeasureTextPx (m_portLabels[port].GetText()));
    }

    return std::max (widest, m_scaler.ToPx (s_kSlotLabelDp)) + m_scaler.ToPx (s_kLabelGapDp);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::GetListWidthPx
//
////////////////////////////////////////////////////////////////////////////////

int SlotsPage::GetListWidthPx() const
{
    return (m_listWidthPx > 0) ? m_listWidthPx : m_scaler.ToPx (s_kListWidthDp);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::MeasureTextPx
//
////////////////////////////////////////////////////////////////////////////////

int SlotsPage::MeasureTextPx (const std::wstring & str) const
{
    float    widthDip = 0.0f;
    HRESULT  hr       = DxuiTextRenderer::MeasureLineDip (str.c_str(), s_kTextDip, DxuiTheme::GetUiFace(), DxuiFontWeight::Normal, widthDip);



    IGNORE_RETURN_VALUE (hr, S_OK);

    return (int) std::ceil (m_scaler.ToPxf (widthDip));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::Paint
//
//  The controls, then one rounded outline around the selected slot's
//  controls and the selected row in the list, so the row reads as a tab of
//  the panel.
//
////////////////////////////////////////////////////////////////////////////////

void SlotsPage::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT                     row       = GetRowRect (m_selectedSlot - kFirstSlot);
    RECT                     panel     = m_panelRect;
    float                    thickness = m_scaler.ToPxf (1.0f);
    int                      inset     = m_scaler.ToPx (s_kRowInsetDp);
    uint32_t                 argb      = DxuiColor::Mix (theme.ContentSelection(), theme.Foreground(), s_kOutlineBrighten);
    std::vector<DxuiPointF>  points;



    PlaceAdviceTips (text);
    DxuiPanel::Paint (painter, text, theme);

    if (panel.right <= panel.left)
    {
        return;
    }

    // Clockwise from the panel's top left. With the row in view, the points
    // on the panel's left side step out around the row and back, so one
    // outline encloses both. A row level with the panel's top or bottom
    // replaces that corner with no step.
    row.top    += inset;
    row.bottom -= inset;

    if (row.bottom > row.top)
    {
        panel.top    = std::min (panel.top,    row.top);
        panel.bottom = std::max (panel.bottom, row.bottom);
    }

    points.push_back ({ (float) panel.left,  (float) panel.top    });
    points.push_back ({ (float) panel.right, (float) panel.top    });
    points.push_back ({ (float) panel.right, (float) panel.bottom });
    points.push_back ({ (float) panel.left,  (float) panel.bottom });

    if (row.bottom > row.top)
    {
        if (row.bottom < panel.bottom)
        {
            points.push_back ({ (float) panel.left, (float) row.bottom });
        }
        else
        {
            points.pop_back();
        }

        points.push_back ({ (float) row.left, (float) row.bottom });
        points.push_back ({ (float) row.left, (float) row.top    });

        if (row.top > panel.top)
        {
            points.push_back ({ (float) panel.left, (float) row.top });
        }
        else
        {
            points.erase (points.begin());
        }
    }

    for (const DxuiRoundedOutline::Segment & segment : DxuiRoundedOutline::GetSegments (points, m_scaler.ToPxf ((float) s_kPanelRadiusDp)))
    {
        painter.DrawLine (segment.from.x, segment.from.y, segment.to.x, segment.to.y, thickness, argb);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::OnMouse
//
//  A press on another slot's row, its dropdown included, selects that slot
//  and moves the focus to its dropdown without opening it. A press on the
//  selected slot's dropdown opens it, and one on its label focuses it.
//
//  In a dialog the window focuses the dropdown under a press before the
//  press reaches the page, which selects its slot. m_newlyFocused indicates
//  that slot, so the press is still treated as one on another slot.
//
////////////////////////////////////////////////////////////////////////////////

bool SlotsPage::OnMouse (const DxuiMouseEvent & ev)
{
    POINT  pt      = ev.positionDip;
    bool   handled = false;



    if (ev.kind == DxuiMouseEventKind::Move)
    {
        m_newlyFocused = -1;
    }

    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left)
    {
        for (int row = 0; row < (int) kSlotCount && !handled; row++)
        {
            RECT  rowRect   = GetRowRect (row);
            RECT  labelRect = GetRowLabelRect (row);

            if (!IsSlotShown (row + kFirstSlot) || !PtInRect (&rowRect, pt))
            {
                continue;
            }

            if (row + kFirstSlot != m_selectedSlot || row + kFirstSlot == m_newlyFocused || PtInRect (&labelRect, pt))
            {
                FocusRow (row + kFirstSlot);
                handled = true;
            }

            break;
        }
    }

    if (!handled)
    {
        handled = DxuiPropertyPage::OnMouse (ev);
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::FocusRow
//
//  Selects a slot and moves the focus to its dropdown.
//
////////////////////////////////////////////////////////////////////////////////

void SlotsPage::FocusRow (int slot)
{
    if (slot != m_selectedSlot)
    {
        SelectSlot (slot);
    }

    // Only the slot moved to keeps the look of having the focus.
    for (int other = kFirstSlot; other <= kLastSlot; other++)
    {
        if (other != slot)
        {
            GetSlotDropdown (other).SetFocused (false);
        }
    }

    if (m_onFocusRequest)
    {
        m_onFocusRequest (&GetSlotDropdown (slot));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::GetSelectedEntry
//
//  The hardware entry of the card in the selected slot, or -1.
//
////////////////////////////////////////////////////////////////////////////////

int SlotsPage::GetSelectedEntry() const
{
    return (m_state != nullptr) ? FindInstalled (m_state->GetHardware(), m_selectedSlot) : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::IsDiskIiSelected
//
////////////////////////////////////////////////////////////////////////////////

bool SlotsPage::IsDiskIiSelected() const
{
    int  entry = GetSelectedEntry();



    return entry >= 0 && m_state->GetHardware()[(size_t) entry].type == "disk-ii";
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::IsSerialSelected
//
////////////////////////////////////////////////////////////////////////////////

bool SlotsPage::IsSerialSelected() const
{
    int  entry = GetSelectedEntry();



    return entry >= 0 && m_state->GetHardware()[(size_t) entry].type == kpszSuperSerialCardDevice;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::IsNetworkSelected
//
////////////////////////////////////////////////////////////////////////////////

bool SlotsPage::IsNetworkSelected() const
{
    int  entry = GetSelectedEntry();



    return entry >= 0 && m_state->GetHardware()[(size_t) entry].type == SettingsPanelState::kpszNetworkCardDevice;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::IsMemorySelected
//
////////////////////////////////////////////////////////////////////////////////

bool SlotsPage::IsMemorySelected() const
{
    int  entry = GetSelectedEntry();



    return entry >= 0 && m_state->GetHardware()[(size_t) entry].type == kpszMemoryExpansionDevice;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::SelectSlot
//
////////////////////////////////////////////////////////////////////////////////

void SlotsPage::SelectSlot (int slot)
{
    m_selectedSlot = std::clamp (slot, GetFirstShownSlot(), GetLastShownSlot());
    m_prompt.clear();

    //  Only the selected slot's card is drawn as a dropdown. The others read
    //  as plain text until their row is selected.
    for (int other = kFirstSlot; other <= kLastSlot; other++)
    {
        GetSlotDropdown (other).SetQuiet (other != m_selectedSlot);
    }

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::ChooseCard
//
//  A card the machine can't host is not put in; the prompt lists the
//  machines that can. Any other card goes straight in; Cancel on the
//  sheet undoes it.
//
////////////////////////////////////////////////////////////////////////////////

void SlotsPage::ChooseCard (int choice)
{
    int          entry   = GetSelectedEntry();
    std::string  current = (entry >= 0) ? m_state->GetHardware()[(size_t) entry].type : std::string();



    if (m_state == nullptr || choice < 0 || choice >= (int) m_cardChoices.size())
    {
        return;
    }

    if (m_cardChoices[(size_t) choice].isHeading)
    {
        return;
    }

    if (!m_cardChoices[(size_t) choice].allowed)
    {
        m_prompt = m_cardChoices[(size_t) choice].tip;
        Rebuild();
        return;
    }

    if (m_selectedSlot == s_kLanguageCardSlot)
    {
        m_state->SetLanguageCard (choice == 1);
        OnEdited (S_OK);
        return;
    }

    // A slot with a running card lists that card again.
    if (m_cardChoices[(size_t) choice].device == current)
    {
        Rebuild();
        return;
    }

    // A copy: the edit rebuilds the list of choices.
    ApplyCard (std::string (m_cardChoices[(size_t) choice].device));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::ApplyCard
//
////////////////////////////////////////////////////////////////////////////////

void SlotsPage::ApplyCard (const std::string & device)
{
    std::wstring  error;
    HRESULT       hr     = m_state->SetSlotCard (m_selectedSlot, device, error);
    int           change = GetRunningChange (m_selectedSlot);



    //  The slot lists the card picked from here on, the one OK applies,
    //  and not the running card it listed when the sheet opened.
    if (SUCCEEDED (hr) && change >= 0)
    {
        m_runningChanges.erase (m_runningChanges.begin() + change);
    }

    OnEdited (hr, error);

    if (SUCCEEDED (hr) && !device.empty() && m_onCardChosen)
    {
        m_onCardChosen (device);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::ChoosePortDrive
//
//  Choice 0 is no drive on the port; the others are the card's kinds of
//  drive, in the order the dropdown lists them.
//
////////////////////////////////////////////////////////////////////////////////

void SlotsPage::ChoosePortDrive (size_t port, int choice)
{
    int                    entry  = GetSelectedEntry();
    const BlockCardSpec  * card   = (entry >= 0) ? BlockDeviceCatalog::FindPortCard (m_state->GetHardware()[(size_t) entry].type) : nullptr;
    std::string            device;



    if (card == nullptr || choice < 0 || (size_t) choice > card->drives.size())
    {
        return;
    }

    device = (choice > 0) ? std::string (card->drives[(size_t) choice - 1]) : std::string();

    OnEdited (m_state->SetPortDrive ((size_t) entry, port, device));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::ChooseDriveCount
//
//  The number of drives connected to the card, from the dropdown's
//  position. For a memory expansion card, the dropdown is its memory size.
//
////////////////////////////////////////////////////////////////////////////////

void SlotsPage::ChooseDriveCount (int choice)
{
    int  entry = GetSelectedEntry();
    int  count = choice + m_countBase;



    if (entry < 0 || choice < 0)
    {
        return;
    }

    if (IsMemorySelected())
    {
        std::span<const int>  sizes = MemoryExpansionCard::GetMemorySizes (MemoryExpansionCard::Form::SlotCard);
        HRESULT               hr    = S_OK;

        if ((size_t) choice < sizes.size())
        {
            hr = m_state->SetCardMemoryKB ((size_t) entry, sizes[(size_t) choice]);
            OnEdited (hr);
        }
    }
    else if (IsDiskIiSelected())
    {
        m_state->SetSecondDriveAttached (count >= 2);
        OnEdited (S_OK);
    }
    else
    {
        const HardwareEntry  & e    = m_state->GetHardware()[(size_t) entry];
        const BlockCardSpec  * card = BlockDeviceCatalog::FindCard (e.type);
        HRESULT                hr   = S_OK;

        if (card != nullptr && card->isChain)
        {
            hr = m_state->SetChainCount ((size_t) entry, (size_t) count);
        }

        // A card whose ports each take its one kind of drive has the first
        // `count` ports filled.
        for (size_t port = 0; card != nullptr && !card->isChain && SUCCEEDED (hr) && port < (size_t) card->portCount; port++)
        {
            hr = m_state->SetPortDrive ((size_t) entry, port, ((int) port < count) ? std::string (card->drives[0]) : std::string());
        }

        OnEdited (hr);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::SetAppleFirmware
//
////////////////////////////////////////////////////////////////////////////////

void SlotsPage::SetAppleFirmware (bool isApple)
{
    int  entry = GetSelectedEntry();



    if (entry >= 0)
    {
        OnEdited (m_state->SetCassoFirmware ((size_t) entry, !isApple));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotsPage::OnEdited
//
//  An edit's error stays in the prompt. A reset the edit takes is reported
//  by the sheet, beside its OK button.
//
////////////////////////////////////////////////////////////////////////////////

void SlotsPage::OnEdited (HRESULT hr, const std::wstring & error)
{
    m_prompt = SUCCEEDED (hr) ? std::wstring() : error;

    Rebuild();
}
