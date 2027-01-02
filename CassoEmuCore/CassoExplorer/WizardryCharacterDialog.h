#pragma once

#include "Pch.h"

#include "CassoExplorer/AppleFilePropertiesDialog.h"
#include "CassoExplorer/CharacterPanel.h"
#include "CassoExplorer/Model/RosterEditSession.h"
#include "CassoExplorer/Model/WizardryRandom.h"
#include "CassoExplorer/Model/WizardrySheetLayout.h"
#include "CassoExplorer/WizardrySpellGrid.h"

class IDxuiTheme;
class IRosterWriteTarget;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterPanel
//
//  A CharacterPanel whose sections include the spell grid.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryCharacterPanel : public CharacterPanel
{
public:
    void  SetGrid (IDxuiControl * grid) { m_grid = grid; }

protected:
    void  OnEveryMouse (const DxuiMouseEvent & ev) override;

private:
    IDxuiControl  * m_grid = nullptr;
};





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog
//
//  The characters of a Wizardry roster, grouped as in town, in the maze
//  and Lost, and the selected one's name, level, experience, awards,
//  attributes, status, alignment, hit points, age, gold, password, spells, abilities,
//  items and place in the maze. OK writes every change through the target in one write, and is
//  disabled while nothing changed or a field is invalid.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryCharacterDialog : public DxuiDialogWindow
{
public:
    //  OK writes the changes and then calls `onWritten`, which doesn't wait for
    //  another window's dialog to close.
    static void  Show (HWND owner, const IDxuiTheme * theme, const std::wstring & title, RosterEditSession & session, IRosterWriteTarget & target,
                       std::function<void()> onWritten);

protected:
    void  OnCreate     () override;
    void  OnDialogTick () override;
    void  Paint        (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

private:
    void                      ShowTip         (const DxuiMouseEvent & ev);
    void                      CreateFields    ();
    void                      CreateRows      ();
    std::vector<DxuiLabel *>  GetFieldLabels  ();
    void                      FillList        ();
    void                      RefreshList     ();
    void                      OnListSelection (int row);
    void                      OnStatus        (int index);
    bool                      OnListKey       (WPARAM vk);
    bool                      IsItemRow       (int row) const;
    void                      SetTabOrder     ();
    void                      SelectEdit      (size_t edit);
    void                      LoadFields      ();
    void                      LoadPassword    ();
    void                      OnPassword      (const std::wstring & text);
    void                      OnName          (const std::wstring & text);
    void                      UpdateState     ();
    void                      Relayout        ();
    void                      OnNumberChanged (RosterField field, int attribute, const std::wstring & text);
    void                      OnSpellCell     (const WizardrySpellGrid::Cell & cell);
    void                      ShowJoinDialog  ();
    void                      ShowLevelDialog ();
    void                      ShowSpellBook   ();
    void                      ListItems       ();
    void                      LoadSpells      ();
    bool                      FitRows         ();
    bool                      Commit          ();
    void                      Cancel          ();

    static constexpr int    s_kWidthDip         = 800;
    static constexpr int    s_kHeightDip        = 904;
    static constexpr int    s_kRowDip           = 28;
    static constexpr int    s_kRowGapDip        = 4;
    static constexpr int    s_kButtonDip        = 26;
    static constexpr int    s_kHeadingDip       = 26;
    static constexpr int    s_kLineDip          = 20;
    static constexpr int    s_kNoteLineDip      = 18;
    static constexpr int    s_kAbilityLines     = 5;
    static constexpr int    s_kAbilityLinesV    = 6;
    static constexpr int    s_kAwardsDip        = 2 * s_kNoteLineDip;
    static constexpr int    s_kItemsDip         = 2 * s_kNoteLineDip;
    static constexpr int    s_kNoteDip          = 2 * s_kNoteLineDip;
    static constexpr int    s_kStatusHintDip    = 2 * s_kLineDip;
    static constexpr int    s_kShortDip         = 56;
    static constexpr int    s_kComboDip         = 150;
    static constexpr int    s_kCheckDip         = 62;
    static constexpr int    s_kOfDip            = 18;
    static constexpr int    s_kYearsDip         = 50;
    static constexpr int    s_kGoldDip          = 120;
    static constexpr int    s_kNameDip          = 150;
    static constexpr int    s_kLevelDip         = 70;
    static constexpr int    s_kExperienceDip    = 200;
    static constexpr int    s_kAttrLabelDip     = 70;
    static constexpr int    s_kAttrInputDip     = 56;
    static constexpr int    s_kFormLabelDip     = 80;
    static constexpr float  s_kNameFontDip      = 20.0f;
    static constexpr float  s_kHeadingFontDip   = 12.0f;
    static constexpr size_t s_kNoEdit           = SIZE_MAX;
    static constexpr size_t s_kAbilitiesRow     = 1;    // in m_abilitiesPart
    static constexpr size_t s_kEquippedRow      = 0;    // in m_locationPart
    static constexpr size_t s_kCarriedRow       = 1;
    static constexpr size_t s_kNoteRow          = 3;
    static constexpr UINT   s_kTipTickMs        = 50;

    using LevelNames = std::array<std::vector<std::wstring>, WizardryCharacter::kSpellLevels>;

    const IDxuiTheme                           * m_theme        = nullptr;
    RosterEditSession                          * m_session      = nullptr;
    IRosterWriteTarget                         * m_target       = nullptr;
    std::function<void()>                        m_onWritten;
    size_t                                       m_current      = 0;
    int                                          m_listRow      = -1;
    bool                                         m_loading      = false;
    std::vector<size_t>                          m_rowEdits;
    std::vector<int>                             m_statusShown;
    std::vector<int>                             m_alignShown;
    std::wstring                                 m_joinNote;
    WizardrySheetLayout::Limits                  m_limits;
    WizardrySheetLayout::Heights                 m_heights;
    WizardryRandom                               m_random;
    std::wstring                                 m_spellSummary;
    LevelNames                                   m_mageNames;
    LevelNames                                   m_priestNames;

    DxuiListView              m_list;
    DxuiLabel                 m_name;
    DxuiLabel                 m_identity;
    DxuiLabel                 m_level;
    DxuiButton                m_levelButton   { L"Level up..." };
    std::wstring              m_levelReason;
    DxuiTooltip               m_tip;
    DxuiLabel                 m_exp;
    DxuiLabel                 m_nameLabel;
    DxuiTextInput             m_nameEdit;
    DxuiLabel                 m_awards;
    DxuiLabel                 m_attrLabel;
    DxuiLabel                 m_attrNames[WizardryCharacter::kAttributeCount];
    DxuiTextInput             m_attrs[WizardryCharacter::kAttributeCount];
    DxuiLabel                 m_conditionLabel;
    DxuiLabel                 m_statusLabel;
    DxuiComboBox              m_status;
    DxuiLabel                 m_statusHint;
    DxuiLabel                 m_alignLabel;
    DxuiComboBox              m_align;
    DxuiLabel                 m_hpLabel;
    DxuiTextInput             m_hpLeft;
    DxuiLabel                 m_hpOf;
    DxuiTextInput             m_hpMost;
    DxuiLabel                 m_ageLabel;
    DxuiTextInput             m_age;
    DxuiLabel                 m_ageYears;
    DxuiLabel                 m_goldLabel;
    DxuiTextInput             m_gold;
    DxuiLabel                 m_passwordLabel;
    DxuiTextInput             m_password;
    DxuiCheckbox              m_show          { L"Show" };
    DxuiButton                m_clear         { L"Clear" };
    DxuiLabel                 m_spellsLabel;
    DxuiButton                m_spellBook     { L"Spell book..." };
    WizardrySpellGrid         m_grid;
    DxuiLabel                 m_spellLine;
    DxuiLabel                 m_abilitiesLabel;
    DxuiLabel                 m_abilities;
    DxuiLabel                 m_equippedLabel;
    DxuiLabel                 m_equipped;
    DxuiLabel                 m_carriedLabel;
    DxuiLabel                 m_carried;
    DxuiButton                m_allItems      { L"All items..." };
    DxuiLabel                 m_locationLabel;
    DxuiLabel                 m_location;
    DxuiButton                m_returnToTown  { L"Return to town" };
    DxuiButton                m_joinParty     { L"Join party..." };
    DxuiButton                m_restore       { L"Restore" };
    DxuiLabel                 m_note;
    AppleFilePropertiesPanel  m_header;
    AppleFilePropertiesPanel  m_attributes;
    AppleFilePropertiesPanel  m_condition;
    AppleFilePropertiesPanel  m_spellsPart;
    AppleFilePropertiesPanel  m_abilitiesPart;
    AppleFilePropertiesPanel  m_locationPart;
    WizardryCharacterPanel  * m_body          = nullptr;
    DxuiButton              * m_ok            = nullptr;
    DxuiButton              * m_undo          = nullptr;
};
