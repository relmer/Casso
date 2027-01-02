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
//  slider over the levels and the exact experience, the level, the maximum hit
//  points within the level's range, the maximum magic points, and the
//  attributes with their changes. In Ultima IV and V, also Reroll. The rows
//  and their widths are the ones in Wizardry's Level dialog. OK writes the plan
//  into the session's entry.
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
    bool  TryReadNumber    (const std::wstring & text, uint64_t & outValue);

    std::vector<DxuiTextInput *>  GetInputs();

    struct Attribute
    {
        DxuiLabel      label;
        DxuiTextInput  input;
        DxuiLabel      change;
    };

    static constexpr int  s_kWidthDip      = 640;
    static constexpr int  s_kHeightDip     = 460;
    static constexpr int  s_kSliderDip     = 300;
    static constexpr int  s_kNumberDip     = 150;
    static constexpr int  s_kShortDip      = 70;
    static constexpr int  s_kAttrLabelDip  = 84;
    static constexpr int  s_kAttrInputDip  = 46;
    static constexpr int  s_kAttrChangeDip = 34;
    static constexpr int  s_kAttrPerRow    = 2;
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
    DxuiTextInput                              m_hits;
    DxuiLabel                                  m_hitsRange;
    DxuiLabel                                  m_magicLabel;
    DxuiLabel                                  m_magic;
    DxuiLabel                                  m_attrLabel;
    std::vector<std::unique_ptr<Attribute>>    m_attributes;
    DxuiButton                                 m_reroll { L"Reroll" };
    DxuiLabel                                  m_rerollNote;
    AppleFilePropertiesPanel                 * m_body      = nullptr;
    DxuiButton                               * m_ok        = nullptr;
};
