#include "Pch.h"

#include "CassoExplorer/UltimaFieldControls.h"
#include "CassoExplorer/CharacterPanel.h"
#include "CassoExplorer/Window/ExplorerTextStyles.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFieldControls::Init
//
////////////////////////////////////////////////////////////////////////////////

void UltimaFieldControls::Init (const UltimaPageHost & host, UltimaEditSession & session)
{
    m_host    = host;
    m_session = &session;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFieldControls::HasSpin
//
//  Up and down buttons are for small numbers only.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaFieldControls::HasSpin (const UltimaField & field)
{
    constexpr int64_t  kMostSmall = 255;



    return field.id != Id::Food && field.id != Id::Gold && field.id != Id::Experience && field.id != Id::HitPointsLeft && field.id != Id::HitPointsMost && field.most <= kMostSmall;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFieldControls::StyleInput
//
////////////////////////////////////////////////////////////////////////////////

void UltimaFieldControls::StyleInput (DxuiTextInput & input, const UltimaPageHost & host)
{
    input.SetTheme        (host.theme);
    input.SetHwnd         (host.hwnd);
    input.SetTextRenderer (host.text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFieldControls::StyleLabel
//
////////////////////////////////////////////////////////////////////////////////

void UltimaFieldControls::StyleLabel (DxuiLabel & label)
{
    ExplorerTextStyles::Apply (label, ExplorerTextStyles::kPropertiesLabel);
    label.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFieldControls::AddNumber
//
////////////////////////////////////////////////////////////////////////////////

void UltimaFieldControls::AddNumber (const UltimaField & field)
{
    std::unique_ptr<Number>  number = std::make_unique<Number>();
    Number                 * raw    = number.get();



    raw->field = field;
    raw->label.SetText (field.label);
    StyleLabel (raw->label);
    StyleInput (raw->input, m_host);
    CharacterPanel::GroupDigits (raw->input);
    raw->input.SetMaxLength (std::to_wstring (UltimaFields::GetMost (field.encoding)).size());
    raw->input.SetOnChange  ([this, raw] (const std::wstring & text) { OnNumber (*raw, text); });
    m_numbers.push_back (std::move (number));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFieldControls::AddChoice
//
////////////////////////////////////////////////////////////////////////////////

void UltimaFieldControls::AddChoice (const UltimaField & field)
{
    std::unique_ptr<Choice>  choice = std::make_unique<Choice>();
    Choice                 * raw    = choice.get();



    raw->field = field;
    raw->label.SetText (field.label);
    StyleLabel (raw->label);
    raw->combo.SetPopupHost (m_host.popups);
    raw->combo.SetSelect    ([this, raw] (int index) { OnChoice (*raw, index); });
    m_choices.push_back (std::move (choice));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFieldControls::AddFlag
//
////////////////////////////////////////////////////////////////////////////////

void UltimaFieldControls::AddFlag (const UltimaField & field)
{
    std::unique_ptr<Flag>  flag = std::make_unique<Flag>();
    Flag                 * raw  = flag.get();



    raw->field = field;
    raw->box.SetLabel           (field.label);
    raw->box.SetSingleLineLabel (true);
    raw->box.SetOnChange        ([this, raw] (bool isChecked) { OnFlag (*raw, isChecked); });
    m_flags.push_back (std::move (flag));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFieldControls::FindNumber
//
////////////////////////////////////////////////////////////////////////////////

UltimaFieldControls::Number * UltimaFieldControls::FindNumber (Id id, int index) const
{
    auto  found = std::ranges::find_if (m_numbers, [id, index] (const std::unique_ptr<Number> & number) { return number->field.id == id && number->field.index == index; });



    return found == m_numbers.end() ? nullptr : found->get();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFieldControls::FindChoice
//
////////////////////////////////////////////////////////////////////////////////

UltimaFieldControls::Choice * UltimaFieldControls::FindChoice (Id id, int index) const
{
    auto  found = std::ranges::find_if (m_choices, [id, index] (const std::unique_ptr<Choice> & choice) { return choice->field.id == id && choice->field.index == index; });



    return found == m_choices.end() ? nullptr : found->get();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFieldControls::FindControl
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * UltimaFieldControls::FindControl (Id id, int index) const
{
    Number        * number  = FindNumber (id, index);
    Choice        * choice  = FindChoice (id, index);
    IDxuiControl  * control = nullptr;



    if (number != nullptr)
    {
        control = &number->input;
    }
    else if (choice != nullptr)
    {
        control = &choice->combo;
    }

    return control;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFieldControls::FindLabel
//
////////////////////////////////////////////////////////////////////////////////

DxuiLabel * UltimaFieldControls::FindLabel (Id id, int index)
{
    Number     * number = FindNumber (id, index);
    Choice     * choice = FindChoice (id, index);
    DxuiLabel  * label  = nullptr;



    if (number != nullptr)
    {
        label = &number->label;
    }
    else if (choice != nullptr)
    {
        label = &choice->label;
    }

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFieldControls::Load
//
////////////////////////////////////////////////////////////////////////////////

void UltimaFieldControls::Load (size_t entry)
{
    m_entry     = entry;
    m_isLoading = true;

    for (const std::unique_ptr<Number> & number : m_numbers)
    {
        LoadNumber (*number);
    }

    for (const std::unique_ptr<Choice> & choice : m_choices)
    {
        LoadChoice (*choice);
    }

    for (const std::unique_ptr<Flag> & flag : m_flags)
    {
        flag->box.SetChecked (m_session->GetEdit (m_entry).Find (flag->field.id, flag->field.index)->edited != 0);
    }

    m_isLoading = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFieldControls::LoadNumber
//
////////////////////////////////////////////////////////////////////////////////

void UltimaFieldControls::LoadNumber (Number & number)
{
    bool  wasLoading = m_isLoading;



    m_isLoading = true;

    if (HasSpin (number.field))
    {
        number.input.SetSpinRange ((int) number.field.least, (int) m_session->GetEdit (m_entry).GetMost (number.field));
    }

    number.input.SetText (m_session->GetNumberText (m_entry, number.field.id, number.field.index));
    m_isLoading = wasLoading;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFieldControls::LoadChoice
//
////////////////////////////////////////////////////////////////////////////////

void UltimaFieldControls::LoadChoice (Choice & choice)
{
    std::vector<std::wstring>  names;
    int                        value = (int) m_session->GetEdit (m_entry).Find (choice.field.id, choice.field.index)->edited;



    choice.values.clear();

    for (auto & [item, name] : m_session->GetChoices (m_entry, choice.field))
    {
        choice.values.push_back (item);
        names.push_back (name);
    }

    choice.combo.SetItems    (names);
    choice.combo.SetSelected ((int) (std::ranges::find (choice.values, value) - choice.values.begin()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFieldControls::OnNumber
//
////////////////////////////////////////////////////////////////////////////////

void UltimaFieldControls::OnNumber (const Number & number, const std::wstring & text)
{
    if (!m_isLoading)
    {
        m_session->SetNumber (m_entry, number.field, text);
        m_host.onChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFieldControls::OnChoice
//
//  A status can change the hit points left.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaFieldControls::OnChoice (const Choice & choice, int index)
{
    Number  * hitPoints = FindNumber (Id::HitPointsLeft);



    if (m_isLoading || index < 0 || (size_t) index >= choice.values.size())
    {
        return;
    }

    m_session->SetChoice (m_entry, choice.field, choice.values[(size_t) index]);

    if (choice.field.id == Id::Status && hitPoints != nullptr)
    {
        LoadNumber (*hitPoints);
    }

    m_host.onChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFieldControls::OnFlag
//
////////////////////////////////////////////////////////////////////////////////

void UltimaFieldControls::OnFlag (const Flag & flag, bool isChecked)
{
    if (!m_isLoading)
    {
        m_session->SetFlag (m_entry, flag.field, isChecked);
        m_host.onChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFieldControls::Refresh
//
////////////////////////////////////////////////////////////////////////////////

void UltimaFieldControls::Refresh()
{
    const UltimaEntryEdit  & edit = m_session->GetEdit (m_entry);



    for (const std::unique_ptr<Number> & number : m_numbers)
    {
        number->label.SetTextRole (DxuiTextRole::Muted);
        number->input.SetEnabled  (!edit.IsReadOnly (number->field));

        if (HasSpin (number->field))
        {
            number->input.SetSpinRange ((int) number->field.least, (int) edit.GetMost (number->field));
        }
    }

    for (const std::unique_ptr<Choice> & choice : m_choices)
    {
        choice->label.SetTextRole (DxuiTextRole::Muted);
        choice->combo.SetEnabled  (!edit.IsReadOnly (choice->field));
    }

    for (const std::unique_ptr<Flag> & flag : m_flags)
    {
        flag->box.SetEnabled (!edit.IsReadOnly (flag->field));
    }
}
