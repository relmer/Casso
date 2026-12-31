#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardChecklistPage.h"
#include "CassoExplorer/CassoLinkWizard.h"
#include "CassoExplorer/ILinkWizardHost.h"




//  In AppleModel's order.
static constexpr const wchar_t *  s_kModels[] =
{
    L"Apple II or II Plus",
    L"Apple //e, enhanced //e, or Platinum //e",
    L"Apple //c",
    L"Apple //c Plus",
    L"Apple IIgs",
    L"Apple /// or /// Plus",
};

//  Its connections first, then its disks and tools.
static constexpr LinkWizardChecklistPage::ItemText  s_kItems[] =
{
    { LinkWizardItem::SuperSerialCard, L"Super Serial Card",                                                                            true  },
    { LinkWizardItem::BuiltInSerial,   L"The computer's built-in serial port",                                                            true  },
    { LinkWizardItem::NullModemCable,  L"A null-modem serial cable",                                                                    true  },
    { LinkWizardItem::WifiModem,       L"A Wi-Fi modem",                                                                                true  },
    { LinkWizardItem::AudioCable,      L"An audio cable to the cassette port",                                                          true  },
    { LinkWizardItem::Uthernet2,       L"Uthernet II",                                                                                  true  },
    { LinkWizardItem::Uthernet,        L"Uthernet or LANceGS",                                                                          true  },
    { LinkWizardItem::AdtProDisk,      L"An ADTPro disk that boots on the computer",                                                      false },
    { LinkWizardItem::Blank525,        L"Blank 5.25\" floppies",                                                                        false },
    { LinkWizardItem::Blank35,         L"Blank 3.5\" disks",                                                                            false },
    { LinkWizardItem::FloppyEmulator,  L"A floppy emulator that reads image files, such as Floppy Emu",                                 false },
    { LinkWizardItem::StorageCard,     L"A storage card that reads image files, such as CFFA3000, BOOTI, or A2Pico",                    false },
    { LinkWizardItem::DiskWriter,      L"A drive on your PC that writes Apple disks, such as Applesauce or Greaseweazle",               false },
    { LinkWizardItem::SosDisk,         L"Your Apple /// SOS disk image",                                                                false },
};





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardChecklistPage::LinkWizardChecklistPage
//
////////////////////////////////////////////////////////////////////////////////

LinkWizardChecklistPage::LinkWizardChecklistPage (std::wstring title, CassoLinkWizard & wizard)
    : LinkWizardPageBase (std::move (title), wizard)
{
    std::vector<std::wstring>  models (std::begin (s_kModels), std::end (s_kModels));
    Row                        row;



    AddHeading (kpszHeading);
    AddText    (kpszIntro);
    AddHeading (kpszModel);

    m_model = CreateChild<DxuiComboBox>();
    m_model->SetPopupHost (m_wizard.GetPopupHost());
    m_model->SetItems  (models);
    m_model->SetSelect ([this] (int index) { OnModelChosen (index); });

    row.control  = m_model;
    row.widthDip = kModelWidthDip;
    AddRow (row);

    AddHeading (kpszConnections);

    for (const ItemText & text : s_kItems)
    {
        if (text.isConnection)
        {
            AddItem (text);
        }
    }

    AddHeading (kpszDisks);

    for (const ItemText & text : s_kItems)
    {
        if (!text.isConnection)
        {
            AddItem (text);
        }
    }

    m_browse  = AddButton (kpszBrowse, [this]() { BrowseSosDisk(); }, 0, true);
    m_sosPath = AddText   (std::wstring(), kIndentDip);

    UseListSpacing();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardChecklistPage::AddItem
//
//  A card's box leaves room for its slot drop-down beside it. The built-in
//  serial port's box has its port drop-down beside it.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardChecklistPage::AddItem (const ItemText & text)
{
    LinkWizardItem             item = text.item;
    Item                       added;
    Row                        boxRow;
    Row                        slotRow;
    std::vector<std::wstring>  slots;
    LinkWizardChecklist        probe;



    added.item = item;
    added.box  = CreateChild<DxuiCheckbox> (std::wstring (text.label));
    added.box->SetOnChange ([this, item] (bool checked) { OnItemChanged (item, checked); });

    boxRow.control = added.box;

    //  The SOS disk's Browse button is beside its box.
    if (item == LinkWizardItem::SosDisk)
    {
        boxRow.widthDip = kBoxWidthDip;
    }

    if (GetSlot (probe, item) != nullptr)
    {
        if (item == LinkWizardItem::BuiltInSerial)
        {
            slots = { kpszPort1, kpszPort2 };
        }
        else
        {
            for (int slot = LinkWizardChecklist::kMinSlot; slot <= LinkWizardChecklist::kMaxSlot; slot++)
            {
                slots.push_back (std::vformat (kpszSlot, std::make_wformat_args (slot)));
            }
        }

        added.slot = CreateChild<DxuiComboBox>();
        added.slot->SetPopupHost (m_wizard.GetPopupHost());
        added.slot->SetItems  (slots);
        added.slot->SetSelect ([this, item] (int index) { OnSlotChosen (item, index); });

        boxRow.widthDip   = kBoxWidthDip;
        slotRow.control   = added.slot;
        slotRow.widthDip  = (item == LinkWizardItem::BuiltInSerial) ? kPortWidthDip : kSlotWidthDip;
        slotRow.isBeside  = true;
    }

    AddRow (boxRow);

    if (added.slot != nullptr)
    {
        AddRow (slotRow);
    }

    m_items.push_back (added);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardChecklistPage::GetFlag
//
////////////////////////////////////////////////////////////////////////////////

bool & LinkWizardChecklistPage::GetFlag (LinkWizardChecklist & checklist, LinkWizardItem item)
{
    switch (item)
    {
        case LinkWizardItem::SuperSerialCard: return checklist.hasSuperSerialCard;
        case LinkWizardItem::BuiltInSerial:   return checklist.hasBuiltInSerial;
        case LinkWizardItem::NullModemCable:  return checklist.hasNullModemCable;
        case LinkWizardItem::WifiModem:       return checklist.hasWifiModem;
        case LinkWizardItem::AudioCable:      return checklist.hasAudioCable;
        case LinkWizardItem::Uthernet2:       return checklist.hasUthernet2;
        case LinkWizardItem::Uthernet:        return checklist.hasUthernet;
        case LinkWizardItem::AdtProDisk:      return checklist.hasAdtProDisk;
        case LinkWizardItem::Blank525:        return checklist.hasBlank525;
        case LinkWizardItem::Blank35:         return checklist.hasBlank35;
        case LinkWizardItem::FloppyEmulator:  return checklist.hasFloppyEmulator;
        case LinkWizardItem::StorageCard:     return checklist.hasStorageCard;
        case LinkWizardItem::DiskWriter:      return checklist.hasDiskWriter;
        case LinkWizardItem::SosDisk:         break;
    }

    return checklist.hasSosDisk;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardChecklistPage::GetSlot
//
////////////////////////////////////////////////////////////////////////////////

int * LinkWizardChecklistPage::GetSlot (LinkWizardChecklist & checklist, LinkWizardItem item)
{
    int  * slot = nullptr;



    switch (item)
    {
        case LinkWizardItem::BuiltInSerial:   slot = &checklist.iicPort;       break;
        case LinkWizardItem::SuperSerialCard: slot = &checklist.sscSlot;       break;
        case LinkWizardItem::Uthernet2:       slot = &checklist.uthernet2Slot; break;
        case LinkWizardItem::Uthernet:        slot = &checklist.uthernetSlot;  break;
        default:                                                               break;
    }

    return slot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardChecklistPage::GetItemBox
//
////////////////////////////////////////////////////////////////////////////////

DxuiCheckbox * LinkWizardChecklistPage::GetItemBox (LinkWizardItem item) const
{
    auto  found = std::find_if (m_items.begin(), m_items.end(), [item] (const Item & entry) { return entry.item == item; });



    return (found != m_items.end()) ? found->box : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardChecklistPage::GetSlotBox
//
////////////////////////////////////////////////////////////////////////////////

DxuiComboBox * LinkWizardChecklistPage::GetSlotBox (LinkWizardItem item) const
{
    auto  found = std::find_if (m_items.begin(), m_items.end(), [item] (const Item & entry) { return entry.item == item; });



    return (found != m_items.end()) ? found->slot : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardChecklistPage::OnEnterPage
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardChecklistPage::OnEnterPage()
{
    Sync();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardChecklistPage::OnNext
//
//  The route is chosen from the checklist as the user leaves it, and the
//  checklist is saved, so it comes back next time even when Casso Explorer
//  exits with the wizard open.
//
////////////////////////////////////////////////////////////////////////////////

bool LinkWizardChecklistPage::OnNext()
{
    m_wizard.ChooseRoute();
    m_wizard.GetHost().SaveChecklist (m_wizard.GetChecklist());
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardChecklistPage::OnModelChosen
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardChecklistPage::OnModelChosen (int index)
{
    LinkWizardChecklist  & checklist = m_wizard.GetChecklist();



    if (index < 0 || index >= (int) std::size (s_kModels))
    {
        return;
    }

    checklist.model = (AppleModel) index;
    LinkWizardRoutes::ApplyModel (checklist);

    Sync();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardChecklistPage::OnItemChanged
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardChecklistPage::OnItemChanged (LinkWizardItem item, bool checked)
{
    GetFlag (m_wizard.GetChecklist(), item) = checked;

    Sync();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardChecklistPage::OnSlotChosen
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardChecklistPage::OnSlotChosen (LinkWizardItem item, int index)
{
    int  * slot = GetSlot (m_wizard.GetChecklist(), item);



    if (slot != nullptr && index >= 0)
    {
        *slot = LinkWizardChecklist::kMinSlot + index;     // kMinIIcPort has the same value
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardChecklistPage::BrowseSosDisk
//
//  A disk picked checks the SOS disk item.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardChecklistPage::BrowseSosDisk()
{
    LinkWizardChecklist  & checklist = m_wizard.GetChecklist();
    std::wstring           path      = checklist.sosDiskPath;



    if (!m_wizard.GetHost().BrowseSosDisk (path))
    {
        return;
    }

    checklist.sosDiskPath = path;
    checklist.hasSosDisk  = true;

    Sync();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardChecklistPage::Sync
//
//  The controls from the checklist: a locked item checked and disabled, a
//  hidden one gone, and a card's slot enabled while its box is checked. The
//  built-in serial port's drop-down is visible on the //c and //c Plus only,
//  and is enabled there because its box is locked checked. The SOS disk's
//  path is listed under its box.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardChecklistPage::Sync()
{
    LinkWizardChecklist  & checklist = m_wizard.GetChecklist();
    bool                   isApple3  = checklist.model == AppleModel::Apple3;



    m_model->SetSelected ((int) checklist.model);

    for (Item & entry : m_items)
    {
        bool    hidden  = LinkWizardRoutes::IsHidden (checklist.model, entry.item);
        bool    locked  = LinkWizardRoutes::IsLocked (checklist.model, entry.item);
        bool    checked = locked || GetFlag (checklist, entry.item);
        int   * slot    = GetSlot (checklist, entry.item);
        bool    isIIc   = checklist.model == AppleModel::AppleIIc || checklist.model == AppleModel::AppleIIcPlus;
        bool    showBox = entry.item != LinkWizardItem::BuiltInSerial || isIIc;



        entry.box->SetVisible (!hidden);
        entry.box->SetChecked (checked);
        entry.box->SetEnabled (!locked);

        if (entry.slot != nullptr && slot != nullptr)
        {
            entry.slot->SetVisible  (!hidden && showBox);
            entry.slot->SetEnabled  (checked);
            entry.slot->SetSelected (*slot - LinkWizardChecklist::kMinSlot);
        }
    }

    m_browse->SetVisible  (isApple3);
    m_sosPath->SetVisible (isApple3 && !checklist.sosDiskPath.empty());
    m_sosPath->SetText    (L"\"" + checklist.sosDiskPath + L"\"");

    Relayout();
}





