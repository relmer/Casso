#pragma once

#include "Pch.h"

#include "CassoExplorer/AppleFilePropertiesDialog.h"
#include "CassoExplorer/Model/UltimaLevelPlanner.h"

class IDxuiTheme;
class IWizardryRandom;
class UltimaEditSession;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaLevelDialog
//
//  A character's level, set from its experience: a line of instructions, a
//  slider over the levels and the exact experience, the level, and the most
//  hit points. In Ultima IV and V, also the attributes with their changes, and
//  Reroll. OK writes the plan into the session's entry.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaLevelDialog : public DxuiDialogWindow
{
public:
    //  True when OK changed the entry.
    static bool  Show (HWND owner, const IDxuiTheme * theme, UltimaEditSession & session, size_t entry, IWizardryRandom & random);

protected:
    void  OnCreate() override;

private:
    void  CreateFields     ();
    void  CreateRows       ();
    void  LoadPlan         (const IDxuiControl * editing);
    void  OnExperienceText (const std::wstring & text);

    static constexpr int  s_kWidthDip      = 600;
    static constexpr int  s_kHeightDip     = 380;
    static constexpr int  s_kShortTallDip  = 270;       // with no attributes
    static constexpr int  s_kSliderDip     = 300;
    static constexpr int  s_kNumberDip     = 100;
    static constexpr int  s_kComboDip      = 100;
    static constexpr int  s_kAttributeDip  = 140;
    static constexpr int  s_kButtonDip     = 110;
    static constexpr int  s_kPromptDip     = 40;
    static constexpr int  s_kRerollDip     = 40;
    static constexpr int  s_kButtonTallDip = 30;

    const IDxuiTheme                         * m_theme     = nullptr;
    UltimaEditSession                        * m_session   = nullptr;
    size_t                                     m_entry     = 0;
    bool                                       m_isLoading = false;
    bool                                       m_hasDice   = false;
    UltimaLevelPlanner                         m_planner;

    DxuiLabel                                  m_prompt;
    DxuiLabel                                  m_expLabel;
    DxuiSlider                                 m_slider;
    DxuiTextInput                              m_exp;
    DxuiLabel                                  m_levelLabel;
    DxuiLabel                                  m_level;
    DxuiLabel                                  m_hitsLabel;
    DxuiLabel                                  m_hits;
    DxuiComboBox                               m_hitChoices;     // of Ultima III
    DxuiLabel                                  m_attrLabel;
    std::vector<std::unique_ptr<DxuiLabel>>    m_attributes;
    DxuiButton                                 m_reroll { L"Reroll" };
    DxuiLabel                                  m_rerollNote;
    AppleFilePropertiesPanel                 * m_body      = nullptr;
    DxuiButton                               * m_ok        = nullptr;
};
