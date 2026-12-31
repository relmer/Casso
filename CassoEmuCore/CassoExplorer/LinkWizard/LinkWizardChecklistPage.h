#pragma once

#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardPageBase.h"
#include "CassoExplorer/Model/LinkWizardRoutes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardChecklistPage
//
//  What the user has: the Apple model, the connections, and the disks and
//  tools. The model checks and disables its built-in hardware and hides the
//  hardware it cannot have. A card's slot is beside its box, and so is the
//  //c's serial port choice.
//
////////////////////////////////////////////////////////////////////////////////

class LinkWizardChecklistPage : public LinkWizardPageBase
{
public:
    //  The model is chosen on a later page, or on this one.
    bool  HasModelName () const override { return false; }

    LinkWizardChecklistPage (std::wstring title, CassoLinkWizard & wizard);

    void  OnEnterPage () override;
    bool  OnNext      () override;

    //  The model drop-down, and an item's box and slot drop-down, or null.
    DxuiComboBox  * GetModelBox () const { return m_model; }
    DxuiCheckbox  * GetItemBox  (LinkWizardItem item) const;
    DxuiComboBox  * GetSlotBox  (LinkWizardItem item) const;

    //  The checklist's flag for an item, and its slot for a card or its port
    //  for the built-in serial port, or null.
    static bool  & GetFlag (LinkWizardChecklist & checklist, LinkWizardItem item);
    static int   * GetSlot (LinkWizardChecklist & checklist, LinkWizardItem item);

    struct ItemText
    {
        LinkWizardItem    item;
        const wchar_t   * label;
        bool              isConnection;
    };

    static constexpr const wchar_t *  kpszHeading     = L"What do you have?";
    static constexpr const wchar_t *  kpszIntro       = L"Check everything you have. The wizard uses it to pick the quickest way to connect.";
    static constexpr const wchar_t *  kpszModel       = L"Your Apple computer";
    static constexpr const wchar_t *  kpszConnections = L"Connections";
    static constexpr const wchar_t *  kpszDisks       = L"Disks and tools";
    static constexpr const wchar_t *  kpszBrowse      = L"Browse...";
    static constexpr const wchar_t *  kpszSlot        = L"Slot {}";
    static constexpr const wchar_t *  kpszPort1       = L"Port 1 (printer)";
    static constexpr const wchar_t *  kpszPort2       = L"Port 2 (modem)";

    static constexpr int  kModelWidthDip = 340;
    static constexpr int  kBoxWidthDip   = 300;
    static constexpr int  kSlotWidthDip  = 100;
    static constexpr int  kPortWidthDip  = 170;


private:
    struct Item
    {
        LinkWizardItem    item = LinkWizardItem::SuperSerialCard;
        DxuiCheckbox    * box  = nullptr;
        DxuiComboBox    * slot = nullptr;
    };

    void  AddItem       (const ItemText & text);
    void  OnModelChosen (int index);
    void  OnItemChanged (LinkWizardItem item, bool checked);
    void  OnSlotChosen  (LinkWizardItem item, int index);
    void  BrowseSosDisk ();
    void  Sync          ();

    DxuiComboBox       * m_model   = nullptr;
    DxuiButton         * m_browse  = nullptr;
    DxuiLabel          * m_sosPath = nullptr;
    std::vector<Item>    m_items;
};
