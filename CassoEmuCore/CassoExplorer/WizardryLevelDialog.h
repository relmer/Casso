#pragma once

#include "Pch.h"

#include "CassoExplorer/AppleFilePropertiesDialog.h"
#include "CassoExplorer/Model/WizardryLevelPlanner.h"
#include "FileTypes/WizardryCharacter.h"

class IDxuiTheme;
class IWizardryRandom;
class RosterEditSession;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelPanel
//
//  The dialog's rows, with a border around the list of new spells.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryLevelPanel : public AppleFilePropertiesPanel
{
public:
    void  SetInset (const DxuiListView * list) { m_inset = list; }
    void  Layout   (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void  Paint    (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

private:
    const DxuiListView  * m_inset = nullptr;
    DxuiDpiScaler         m_scaler;
};





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelDialog
//
//  A character's level, set from its experience: a line of instructions, a
//  slider over the levels and the exact experience, the level, the most hit
//  points within the level's range, the spell points, the attributes with
//  their changes, the new spells, and Reroll. The new spells aren't displayed
//  for a class without spells. OK writes the plan into the session's edit.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryLevelDialog : public DxuiDialogWindow
{
public:
    using W = WizardryCharacter;

    //  True when OK changed the edit.
    static bool  Show (HWND owner, const IDxuiTheme * theme, RosterEditSession & session, size_t edit, IWizardryRandom & random);

protected:
    void  OnCreate() override;

private:
    void  CreateFields     ();
    void  CreateRows       ();
    void  LoadPlan         (const IDxuiControl * editing);
    void  FillSpells       ();
    void  OnExperienceText (const std::wstring & text);
    bool  TryReadNumber    (const std::wstring & text, uint64_t & outValue);

    std::vector<DxuiTextInput *>  GetInputs();

    static constexpr int  s_kWidthDip      = 640;
    static constexpr int  s_kHeightDip     = 780;
    static constexpr int  s_kSliderDip     = 300;
    static constexpr int  s_kNumberDip     = 150;
    static constexpr int  s_kShortDip      = 70;
    static constexpr int  s_kAttrLabelDip  = 62;
    static constexpr int  s_kAttrInputDip  = 46;
    static constexpr int  s_kAttrChangeDip = 34;
    static constexpr int  s_kSpellsDip     = 180;
    static constexpr int  s_kButtonDip     = 110;
    static constexpr int  s_kNoteDip       = 40;
    static constexpr int  s_kPromptDip     = 40;
    static constexpr int  s_kRerollDip     = 40;
    static constexpr int  s_kButtonTallDip = 30;
    static constexpr int  s_kSliderLevels  = 50;

    const IDxuiTheme          * m_theme     = nullptr;
    RosterEditSession         * m_session   = nullptr;
    size_t                      m_edit      = 0;
    bool                        m_loading   = false;
    bool                        m_hasSpells = false;
    WizardryLevelPlanner        m_planner;

    DxuiLabel                   m_prompt;
    DxuiLabel                   m_expLabel;
    DxuiSlider                  m_slider;
    DxuiTextInput               m_exp;
    DxuiLabel                   m_levelLabel;
    DxuiLabel                   m_level;
    DxuiLabel                   m_hpLabel;
    DxuiTextInput               m_hp;
    DxuiLabel                   m_hpRange;
    DxuiLabel                   m_mageLabel;
    DxuiLabel                   m_mage;
    DxuiLabel                   m_priestLabel;
    DxuiLabel                   m_priest;
    DxuiLabel                   m_attrLabel;
    DxuiLabel                   m_attrNames[W::kAttributeCount];
    DxuiTextInput               m_attrs[W::kAttributeCount];
    DxuiLabel                   m_attrChanges[W::kAttributeCount];
    DxuiLabel                   m_spellsLabel;
    DxuiListView                m_spells;
    DxuiButton                  m_reroll { L"Reroll" };
    DxuiLabel                   m_rerollNote;
    DxuiLabel                   m_note;
    WizardryLevelPanel        * m_body   = nullptr;
    DxuiButton                * m_ok     = nullptr;
};
