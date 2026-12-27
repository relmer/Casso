#include "Pch.h"

#include "CassoExplorer/UltimaLevelDialog.h"
#include "CassoExplorer/CharacterPanel.h"
#include "CassoExplorer/Model/EditSessionTools.h"
#include "CassoExplorer/Model/UltimaCharacterText.h"
#include "CassoExplorer/Model/UltimaEditSession.h"
#include "CassoExplorer/Model/WizardryCharacterText.h"
#include "CassoExplorer/Window/ExplorerTextStyles.h"
#include "Core/NumberFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelDialog::Show
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaLevelDialog::Show (HWND owner, const IDxuiTheme * theme, UltimaEditSession & session, size_t entry, IWizardryRandom & random)
{
    HRESULT                             hr     = S_OK;
    std::unique_ptr<UltimaLevelDialog>  dialog = std::make_unique<UltimaLevelDialog>();
    DxuiWindow::CreateParams            params;
    SIZE                                size   = {};
    bool                                isOk   = false;



    dialog->m_theme   = theme;
    dialog->m_session = &session;
    dialog->m_entry   = entry;
    dialog->m_hasDice = UltimaLevelPlanner::HasAttributeGains (session.GetGame());
    dialog->m_planner.Init (session.GetLevelStart (entry), random);

    size = { s_kWidthDip, dialog->m_hasDice ? s_kHeightDip : s_kShortTallDip };

    params.title                    = std::format (L"{}: Level up", session.GetName (entry));
    params.hInstance                = GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = size;
    params.minSizeDip               = size;
    params.resizable                = true;
    params.insetContentBelowCaption = true;
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    hr = dialog->Create (params);
    CHRA (hr);

    dialog->SetTheme (theme);
    isOk = dialog->ShowModalDialog (IDOK) == IDOK;

    if (isOk)
    {
        session.ApplyLevelPlan (entry, dialog->m_planner.GetPlan());
    }

Error:
    return isOk;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelDialog::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void UltimaLevelDialog::OnCreate()
{
    CreateFields();

    m_body = CreateDialogContent<AppleFilePropertiesPanel>();
    CreateRows();
    m_body->SetOnChildPressed ([this] (IDxuiControl * child) { FocusControl (child); });

    SetAccessKeys ({ { 'E', &m_slider }, { 'X', &m_exp }, { 'H', &m_hitChoices }, { 'R', &m_reroll } });

    m_ok = AddDialogButton (L"OK", IDOK);
    AddDialogButton (L"Cancel", IDCANCEL);

    LoadPlan (nullptr);
    SetInitialFocus (&m_slider);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelDialog::CreateFields
//
//  The slider moves by levels, and sets the least experience of the level.
//  The experience field takes any amount.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaLevelDialog::CreateFields()
{
    std::vector<DxuiLabel *>           labels = { &m_expLabel, &m_levelLabel, &m_level, &m_hitsLabel, &m_hits, &m_attrLabel };
    const UltimaLevelPlanner::Start  & start  = m_planner.GetStart();
    int                                top    = (std::max) (UltimaLevelPlanner::GetMostLevel (start.game), start.level);



    if (m_hasDice)
    {
        for (size_t i = 0; i < start.attributes.size(); i++)
        {
            m_attributes.push_back (std::make_unique<DxuiLabel>());
            labels.push_back (m_attributes.back().get());
        }
    }

    for (DxuiLabel * label : labels)
    {
        ExplorerTextStyles::Apply (*label, ExplorerTextStyles::kFormLabel);
        label->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    }

    for (DxuiLabel * label : { &m_prompt, &m_rerollNote })
    {
        ExplorerTextStyles::Apply (*label, ExplorerTextStyles::kFormNote);
    }

    m_prompt.SetTextAlign     (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    m_rerollNote.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);

    m_prompt.SetText     (m_hasDice ? L"Drag the slider to set the experience. The level, hit points, and attributes follow the game's rules for each level gained."
                                    : L"Drag the slider to set the experience. The level and hit points follow the game's rules for each level gained.");
    m_rerollNote.SetText (L"The game rolls dice for attribute changes. Reroll rolls them again.");
    m_expLabel.SetText   (L"Experience:");
    m_levelLabel.SetText (L"Level:");
    m_hitsLabel.SetText  (L"Max hit points:");
    m_attrLabel.SetText  (L"Attributes:");

    m_exp.SetTheme        (m_theme);
    m_exp.SetHwnd         (GetHwnd());
    m_exp.SetTextRenderer (GetTextRenderer());
    CharacterPanel::GroupDigits (m_exp);
    m_exp.SetMaxLength    (std::to_wstring (UltimaLevelPlanner::kMostExperience).size());
    m_exp.SetOnChange     ([this] (const std::wstring & text) { OnExperienceText (text); });

    m_slider.SetRange     (1.0f, (float) top);
    m_slider.SetStep      (1.0f);
    m_slider.SetShowTicks (false);
    m_slider.SetShowValue (false);
    m_slider.SetOnChange  ([this] (float value) { if (!m_isLoading) { m_planner.SetLevel ((int) std::lround (value)); LoadPlan (nullptr); } });

    m_hitChoices.SetPopupHost (GetPopupHost());
    m_hitChoices.SetSelect    ([this] (int index) { if (!m_isLoading && index >= 0) { m_planner.SetHitPointsMost (m_planner.GetPlan().hitPointChoices[(size_t) index]); } });

    m_reroll.SetOnClick ([this]() { m_planner.Reroll(); LoadPlan (nullptr); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelDialog::CreateRows
//
////////////////////////////////////////////////////////////////////////////////

void UltimaLevelDialog::CreateRows()
{
    std::vector<AppleFilePropertiesPanel::Row>    rows;
    std::vector<AppleFilePropertiesPanel::Field>  attributes;



    rows.push_back ({ &m_prompt,     {}, false, s_kPromptDip, true });
    rows.push_back ({ &m_expLabel,   { { &m_slider, s_kSliderDip }, { &m_exp, s_kNumberDip } } });
    rows.push_back ({ &m_levelLabel, { { &m_level } } });

    if (!m_hasDice)
    {
        rows.push_back ({ &m_hitsLabel, { { &m_hitChoices, s_kComboDip } } });
        m_body->Init (std::move (rows));
        return;
    }

    for (const std::unique_ptr<DxuiLabel> & attribute : m_attributes)
    {
        attributes.push_back ({ attribute.get(), s_kAttributeDip });
    }

    rows.push_back ({ &m_hitsLabel, { { &m_hits } } });
    rows.push_back ({ &m_attrLabel, std::move (attributes) });
    rows.push_back ({ nullptr, { { &m_reroll, s_kButtonDip, false, s_kButtonTallDip }, { &m_rerollNote } }, true, s_kRerollDip });
    m_body->Init (std::move (rows));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelDialog::OnExperienceText
//
//  OK is disabled for text that isn't a number, until the next plan is loaded.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaLevelDialog::OnExperienceText (const std::wstring & text)
{
    uint64_t  value = 0;



    if (m_isLoading)
    {
        return;
    }

    if (!EditSessionTools::TryParseNumber (text, value))
    {
        m_ok->SetEnabled (false);
        return;
    }

    m_planner.SetExperience ((int64_t) (std::min) (value, (uint64_t) UltimaLevelPlanner::kMostExperience));
    LoadPlan (&m_exp);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelDialog::LoadPlan
//
//  The text of the field being typed in is left as typed.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaLevelDialog::LoadPlan (const IDxuiControl * editing)
{
    const UltimaLevelPlan            & plan  = m_planner.GetPlan();
    const UltimaLevelPlanner::Start  & start = m_planner.GetStart();
    std::vector<std::wstring>          choices;



    m_isLoading = true;
    m_slider.SetValue ((float) plan.level);

    if (editing != &m_exp)
    {
        m_exp.SetText (NumberFormat::FormatInteger (plan.experience));
    }

    m_level.SetText (WizardryCharacterText::GetLevelChangeText (start.level, plan.level));
    m_hits.SetText  (WizardryCharacterText::GetLevelChangeText ((int) start.hitPointsMost, (int) plan.hitPointsMost));

    for (int64_t hitPoints : plan.hitPointChoices)
    {
        choices.push_back (std::to_wstring (hitPoints));
    }

    m_hitChoices.SetItems    (choices);
    m_hitChoices.SetSelected ((int) (std::ranges::find (plan.hitPointChoices, plan.hitPointsMost) - plan.hitPointChoices.begin()));

    for (size_t i = 0; i < m_attributes.size(); i++)
    {
        m_attributes[i]->SetText (UltimaCharacterText::GetAttributeChangeText (m_session->GetAttributeName (m_entry, (int) i), plan.attributes[i], plan.changes[i]));
    }

    m_reroll.SetEnabled (plan.isRaised);
    m_ok->SetEnabled    (true);
    m_isLoading = false;
    Invalidate();
}
