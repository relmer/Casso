#pragma once

#include "Pch.h"

#include "CassoExplorer/AppleFilePropertiesDialog.h"
#include "CassoExplorer/Model/WizardrySheetLayout.h"
#include "CassoExplorer/Model/WizardrySlotSession.h"

class CharacterPanel;
class IDxuiTheme;
class IRosterWriteTarget;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog
//
//  The save slots of Wizardry IV, grouped as saved games and free slots,
//  and the selected one's attributes, condition, spell points, known spells,
//  summoned groups, position, equipped items and carried items, in the
//  character editor's panel. OK writes every change through the target in one write, and is disabled while
//  nothing changed or a field is invalid.
//
////////////////////////////////////////////////////////////////////////////////

class WizardrySlotDialog : public DxuiDialogWindow
{
public:
    //  OK writes the changes and then calls `onWritten`, which doesn't wait for
    //  another window's dialog to close.
    static void  Show (HWND owner, const IDxuiTheme * theme, const std::wstring & title, WizardrySlotSession & session, IRosterWriteTarget & target,
                       std::function<void()> onWritten);

protected:
    void  OnCreate () override;
    void  Paint    (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

private:
    //  A number field: its input, the field and its index, and the label
    //  that turns red when it's invalid.
    struct NumberInput
    {
        DxuiTextInput  * input = nullptr;
        SlotField        field = SlotField::HpLeft;
        int              index = -1;
        DxuiLabel      * label = nullptr;
    };

    void  CreateInputs    ();
    void  CreateLabels    ();
    void  CreateControls  ();
    void  CreateRows      ();
    void  CreateButtons   ();
    void  SetTabOrder     ();
    void  FillList        ();
    void  AddListPart     (const wchar_t * heading, const std::vector<int> & slots, std::vector<std::vector<DxuiListView::Cell>> & ioRows);
    void  OnListSelection (int row);
    bool  OnListKey       (WPARAM vk);
    bool  IsItemRow       (int row) const;
    void  SelectSlot      (int slot);
    void  ReloadSlot      ();
    void  LoadFields      ();
    void  EnableFields    ();
    void  UpdateState     ();
    void  Relayout        ();
    bool  FitRows         ();
    void  Heal            ();
    void  CopySlot        ();
    void  FreeSlot        ();
    void  ShowSpellBook   ();
    void  ListItems       ();
    bool  Commit          ();
    void  Cancel          ();

    static constexpr int    s_kWidthDip         = 800;
    static constexpr int    s_kHeightDip        = 904;
    static constexpr int    s_kRowDip           = 28;
    static constexpr int    s_kRowGapDip        = 4;
    static constexpr int    s_kButtonDip        = 26;
    static constexpr int    s_kHeadingDip       = 26;
    static constexpr int    s_kLineDip          = 20;
    static constexpr int    s_kNoteLineDip      = 18;
    static constexpr int    s_kItemsDip         = 3 * s_kNoteLineDip;
    static constexpr int    s_kTextDip          = 134;   // the items and the note
    static constexpr int    s_kNoteDip          = 4 * s_kNoteLineDip;
    static constexpr int    s_kShortDip         = 56;
    static constexpr int    s_kPointsDip        = 40;
    static constexpr int    s_kOfDip            = 18;
    static constexpr int    s_kYearsDip         = 50;
    static constexpr int    s_kGoldDip          = 120;
    static constexpr int    s_kLevelDip         = 100;
    static constexpr int    s_kAttrLabelDip     = 70;
    static constexpr int    s_kAttrInputDip     = 56;
    static constexpr int    s_kFormLabelDip     = 80;
    static constexpr float  s_kNameFontDip      = 20.0f;
    static constexpr float  s_kHeadingFontDip   = 12.0f;
    static constexpr int    s_kNoSlot           = -1;
    static constexpr size_t s_kEquippedRow      = 1;     // in m_actionsPart
    static constexpr size_t s_kCarriedRow       = 2;
    static constexpr size_t s_kNoteRow          = 4;

    const IDxuiTheme          * m_theme        = nullptr;
    WizardrySlotSession       * m_session      = nullptr;
    IRosterWriteTarget        * m_target       = nullptr;
    std::function<void()>       m_onWritten;
    int                         m_current      = 0;
    int                         m_listRow      = -1;
    bool                        m_loading      = false;
    std::vector<int>            m_rowSlots;
    std::vector<NumberInput>    m_numbers;
    std::wstring                m_actionNote;

    WizardrySheetLayout::Limits   m_limits;
    WizardrySheetLayout::Heights  m_heights;

    DxuiListView              m_list;
    DxuiLabel                 m_name;
    DxuiLabel                 m_identity;
    DxuiLabel                 m_level;
    DxuiLabel                 m_attrLabel;
    DxuiLabel                 m_attrNames[WizardryCharacter::kAttributeCount];
    DxuiTextInput             m_attrs[WizardryCharacter::kAttributeCount];
    DxuiLabel                 m_conditionLabel;
    DxuiLabel                 m_statusLabel;
    DxuiLabel                 m_status;
    DxuiLabel                 m_hpLabel;
    DxuiTextInput             m_hpLeft;
    DxuiLabel                 m_hpOf;
    DxuiTextInput             m_hpMost;
    DxuiLabel                 m_ageLabel;
    DxuiTextInput             m_age;
    DxuiLabel                 m_ageYears;
    DxuiLabel                 m_goldLabel;
    DxuiTextInput             m_gold;
    DxuiLabel                 m_keysLabel;
    DxuiTextInput             m_keys;
    DxuiLabel                 m_pointsLabel;
    DxuiLabel                 m_pointLevels[WizardryCharacter::kSpellLevels];
    DxuiLabel                 m_mageLabel;
    DxuiTextInput             m_mage[WizardryCharacter::kSpellLevels];
    DxuiLabel                 m_priestLabel;
    DxuiLabel                 m_priest[WizardryCharacter::kSpellLevels];
    DxuiButton                m_spellBook     { L"Spell book..." };
    DxuiLabel                 m_spellLine;
    DxuiLabel                 m_groupsLabel;
    DxuiLabel                 m_groupLabels[WizardrySaveSlot::kGroups];
    DxuiTextInput             m_members[WizardrySaveSlot::kGroups];
    DxuiLabel                 m_monsters[WizardrySaveSlot::kGroups];
    DxuiLabel                 m_positionLabel;
    DxuiLabel                 m_position;
    DxuiLabel                 m_equippedLabel;
    DxuiLabel                 m_equipped;
    DxuiLabel                 m_carriedLabel;
    DxuiLabel                 m_carried;
    DxuiButton                m_allItems      { L"All items..." };
    DxuiButton                m_heal          { L"Restore to health" };
    DxuiButton                m_copy          { L"Copy to slot..." };
    DxuiButton                m_free          { L"Free slot" };
    DxuiLabel                 m_note;
    AppleFilePropertiesPanel  m_header;
    AppleFilePropertiesPanel  m_attributes;
    AppleFilePropertiesPanel  m_condition;
    AppleFilePropertiesPanel  m_pointsPart;
    AppleFilePropertiesPanel  m_groupsPart;
    AppleFilePropertiesPanel  m_actionsPart;
    CharacterPanel          * m_body          = nullptr;
    DxuiButton              * m_ok            = nullptr;
    DxuiButton              * m_undo          = nullptr;
};
