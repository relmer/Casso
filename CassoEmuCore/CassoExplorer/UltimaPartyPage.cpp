#include "Pch.h"

#include "CassoExplorer/UltimaPartyPage.h"
#include "CassoExplorer/Model/UltimaCharacterText.h"
#include "CassoExplorer/UltimaAddItemsDialog.h"
#include "CassoExplorer/Window/ExplorerTextStyles.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPageTabs::SetLabels
//
////////////////////////////////////////////////////////////////////////////////

void UltimaPageTabs::SetLabels (IDxuiTextRenderer * text, std::vector<std::wstring> labels)
{
    m_text   = text;
    m_labels = std::move (labels);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPageTabs::Layout
//
////////////////////////////////////////////////////////////////////////////////

void UltimaPageTabs::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    std::vector<Tab>  tabs;
    int               x        = boundsPx.left;
    int               selected = (std::max) (0, GetSelected());



    for (const std::wstring & label : m_labels)
    {
        HRESULT  hr     = S_OK;
        float    width  = 0.0f;
        float    height = 0.0f;
        int      right  = 0;

        if (m_text != nullptr)
        {
            hr = m_text->MeasureString (label.c_str(), kLabelFontDip, GetLabelFace(), width, height);
            IGNORE_RETURN_VALUE (hr, S_OK);
        }

        right = x + (int) std::ceil (scaler.ToPxf (width + 2.0f * s_kPadDip));
        tabs.push_back ({ RECT { x, boundsPx.top, right, boundsPx.bottom }, label, nullptr });
        x = right;
    }

    SetTabs     (std::move (tabs));
    SetSelected (selected);
    DxuiTabStrip::Layout (boundsPx, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPartyPage::Create
//
////////////////////////////////////////////////////////////////////////////////

void UltimaPartyPage::Create (const UltimaPageHost & host, UltimaEditSession & session, size_t entry)
{
    m_host    = host;
    m_session = &session;
    m_entry   = entry;

    m_fields.Init (host, session);
    CreateFields();
    StyleLabels();

    for (AppleFilePropertiesPanel * part : { &m_header, &m_supplies, &m_noColumn, &m_inventoryPart, &m_virtuesPart, &m_questPart, &m_flagsPart, &m_notePart })
    {
        part->SetRowGapDip      (s_kRowGapDip);
        part->SetLabelWidthDip  (s_kLabelDip);
        part->SetOnChildPressed (host.focus);
    }

    AddHeader();
    AddSupplies();
    AddInventory();
    AddVirtues();
    AddQuestItems();
    m_notePart.Init ({ Row { &m_note, {}, false, s_kNoteDip, true } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPartyPage::GetParts
//
////////////////////////////////////////////////////////////////////////////////

CharacterPanel::Parts UltimaPartyPage::GetParts()
{
    CharacterPanel::Parts  parts;



    parts.header        = &m_header;
    parts.leftColumn    = m_isQuest ? &m_virtuesPart : &m_supplies;
    parts.rightColumn   = m_isQuest ? &m_questPart   : &m_noColumn;
    parts.leftColumnDip = m_isQuest ? s_kVirtuesDip  : s_kWideColumnDip;

    if (m_isQuest)
    {
        parts.sections.push_back (&m_flagsPart);
    }
    else if (m_hasItems)
    {
        parts.sections.push_back (&m_inventoryPart);
    }

    parts.sections.push_back (&m_notePart);

    return parts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPartyPage::CreateFields
//
////////////////////////////////////////////////////////////////////////////////

void UltimaPartyPage::CreateFields()
{
    for (const UltimaField & field : m_session->GetFields (m_entry))
    {
        if (UltimaInventory::IsSupply (field))
        {
            m_fields.AddNumber (field);
        }
        else if (field.id == Id::Virtue)
        {
            std::unique_ptr<DxuiCheckbox>  avatar = std::make_unique<DxuiCheckbox>();

            avatar->SetLabel           (L"Avatar");
            avatar->SetSingleLineLabel (true);
            avatar->SetOnChange        ([this, field] (bool isChecked) { if (!m_isLoading) { m_session->SetAvatar (m_entry, field, isChecked); m_fields.Load (m_entry); m_host.onChanged(); } });

            m_fields.AddNumber (field);
            m_avatars.push_back (std::move (avatar));
        }
        else if (field.id == Id::QuestItem)
        {
            m_fields.AddChoice (field);
        }
        else if (field.id == Id::Stone || field.id == Id::Rune || field.id == Id::QuestFlag)
        {
            m_fields.AddFlag (field);
        }
        else
        {
            m_hasItems = m_hasItems || UltimaInventory::IsItem (field);
        }
    }

    m_hasQuest = !m_avatars.empty();

    m_items.Init          ({ m_host.theme, m_host.hwnd, m_host.text, m_host.focus });
    m_items.SetOnCount    ([this] (const UltimaField & field, const std::wstring & text) { m_session->SetNumber (m_entry, field, text); FillItems(); m_host.onChanged(); });
    m_addItems.SetOnClick ([this]() { ShowAddItems(); });
    m_move.SetOnClick     ([this]() { m_session->MoveToSafePlace (m_entry); m_host.onChanged(); });

    m_tabs.SetLabels   (m_host.text, { L"Supplies", L"Quest" });
    m_tabs.SetOnChange ([this] (int page) { m_isQuest = page == 1; m_onPage(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPartyPage::StyleLabels
//
////////////////////////////////////////////////////////////////////////////////

void UltimaPartyPage::StyleLabels()
{
    for (DxuiLabel * label : { &m_count, &m_members, &m_location, &m_transport })
    {
        ExplorerTextStyles::Apply (*label, ExplorerTextStyles::kFormLabel);
        label->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    }

    for (DxuiLabel * label : { &m_locationLabel, &m_transportLabel, &m_suppliesLabel, &m_inventoryLabel, &m_virtuesLabel, &m_questLabel, &m_stonesLabel, &m_runesLabel })
    {
        UltimaFieldControls::StyleLabel (*label);
    }

    for (DxuiLabel * heading : { &m_suppliesLabel, &m_inventoryLabel, &m_virtuesLabel, &m_questLabel })
    {
        heading->SetFontSizeDip (s_kHeadingFontDip);
    }

    ExplorerTextStyles::Apply (m_name, ExplorerTextStyles::kPropertiesName);
    m_name.SetFontSizeDip  (s_kNameFontDip);
    m_name.SetFontWeight   (DxuiFontWeight::Bold);
    m_name.SetTextAlign    (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    m_count.SetTextAlign   (DxuiTextHAlign::Right, DxuiTextVAlign::Center);
    m_members.SetTextRole  (DxuiTextRole::Muted);

    ExplorerTextStyles::Apply (m_note, ExplorerTextStyles::kFormNote);
    m_note.SetTextAlign   (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    m_note.SetElideHeight (true);

    m_name.SetText           (L"Party");
    m_locationLabel.SetText  (L"Location");
    m_transportLabel.SetText (L"Transport");
    m_suppliesLabel.SetText  (L"Supplies");
    m_inventoryLabel.SetText (L"Inventory");
    m_virtuesLabel.SetText   (L"Virtues");
    m_questLabel.SetText     (L"Quest items");
    m_stonesLabel.SetText    (L"Stones");
    m_runesLabel.SetText     (L"Runes");
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPartyPage::AddHeader
//
////////////////////////////////////////////////////////////////////////////////

void UltimaPartyPage::AddHeader()
{
    std::vector<Row>  rows = { Row { nullptr, { { &m_name, 0 }, { &m_count, s_kCountDip, true } }, false, s_kRowDip, true },
                               Row { nullptr, { { &m_members, 0 } }, false, s_kLineDip, true } };



    if (m_hasQuest)
    {
        rows.push_back ({ nullptr, { { &m_tabs, 0 } }, false, s_kTabsDip, true });
    }

    m_header.Init (std::move (rows));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPartyPage::AddSupplies
//
//  The place, then the supplies, two in a row.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaPartyPage::AddSupplies()
{
    std::vector<Row>  rows  = { Row { &m_locationLabel,  { { &m_location,  0 }, { &m_move, CharacterPanel::GetButtonWidthDip ({ &m_move }), true, s_kButtonTallDip } }, false, s_kButtonRowDip },
                                Row { &m_transportLabel, { { &m_transport, 0 } }, false, s_kRowDip } };
    size_t            count = 0;



    for (const std::unique_ptr<UltimaFieldControls::Number> & number : m_fields.GetNumbers())
    {
        if (number->field.id == Id::Virtue)
        {
            continue;
        }

        if (count == 0)
        {
            rows.push_back ({ &m_suppliesLabel, {}, true, s_kHeadingDip, true });
        }

        if (count % s_kSuppliesInRow == 0)
        {
            rows.push_back ({ &number->label, { { &number->input, s_kSupplyDip } }, false, s_kRowDip });
        }
        else
        {
            rows.back().fields.push_back ({ &number->label, s_kSecondLabelDip });
            rows.back().fields.push_back ({ &number->input, s_kSupplyDip });
        }

        count++;
    }

    m_supplies.Init (std::move (rows));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPartyPage::AddInventory
//
////////////////////////////////////////////////////////////////////////////////

void UltimaPartyPage::AddInventory()
{
    int  buttonDip = CharacterPanel::GetButtonWidthDip ({ &m_addItems });



    m_inventoryPart.Init ({ Row { nullptr, { { &m_inventoryLabel, 0 }, { &m_addItems, buttonDip, true, s_kButtonTallDip } }, false, s_kButtonRowDip, true },
                            Row { nullptr, { { &m_items, 0 } }, false, s_kItemListDip, true } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPartyPage::AddVirtues
//
////////////////////////////////////////////////////////////////////////////////

void UltimaPartyPage::AddVirtues()
{
    std::vector<Row>  rows = { Row { &m_virtuesLabel, {}, false, s_kHeadingDip, true } };



    for (size_t i = 0; i < m_avatars.size(); i++)
    {
        UltimaFieldControls::Number  * number = m_fields.FindNumber (Id::Virtue, (int) i);

        rows.push_back ({ &number->label, { { &number->input, s_kVirtueDip }, { m_avatars[i].get(), s_kAvatarDip } }, false, s_kRowDip });
    }

    m_virtuesPart.SetLabelWidthDip (s_kVirtueLabelDip);
    m_virtuesPart.Init (std::move (rows));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPartyPage::AddQuestItems
//
////////////////////////////////////////////////////////////////////////////////

void UltimaPartyPage::AddQuestItems()
{
    std::vector<Row>  rows  = { Row { &m_questLabel, {}, false, s_kHeadingDip, true } };
    std::vector<Row>  flags;



    for (const std::unique_ptr<UltimaFieldControls::Choice> & choice : m_fields.GetChoices())
    {
        rows.push_back ({ &choice->label, { { &choice->combo, s_kQuestComboDip } }, false, s_kRowDip });
    }

    for (const std::unique_ptr<UltimaFieldControls::Flag> & flag : m_fields.GetFlags())
    {
        if (flag->field.id == Id::QuestFlag)
        {
            rows.push_back ({ nullptr, { { &flag->box, s_kQuestFlagDip } }, false, s_kRowDip, true });
        }
    }

    AddFlagRows (Id::Stone, m_stonesLabel, flags);
    AddFlagRows (Id::Rune,  m_runesLabel,  flags);

    m_questPart.SetLabelWidthDip (s_kQuestLabelDip);
    m_questPart.Init (std::move (rows));
    m_flagsPart.SetLabelWidthDip (s_kFlagLabelDip);
    m_flagsPart.Init (std::move (flags));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPartyPage::AddFlagRows
//
////////////////////////////////////////////////////////////////////////////////

void UltimaPartyPage::AddFlagRows (Id id, DxuiLabel & label, std::vector<Row> & ioRows)
{
    size_t  count = 0;



    for (const std::unique_ptr<UltimaFieldControls::Flag> & flag : m_fields.GetFlags())
    {
        if (flag->field.id != id)
        {
            continue;
        }

        if (count % s_kFlagsInRow == 0)
        {
            ioRows.push_back ({ count == 0 ? &label : nullptr, {}, false, s_kRowDip });
        }

        ioRows.back().fields.push_back ({ &flag->box, s_kFlagDip });
        count++;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPartyPage::Load
//
////////////////////////////////////////////////////////////////////////////////

void UltimaPartyPage::Load (size_t entry)
{
    m_entry     = entry;
    m_isLoading = true;

    for (size_t i = 0; i < m_avatars.size(); i++)
    {
        m_avatars[i]->SetChecked (m_session->GetNumberText (entry, Id::Virtue, (int) i) == L"0");
    }

    m_isLoading = false;
    m_fields.Load (entry);
    FillItems();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPartyPage::FillItems
//
////////////////////////////////////////////////////////////////////////////////

void UltimaPartyPage::FillItems()
{
    m_items.SetRows (UltimaInventory::GetCarriedRows (m_session->GetEdit (m_entry)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPartyPage::ShowAddItems
//
////////////////////////////////////////////////////////////////////////////////

void UltimaPartyPage::ShowAddItems()
{
    if (UltimaAddItemsDialog::Show (m_host.hwnd, m_host.theme, *m_session, m_entry, L"the party"))
    {
        Load (m_entry);
        m_host.onChanged();
        m_host.focus (&m_items.GetList());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPartyPage::Refresh
//
//  The note has the messages of both pages.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaPartyPage::Refresh()
{
    size_t                                  unused   = 0;
    std::vector<UltimaEntryEdit::Problem>   problems = m_session->Validate (m_entry);
    std::vector<std::wstring>               lines;



    m_fields.Refresh();
    m_inventoryLabel.SetTextRole (DxuiTextRole::Muted);

    for (size_t i = 0; i < m_avatars.size(); i++)
    {
        m_fields.FindNumber (Id::Virtue, (int) i)->input.SetEnabled (!m_avatars[i]->IsChecked());
    }

    for (const UltimaEntryEdit::Problem & problem : problems)
    {
        DxuiLabel  * label = m_fields.FindLabel (problem.id, problem.index);

        (label != nullptr ? label : &m_inventoryLabel)->SetTextRole (DxuiTextRole::Error);
        lines.push_back (problem.message);
    }

    std::ranges::copy (m_session->GetWarnings (m_entry), std::back_inserter (lines));

    if (std::wstring place = m_session->GetSafePlaceNote (m_entry); !place.empty())
    {
        lines.push_back (std::move (place));
    }

    if (!m_hasItems)
    {
        lines.push_back (L"Each character has separate food, gold, and items.");
    }

    m_count.SetText     (UltimaCharacterText::GetPartyRow (m_session->CountMembers(), unused).substr (unused));
    m_members.SetText   (m_session->GetMembersText());
    m_location.SetText  (m_session->GetLocationText  (m_entry));
    m_transport.SetText (m_session->GetTransportText (m_entry));
    m_move.SetEnabled   (m_session->CanMoveToSafePlace (m_entry));
    m_note.SetText      (UltimaCharacterText::JoinLines (lines));
    m_note.SetTextRole  (problems.empty() ? DxuiTextRole::Muted : DxuiTextRole::Error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPartyPage::GetTabOrder
//
//  The controls of the page that isn't displayed are skipped.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> UltimaPartyPage::GetTabOrder()
{
    std::vector<IDxuiControl *>  order;



    if (m_hasQuest)
    {
        order.push_back (&m_tabs);
    }

    order.push_back (&m_move);

    for (const std::unique_ptr<UltimaFieldControls::Number> & number : m_fields.GetNumbers())
    {
        if (number->field.id != Id::Virtue)
        {
            order.push_back (&number->input);
        }
    }

    if (m_hasItems)
    {
        order.insert (order.end(), { &m_addItems, &m_items.GetList(), &m_items.GetCount() });
    }

    for (size_t i = 0; i < m_avatars.size(); i++)
    {
        order.push_back (m_fields.FindControl (Id::Virtue, (int) i));
        order.push_back (m_avatars[i].get());
    }

    for (const std::unique_ptr<UltimaFieldControls::Choice> & choice : m_fields.GetChoices())
    {
        order.push_back (&choice->combo);
    }

    for (Id id : { Id::QuestFlag, Id::Stone, Id::Rune })
    {
        for (const std::unique_ptr<UltimaFieldControls::Flag> & flag : m_fields.GetFlags())
        {
            if (flag->field.id == id)
            {
                order.push_back (&flag->box);
            }
        }
    }

    return order;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPartyPage::GetAccessKeys
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::pair<WPARAM, IDxuiControl *>> UltimaPartyPage::GetAccessKeys()
{
    std::vector<std::pair<WPARAM, IDxuiControl *>>  keys;



    if (m_isQuest)
    {
        keys.push_back ({ 'T', m_fields.FindControl (Id::Virtue) });
        keys.push_back ({ 'Q', m_fields.FindControl (Id::QuestItem) });
        return keys;
    }

    keys.push_back ({ 'V', &m_move });
    keys.push_back ({ 'F', m_fields.FindControl (Id::Food) });

    if (m_hasItems)
    {
        keys.push_back ({ 'I', &m_items.GetList() });
        keys.push_back ({ 'D', &m_addItems });
    }

    return keys;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPartyPage::GetGroupKeys
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::pair<WPARAM, IDxuiControl *>> UltimaPartyPage::GetGroupKeys()
{
    std::vector<std::pair<WPARAM, IDxuiControl *>>  keys;



    if (!m_isQuest)
    {
        return keys;
    }

    for (auto [key, id] : { std::pair { 'B', Id::Stone }, std::pair { 'R', Id::Rune } })
    {
        auto  first = std::ranges::find_if (m_fields.GetFlags(), [id] (const std::unique_ptr<UltimaFieldControls::Flag> & flag) { return flag->field.id == id; });

        if (first != m_fields.GetFlags().end())
        {
            keys.push_back ({ (WPARAM) key, &(*first)->box });
        }
    }

    return keys;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPartyPage::TryGetTip
//
//  Why the move's button is disabled, or the whole note when it is cut off.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaPartyPage::TryGetTip (POINT point, RECT & outBounds, std::wstring & outText) const
{
    RECT  button = m_move.GetBounds();
    RECT  note   = m_note.GetBounds();



    outText.clear();

    if (!m_isQuest && !m_session->CanMoveToSafePlace (m_entry) && PtInRect (&button, point))
    {
        outBounds = button;
        outText   = m_session->CountMembers() == 0 ? UltimaEditSession::s_kNoParty : L"The party is already there, outside Lord British's castle.";
    }
    else if (PtInRect (&note, point) && m_note.IsHeightCutOff())
    {
        outBounds = note;
        outText   = m_note.GetText();
    }

    return !outText.empty();
}
