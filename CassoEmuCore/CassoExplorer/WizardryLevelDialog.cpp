#include "Pch.h"

#include "CassoExplorer/WizardryLevelDialog.h"
#include "CassoExplorer/CharacterPanel.h"
#include "CassoExplorer/Model/EditSessionTools.h"
#include "CassoExplorer/Model/PreviewText.h"
#include "CassoExplorer/Model/RosterEditSession.h"
#include "CassoExplorer/Model/WizardryCharacterText.h"
#include "CassoExplorer/Window/ExplorerTextStyles.h"
#include "Core/NumberFormat.h"
#include "FileTypes/WizardryLevelRules.h"
#include "FileTypes/WizardrySpells.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPanel::Layout
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelPanel::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    m_scaler = scaler;

    AppleFilePropertiesPanel::Layout (boundsDip, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPanel::Paint
//
//  The border is a line outside the list's bounds, since the list fills them.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelPanel::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    float  line   = (std::max) (1.0f, std::round (m_scaler.ToPxf (1.0f)));
    RECT   bounds = {};



    AppleFilePropertiesPanel::Paint (painter, text, theme);

    if (m_inset == nullptr || !m_inset->IsVisible())
    {
        return;
    }

    bounds = m_inset->GetBounds();

    painter.OutlineRect ((float) bounds.left - line, (float) bounds.top - line, (float) (bounds.right - bounds.left) + 2.0f * line,
                         (float) (bounds.bottom - bounds.top) + 2.0f * line, line, theme.Border());
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelDialog::Show
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryLevelDialog::Show (HWND owner, const IDxuiTheme * theme, RosterEditSession & session, size_t edit, IWizardryRandom & random)
{
    HRESULT                               hr     = S_OK;
    std::unique_ptr<WizardryLevelDialog>  dialog = std::make_unique<WizardryLevelDialog>();   // too large for the stack
    DxuiWindow::CreateParams              params;
    bool                                  isOk   = false;



    dialog->m_theme     = theme;
    dialog->m_session   = &session;
    dialog->m_edit      = edit;
    dialog->m_hasSpells = WizardryLevelRules::IsSpellClass (session.GetEdit (edit).edited.kind);
    dialog->m_planner.Init (session.GetGame(), session.GetEdit (edit).edited, session.GetExperienceTable(), random);

    params.title                    = std::format (L"{}: Level up", session.GetEdit (edit).edited.name);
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
        session.ApplyLevelPlan (edit, dialog->m_planner);
    }

Error:
    return isOk;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelDialog::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelDialog::OnCreate()
{
    CreateFields();

    m_body = CreateDialogContent<WizardryLevelPanel>();
    CreateRows();
    m_body->SetInset (&m_spells);
    m_body->SetOnChildPressed ([this] (IDxuiControl * child) { FocusControl (child); });

    //  Alt and the first letter of each label, or of its control when the
    //  letter is taken.
    SetAccessKeys ({ { 'E', &m_slider }, { 'X', &m_exp }, { 'H', &m_hp }, { 'T', &m_attrs[0] }, { 'N', &m_spells }, { 'R', &m_reroll } });

    m_ok = AddDialogButton (L"OK", IDOK);
    AddDialogButton (L"Cancel", IDCANCEL);

    LoadPlan (nullptr);
    SetInitialFocus (&m_slider);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelDialog::CreateFields
//
//  The slider moves by levels, from 1 to 50 or past the character's level,
//  and sets the least experience of the level. The experience field takes
//  any amount.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelDialog::CreateFields()
{
    std::vector<DxuiLabel *>      labels = { &m_expLabel, &m_levelLabel, &m_level, &m_hpLabel, &m_hpRange, &m_mageLabel, &m_mage,
                                             &m_priestLabel, &m_priest, &m_attrLabel, &m_spellsLabel };
    std::vector<DxuiTextInput *>  inputs = { &m_exp, &m_hp };
    const WizardryCharacter     & start  = m_planner.GetStart();
    int                           top    = (std::max) ({ s_kSliderLevels, start.level, m_planner.GetPlan().level });



    for (int i = 0; i < W::kAttributeCount; i++)
    {
        labels.push_back (&m_attrNames[i]);
        labels.push_back (&m_attrChanges[i]);
        inputs.push_back (&m_attrs[i]);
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

    for (DxuiLabel * label : { &m_prompt, &m_rerollNote, &m_note })
    {
        ExplorerTextStyles::Apply (*label, ExplorerTextStyles::kFormNote);
        label->SetTextAlign (DxuiTextHAlign::Left, (label == &m_rerollNote) ? DxuiTextVAlign::Center : DxuiTextVAlign::Top);
    }

    m_prompt.SetText      (L"Drag the slider to set the experience. The level, hit points, attributes, and spells follow the game's rules for each level gained.");
    m_rerollNote.SetText  (L"The game rolls dice at each level for attribute changes and new spells. Reroll rolls them again.");

    m_expLabel.SetText    (L"Experience:");
    m_levelLabel.SetText  (L"Level:");
    m_hpLabel.SetText     (L"Max hit points:");
    m_mageLabel.SetText   (L"Mage spells:");
    m_priestLabel.SetText (L"Priest spells:");
    m_attrLabel.SetText   (L"Attributes:");
    m_spellsLabel.SetText (L"New spells:");

    m_slider.SetRange    (1.0f, (float) top);
    m_slider.SetStep     (1.0f);
    m_slider.SetShowTicks (false);
    m_slider.SetShowValue (false);
    m_slider.SetOnChange ([this] (float value) { if (!m_loading) { m_planner.SetLevel ((int) std::lround (value)); LoadPlan (nullptr); } });

    CharacterPanel::GroupDigits (m_exp);
    CharacterPanel::GroupDigits (m_hp);

    m_exp.SetOnChange ([this] (const std::wstring & text) { OnExperienceText (text); });
    m_hp.SetSpinRange (W::kHpMostMin, W::kHpMax);
    m_hp.SetOnChange  ([this] (const std::wstring & text) { uint64_t value = 0; if (TryReadNumber (text, value)) { m_planner.SetHpMost ((int) (std::min) (value, (uint64_t) W::kHpMax)); LoadPlan (&m_hp); } });

    for (int i = 0; i < W::kAttributeCount; i++)
    {
        int  attribute = i;

        m_attrNames[i].SetText  (WizardryCharacter::GetAttributeName (i));
        m_attrs[i].SetMaxLength (2);
        m_attrs[i].SetSpinRange (W::kAttributeMin, W::kAttributeMax);
        m_attrs[i].SetOnChange  ([this, attribute] (const std::wstring & text)
        {
            uint64_t  value = 0;

            if (TryReadNumber (text, value))
            {
                m_planner.SetAttribute (attribute, (int) (std::min) (value, (uint64_t) W::kAttributeMax));
                LoadPlan (&m_attrs[attribute]);
            }
        });
    }

    m_reroll.SetOnClick ([this]() { m_planner.Reroll(); LoadPlan (nullptr); });

    for (DxuiTextInput * input : GetInputs())
    {
        input->SetOnFocusChanged ([this] (bool isFocused) { if (!isFocused) { LoadPlan (nullptr); } });
    }

    m_spells.SetTheme               (m_theme);
    m_spells.SetOwnerWindow         (GetHwnd());
    m_spells.SetColumns             ({ DxuiListView::Column { L"Spell", 0 }, DxuiListView::Column { L"Meaning", 0 }, DxuiListView::Column { L"Kind", 0 },
                                       DxuiListView::Column { L"Level", 0, true } });
    m_spells.SetKeyboardColumnNav   (true);
    m_spells.SetAlwaysShowSelection (true);
    m_spells.SetOutlineFocusedRow   (true);

    //  The editor's inset, and the scroll bar at its full width, so that a
    //  list with more rows than fit is easy to notice.
    m_spells.SetRowBackground         (CharacterPanel::GetInsetColor (*m_theme));
    m_spells.SetVerticalScrollbarWide (true);

    m_spellsLabel.SetVisible (m_hasSpells);
    m_spells.SetVisible      (m_hasSpells);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelDialog::GetInputs
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiTextInput *> WizardryLevelDialog::GetInputs()
{
    std::vector<DxuiTextInput *>  inputs = { &m_exp, &m_hp };



    for (DxuiTextInput & attribute : m_attrs)
    {
        inputs.push_back (&attribute);
    }


    return inputs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelDialog::CreateRows
//
//  The instructions are across the dialog's width, and the note about the
//  dice is beside Reroll. Both have room for two lines. The rows below the
//  new spells move up for a class without spells.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelDialog::CreateRows()
{
    std::vector<AppleFilePropertiesPanel::Row>    rows;
    std::vector<AppleFilePropertiesPanel::Field>  first;
    std::vector<AppleFilePropertiesPanel::Field>  second;



    for (int i = 0; i < W::kAttributeCount; i++)
    {
        std::vector<AppleFilePropertiesPanel::Field> & half = (i < W::kAttributeCount / 2) ? first : second;

        half.push_back ({ &m_attrNames[i],   s_kAttrLabelDip });
        half.push_back ({ &m_attrs[i],       s_kAttrInputDip });
        half.push_back ({ &m_attrChanges[i], s_kAttrChangeDip });
    }

    rows.push_back ({ &m_prompt,      {}, false, s_kPromptDip, true });
    rows.push_back ({ &m_expLabel,    { { &m_slider, s_kSliderDip }, { &m_exp, s_kNumberDip } } });
    rows.push_back ({ &m_levelLabel,  { { &m_level } } });
    rows.push_back ({ &m_hpLabel,     { { &m_hp, s_kShortDip }, { &m_hpRange } } });
    rows.push_back ({ &m_mageLabel,   { { &m_mage } }, true });
    rows.push_back ({ &m_priestLabel, { { &m_priest } } });
    rows.push_back ({ &m_attrLabel,   std::move (first), true });
    rows.push_back ({ nullptr,        std::move (second) });
    rows.push_back ({ &m_spellsLabel, { { &m_spells } }, true, s_kSpellsDip });
    rows.push_back ({ nullptr,        { { &m_reroll, s_kButtonDip, false, s_kButtonTallDip }, { &m_rerollNote } }, true, s_kRerollDip });
    rows.push_back ({ &m_note,        {}, true, s_kNoteDip });

    m_body->Init (std::move (rows));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelDialog::OnExperienceText
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelDialog::OnExperienceText (const std::wstring & text)
{
    uint64_t  value = 0;



    if (TryReadNumber (text, value))
    {
        m_planner.SetExperience (value);
        LoadPlan (&m_exp);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelDialog::TryReadNumber
//
//  The number typed in a field, or false while the plan is loading. OK is
//  disabled for text that isn't a number, until the next plan is loaded.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryLevelDialog::TryReadNumber (const std::wstring & text, uint64_t & outValue)
{
    bool  isNumber = EditSessionTools::TryParseNumber (text, outValue);



    if (m_loading)
    {
        return false;
    }

    if (!isNumber)
    {
        m_ok->SetEnabled (false);
    }

    return isNumber;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelDialog::LoadPlan
//
//  The text of the field being typed in is left as typed until the focus leaves
//  it. Each attribute's change from the start is +n in the theme's good color
//  or -n in its bad color.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelDialog::LoadPlan (const IDxuiControl * editing)
{
    const LevelPlan       & plan   = m_planner.GetPlan();
    SourceSyntax::Colors    colors = PreviewText::GetSourceColors (m_theme);
    std::wstring            mage;
    std::wstring            priest;
    std::wstring            note;



    m_loading = true;

    m_slider.SetValue (std::clamp ((float) plan.level, m_slider.GetMin(), m_slider.GetMax()));

    if (editing != &m_exp)
    {
        m_exp.SetText (NumberFormat::FormatInteger ((int64_t) plan.experience));
    }

    if (editing != &m_hp)
    {
        m_hp.SetText (NumberFormat::FormatInteger (plan.hpMost));
    }

    m_level.SetText   (WizardryCharacterText::GetLevelChangeText (m_planner.GetStart().level, plan.level));
    m_hpRange.SetText (std::format (L"from {} to {}", NumberFormat::FormatInteger (plan.hpLow), NumberFormat::FormatInteger (plan.hpHigh)));

    for (int i = 0; i < W::kSpellLevels; i++)
    {
        mage   += std::format (L"{}{}", i == 0 ? L"" : L"   ", plan.mageSp[(size_t) i]);
        priest += std::format (L"{}{}", i == 0 ? L"" : L"   ", plan.priestSp[(size_t) i]);
    }

    m_mage.SetText   (mage);
    m_priest.SetText (priest);

    for (int i = 0; i < W::kAttributeCount; i++)
    {
        int  change = plan.changes[i];

        if (editing != &m_attrs[i])
        {
            m_attrs[i].SetText (std::format (L"{}", plan.attributes[i]));
        }

        m_attrChanges[i].SetText (change == 0 ? std::wstring() : std::format (L"{:+}", change));

        if (change != 0)
        {
            m_attrChanges[i].SetColor (PreviewText::GetRunColor (change > 0 ? RunColor::Good : RunColor::Bad, colors));
        }
    }

    if (plan.vitalityStopped)
    {
        note = L"Vitality stops at 3. The game would have killed the character of old age.";
    }

    m_note.SetText (note);
    m_ok->SetEnabled (true);
    m_loading = false;

    FillSpells();
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelDialog::FillSpells
//
//  The spells the character learns by the new level.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryLevelDialog::FillSpells()
{
    std::vector<std::vector<DxuiListView::Cell>>  rows;
    int                                           selected = m_spells.GetSelectedRow();



    for (int learned : m_planner.GetPlan().newSpells)
    {
        const WizardrySpell  * spell = WizardrySpells::FindSpell (m_session->GetGame(), learned);

        if (spell == nullptr)
        {
            continue;
        }

        rows.push_back ({ DxuiListView::Cell { spell->name }, DxuiListView::Cell { spell->meaning }, DxuiListView::Cell { WizardrySpells::GetKindName (spell->isMage) },
                          DxuiListView::Cell { std::format (L"{}", spell->level) } });
    }

    m_spells.SetRows (std::move (rows));
    m_spells.FitAllColumnsToContent();

    if (selected >= 0 && (size_t) selected < m_planner.GetPlan().newSpells.size())
    {
        m_spells.SetSelectedRow (selected);
    }
}
