#pragma once

#include "Pch.h"

#include "CassoExplorer/AppleFilePropertiesDialog.h"
#include "CassoExplorer/Model/RosterEditSession.h"
#include "CassoExplorer/Model/WizardryRandom.h"

class IDxuiTheme;
class IRosterWriteTarget;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterPanel
//
//  The dialog's content: the character list at the left, the selected
//  character's rows beside it, and its spells and abilities at the right.
//  Alt with a field's access key focuses the field.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryCharacterPanel : public DxuiPanel
{
public:
    void     Init              (DxuiListView & list, AppleFilePropertiesPanel & rows, AppleFilePropertiesPanel & extra);
    void     SetOnChildPressed (std::function<void (IDxuiControl *)> fn) { m_onPressed = std::move (fn); }
    void     SetAccessKeys     (std::vector<std::pair<WPARAM, IDxuiControl *>> keys) { m_keys = std::move (keys); }
    void     Layout            (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    bool     OnMouse           (const DxuiMouseEvent & ev) override;
    bool     OnKey             (const DxuiKeyEvent & ev) override;
    LPCWSTR  GetCursorForPoint (POINT clientPx) const override;

    static constexpr int  kListWidthDip = 300;
    static constexpr int  kRowsWidthDip = 560;
    static constexpr int  kGapDip       = 16;

private:
    DxuiListView              * m_list  = nullptr;
    AppleFilePropertiesPanel  * m_rows  = nullptr;
    AppleFilePropertiesPanel  * m_extra = nullptr;
    std::function<void (IDxuiControl *)>              m_onPressed;
    std::vector<std::pair<WPARAM, IDxuiControl *>>    m_keys;
};





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog
//
//  The characters of a Wizardry roster: a list of the characters and the
//  Lost characters, and the selected one's password, status, alignment,
//  level, hit points, age, gold, experience, attributes and place in the
//  maze. OK writes every change through the target in one write, and is
//  disabled while nothing changed or a field is invalid.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryCharacterDialog : public DxuiDialogWindow
{
public:
    //  True when OK wrote the changes.
    static bool  Show (HWND owner, const IDxuiTheme * theme, const std::wstring & title, RosterEditSession & session, IRosterWriteTarget & target);

protected:
    void  OnCreate() override;

private:
    void  CreateFields     ();
    void  CreateRows       ();
    void  FillList         ();
    void  SelectEdit       (size_t edit);
    void  LoadFields       ();
    void  LoadPassword     ();
    void  UpdateState      ();
    void  OnNumberChanged  (RosterField field, int attribute, const std::wstring & text);
    void  ShowJoinMenu     ();
    void  ShowLevelDialog  ();
    void  ShowSpellBook    ();
    void  LoadSpells       ();
    bool  Commit           ();

    static constexpr int  s_kWidthDip     = 1440;
    static constexpr int  s_kHeightDip    = 700;
    static constexpr int  s_kShortDip     = 70;
    static constexpr int  s_kMediumDip    = 110;
    static constexpr int  s_kLongDip      = 170;
    static constexpr int  s_kButtonDip    = 130;
    static constexpr int  s_kAttrLabelDip = 62;
    static constexpr int  s_kAttrInputDip = 46;
    static constexpr int  s_kNoteDip      = 72;
    static constexpr int  s_kSpellsDip    = 260;
    static constexpr int  s_kAbilitiesDip = 150;

    const IDxuiTheme                           * m_theme       = nullptr;
    RosterEditSession                          * m_session     = nullptr;
    IRosterWriteTarget                         * m_target      = nullptr;
    size_t                                       m_current     = 0;
    bool                                         m_loading     = false;
    std::vector<size_t>                          m_rowEdits;
    std::vector<int>                             m_statusShown;
    std::vector<int>                             m_alignShown;
    std::wstring                                 m_joinNote;
    std::vector<std::shared_ptr<DxuiCommand>>    m_menuCommands;
    WizardryRandom                               m_random;

    DxuiListView              m_list;
    DxuiLabel                 m_raceLabel;
    DxuiLabel                 m_race;
    DxuiLabel                 m_passwordLabel;
    DxuiTextInput             m_password;
    DxuiCheckbox              m_show          { L"Show" };
    DxuiButton                m_clear         { L"Clear" };
    DxuiLabel                 m_statusLabel;
    DxuiComboBox              m_status;
    DxuiLabel                 m_alignLabel;
    DxuiComboBox              m_align;
    DxuiLabel                 m_levelLabel;
    DxuiLabel                 m_level;
    DxuiButton                m_levelButton   { L"Level..." };
    DxuiLabel                 m_levelNote;
    DxuiLabel                 m_hpLabel;
    DxuiTextInput             m_hpLeft;
    DxuiLabel                 m_hpOf;
    DxuiTextInput             m_hpMost;
    DxuiLabel                 m_ageLabel;
    DxuiTextInput             m_age;
    DxuiLabel                 m_ageYears;
    DxuiLabel                 m_goldLabel;
    DxuiTextInput             m_gold;
    DxuiLabel                 m_expLabel;
    DxuiLabel                 m_exp;
    DxuiLabel                 m_attrLabel;
    DxuiLabel                 m_attrNames[WizardryCharacter::kAttributeCount];
    DxuiTextInput             m_attrs[WizardryCharacter::kAttributeCount];
    DxuiLabel                 m_locationLabel;
    DxuiLabel                 m_location;
    DxuiButton                m_returnToTown  { L"Return to town" };
    DxuiButton                m_joinParty     { L"Join party..." };
    DxuiButton                m_restore       { L"Restore" };
    DxuiButton                m_undo          { L"Undo changes" };
    DxuiLabel                 m_note;
    DxuiLabel                 m_mageLabel;
    DxuiLabel                 m_mage;
    DxuiLabel                 m_priestLabel;
    DxuiLabel                 m_priest;
    DxuiLabel                 m_spellsLabel;
    DxuiListView              m_spells;
    DxuiButton                m_spellBook     { L"Spell book..." };
    DxuiLabel                 m_swingsLabel;
    DxuiLabel                 m_swings;
    DxuiLabel                 m_abilitiesLabel;
    DxuiLabel                 m_abilities;
    AppleFilePropertiesPanel  m_rows;
    AppleFilePropertiesPanel  m_extra;
    WizardryCharacterPanel  * m_body          = nullptr;
    DxuiButton              * m_ok            = nullptr;
};
