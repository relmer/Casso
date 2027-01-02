#include "Pch.h"

#include "CassoExplorer/UltimaLevelDialog.h"
#include "CassoExplorer/CharacterPanel.h"
#include "CassoExplorer/Model/EditSessionTools.h"
#include "CassoExplorer/Model/PreviewText.h"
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
    bool                                isOk   = false;



    dialog->m_theme   = theme;
    dialog->m_session = &session;
    dialog->m_entry   = entry;
    dialog->m_hasDice = UltimaLevelPlanner::HasAttributeGains (session.GetGame());
    dialog->m_planner.Init (session.GetLevelStart (entry), random);

    params.title                    = std::format (L"{}: Level up", session.GetName (entry));
    params.hInstance                = GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { s_kWidthDip, s_kHeightDip };
    params.minSizeDip               = { s_kWidthDip, s_kHeightDip };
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

    SetAccessKeys ({ { 'E', &m_slider }, { 'X', &m_exp }, { 'H', &m_hits }, { 'T', m_attributes.empty() ? nullptr : &m_attributes[0]->input }, { 'R', &m_reroll } });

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
    std::vector<DxuiLabel *>           labels = { &m_expLabel, &m_levelLabel, &m_level, &m_hitsLabel, &m_hitsRange, &m_magicLabel, &m_magic, &m_attrLabel };
    std::vector<DxuiTextInput *>       inputs = { &m_exp, &m_hits };
    const UltimaLevelPlanner::Start  & start  = m_planner.GetStart();
    int                                top    = (std::max) (UltimaLevelPlanner::GetMostLevel (start.game), start.level);



    for (size_t i = 0; i < start.attributes.size(); i++)
    {
        m_attributes.push_back (std::make_unique<Attribute>());
        labels.push_back (&m_attributes.back()->label);
        labels.push_back (&m_attributes.back()->change);
        inputs.push_back (&m_attributes.back()->input);
    }

    for (DxuiLabel * label : labels)
    {
        ExplorerTextStyles::Apply (*label, ExplorerTextStyles::kFormLabel);
        label->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    }

    for (DxuiTextInput * input : inputs)
    {
        input->SetTheme        (m_theme);
        input->SetHwnd         (GetHwnd());
        input->SetTextRenderer (GetTextRenderer());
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
    m_magicLabel.SetText (L"Max magic:");
    m_attrLabel.SetText  (L"Attributes:");

    CharacterPanel::GroupDigits (m_exp);
    CharacterPanel::GroupDigits (m_hits);
    m_exp.SetMaxLength    (std::to_wstring (UltimaLevelPlanner::kMostExperience).size());
    m_exp.SetOnChange     ([this] (const std::wstring & text) { OnExperienceText (text); });
    m_hits.SetEnabled     (UltimaLevelPlanner::GetHitPointsPerLevel (start.game) == 0);
    m_hits.SetOnChange    ([this] (const std::wstring & text) { uint64_t value = 0; if (TryReadNumber (text, value)) { m_planner.SetHitPointsMost ((int64_t) value); LoadPlan (&m_hits); } });

    for (size_t i = 0; i < m_attributes.size(); i++)
    {
        Attribute  & attribute = *m_attributes[i];

        attribute.label.SetText      (m_session->GetAttributeName (m_entry, (int) i));
        attribute.input.SetMaxLength (2);
        attribute.input.SetSpinRange (0, start.mostAttributes[i]);
        attribute.input.SetOnChange  ([this, i] (const std::wstring & text)
        {
            uint64_t  value = 0;

            if (TryReadNumber (text, value))
            {
                m_planner.SetAttribute ((int) i, (int) value);
                LoadPlan (&m_attributes[i]->input);
            }
        });
    }

    m_slider.SetRange     (1.0f, (float) top);
    m_slider.SetStep      (1.0f);
    m_slider.SetShowTicks (false);
    m_slider.SetShowValue (false);
    m_slider.SetOnChange  ([this] (float value) { if (!m_isLoading) { m_planner.SetLevel ((int) std::lround (value)); LoadPlan (nullptr); } });

    m_reroll.SetOnClick ([this]() { m_planner.Reroll(); LoadPlan (nullptr); });

    for (DxuiTextInput * input : GetInputs())
    {
        input->SetOnFocusChanged ([this] (bool isFocused) { if (!isFocused) { LoadPlan (nullptr); } });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelDialog::GetInputs
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiTextInput *> UltimaLevelDialog::GetInputs()
{
    std::vector<DxuiTextInput *>  inputs = { &m_exp, &m_hits };



    for (const std::unique_ptr<Attribute> & attribute : m_attributes)
    {
        inputs.push_back (&attribute->input);
    }


    return inputs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelDialog::CreateRows
//
////////////////////////////////////////////////////////////////////////////////

void UltimaLevelDialog::CreateRows()
{
    std::vector<AppleFilePropertiesPanel::Row>  rows;



    rows.push_back ({ &m_prompt,     {}, false, s_kPromptDip, true });
    rows.push_back ({ &m_expLabel,   { { &m_slider, s_kSliderDip }, { &m_exp, s_kNumberDip } } });
    rows.push_back ({ &m_levelLabel, { { &m_level } } });
    rows.push_back ({ &m_hitsLabel,  { { &m_hits, s_kShortDip }, { &m_hitsRange } } });
    rows.push_back ({ &m_magicLabel, { { &m_magic } } });

    for (size_t i = 0; i < m_attributes.size(); i++)
    {
        Attribute  & attribute = *m_attributes[i];

        if (i % s_kAttrPerRow == 0)
        {
            rows.push_back ({ i == 0 ? &m_attrLabel : nullptr, {}, i == 0 });
        }

        rows.back().fields.push_back ({ &attribute.label,  s_kAttrLabelDip });
        rows.back().fields.push_back ({ &attribute.input,  s_kAttrInputDip });
        rows.back().fields.push_back ({ &attribute.change, s_kAttrChangeDip });
    }

    if (m_hasDice)
    {
        rows.push_back ({ nullptr, { { &m_reroll, s_kButtonDip, false, s_kButtonTallDip }, { &m_rerollNote } }, true, s_kRerollDip });
    }

    m_body->Init (std::move (rows));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelDialog::OnExperienceText
//
////////////////////////////////////////////////////////////////////////////////

void UltimaLevelDialog::OnExperienceText (const std::wstring & text)
{
    uint64_t  value = 0;



    if (TryReadNumber (text, value))
    {
        m_planner.SetExperience ((int64_t) value);
        LoadPlan (&m_exp);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelDialog::TryReadNumber
//
//  The number typed in a field, or false while the plan is loading. OK is
//  disabled for text that isn't a number, until the next plan is loaded. A
//  number too large for the game is limited by the planner.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaLevelDialog::TryReadNumber (const std::wstring & text, uint64_t & outValue)
{
    bool  isNumber = EditSessionTools::TryParseNumber (text, outValue);



    if (m_isLoading)
    {
        return false;
    }

    if (!isNumber)
    {
        m_ok->SetEnabled (false);
    }

    outValue = (std::min) (outValue, (uint64_t) std::numeric_limits<int>::max());

    return isNumber;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelDialog::LoadPlan
//
//  The text of the field being typed in is left as typed until the focus leaves
//  it. Each attribute's change from the start is +n in the theme's good color
//  or -n in its bad color.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaLevelDialog::LoadPlan (const IDxuiControl * editing)
{
    const UltimaLevelPlan            & plan     = m_planner.GetPlan();
    const UltimaLevelPlanner::Start  & start    = m_planner.GetStart();
    int64_t                            perLevel = UltimaLevelPlanner::GetHitPointsPerLevel (start.game);
    SourceSyntax::Colors               colors   = PreviewText::GetSourceColors (m_theme);



    m_isLoading = true;
    m_slider.SetValue ((float) plan.level);

    if (editing != &m_exp)
    {
        m_exp.SetText (NumberFormat::FormatInteger (plan.experience));
    }

    if (editing != &m_hits)
    {
        m_hits.SetText (NumberFormat::FormatInteger (plan.hitPointsMost));
    }

    m_hits.SetSpinRange ((int) plan.hitPointsLow, (int) plan.hitPointsHigh);
    m_hitsRange.SetText (perLevel != 0 ? std::format (L"{} for each level", perLevel)
                                       : std::format (L"from {} to {}", NumberFormat::FormatInteger (plan.hitPointsLow), NumberFormat::FormatInteger (plan.hitPointsHigh)));
    m_level.SetText     (WizardryCharacterText::GetLevelChangeText (start.level, plan.level));
    m_magic.SetText     (NumberFormat::FormatInteger (plan.mostMagic));

    for (size_t i = 0; i < m_attributes.size(); i++)
    {
        Attribute  & attribute = *m_attributes[i];
        int          change    = plan.changes[i];

        if (editing != &attribute.input)
        {
            attribute.input.SetText (std::format (L"{}", plan.attributes[i]));
        }

        attribute.change.SetText (change == 0 ? std::wstring() : std::format (L"{:+}", change));

        if (change != 0)
        {
            attribute.change.SetColor (PreviewText::GetRunColor (change > 0 ? RunColor::Good : RunColor::Bad, colors));
        }
    }

    m_reroll.SetEnabled (plan.isRaised);
    m_ok->SetEnabled    (true);
    m_isLoading = false;
    Invalidate();
}
