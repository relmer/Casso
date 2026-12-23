#pragma once

#include "Pch.h"

#include "CassoExplorer/AppleFilePropertiesDialog.h"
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
//  The dialog's content: the character list at the left, and beside it the
//  selected character's header, the attributes and condition columns, and
//  the spells, abilities and location below them. Alt with a field's
//  access key focuses the field.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryCharacterPanel : public DxuiPanel, public IDxuiMeasuredContent
{
public:
    struct Parts
    {
        DxuiListView              * list       = nullptr;
        AppleFilePropertiesPanel  * header     = nullptr;
        AppleFilePropertiesPanel  * attributes = nullptr;
        AppleFilePropertiesPanel  * condition  = nullptr;
        AppleFilePropertiesPanel  * spells     = nullptr;
        AppleFilePropertiesPanel  * abilities  = nullptr;
        AppleFilePropertiesPanel  * location   = nullptr;
        IDxuiControl              * grid       = nullptr;   // the spell grid, or none
    };

    void     Init               (const Parts & parts);
    void     SetOnChildPressed  (std::function<void (IDxuiControl *)> fn) { m_onPressed = std::move (fn); }
    void     SetAccessKeys      (std::vector<std::pair<WPARAM, IDxuiControl *>> keys) { m_keys = std::move (keys); }
    void     SetOnMouse         (std::function<void (const DxuiMouseEvent &)> fn) { m_onMouse = std::move (fn); }
    void     SetIsItemRow       (std::function<bool (int)> fn) { m_isItemRow = std::move (fn); }
    void     SetOnListKey       (std::function<bool (WPARAM)> fn) { m_onListKey = std::move (fn); }
    void     SetTextRenderer    (IDxuiTextRenderer * text) { m_text = text; }

    //  Called once the controls have their widths. It sets the heights of the
    //  rows of wrapped text, and returns whether one changed.
    void     SetOnFitRows       (std::function<bool()> fn) { m_onFitRows = std::move (fn); }
    void     Layout             (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    bool     OnMouse            (const DxuiMouseEvent & ev) override;
    bool     OnKey              (const DxuiKeyEvent & ev) override;
    bool     OnDescendantKey    (const DxuiKeyEvent & ev) override;
    LPCWSTR  GetCursorForPoint  (POINT clientPx) const override;
    void     Paint              (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool     TryMeasureHeightPx (IDxuiTextRenderer & text, const IDxuiTheme & theme, int widthPx, int & heightPx) override;

    static constexpr int    kListMinWidthDip    = 160;
    static constexpr int    kListMaxWidthDip    = 240;
    static constexpr int    kAttributesWidthDip = 128;
    static constexpr int    kGapDip             = 16;
    static constexpr int    kSectionGapDip      = 5;
    static constexpr int    kRosterPadDip       = 12;
    static constexpr int    kSheetPadDip        = 16;
    static constexpr float  kCardRadiusDip      = 8.0f;
    static constexpr float  kInsetShadeDark     = 0.25f;
    static constexpr float  kInsetShadeLight    = 0.06f;

    //  The card's fill, a darker shade of the dialog's background.
    static uint32_t  GetInsetColor (const IDxuiTheme & theme);

    //  One width for all the buttons in a dialog's body: the widest label's.
    static int  GetButtonWidthDip (std::initializer_list<const DxuiButton *> buttons);

    //  The whole height a label's text takes, wrapped at the label's width.
    static int  GetTextHeightDip (const DxuiLabel & label);

    //  True when a press over the list lands on a heading, which can't be
    //  selected; false for an item, empty space or the scrollbar.
    static bool  IsHeadingPress (const DxuiListView & list, const DxuiMouseEvent & ev, const std::function<bool (int)> & isItemRow);

private:
    void  LayoutParts       (const RECT & boundsPx, const DxuiDpiScaler & scaler);
    int   GetRightHeightDip () const;
    int   GetListWidthPx    (const RECT & boundsPx, const DxuiDpiScaler & scaler) const;

    Parts                m_parts;
    IDxuiTextRenderer  * m_text    = nullptr;
    std::vector<RECT>    m_rules;
    RECT                 m_divider = {};
    DxuiDpiScaler        m_scaler;
    std::function<void (IDxuiControl *)>              m_onPressed;
    std::function<void (const DxuiMouseEvent &)>      m_onMouse;
    std::vector<std::pair<WPARAM, IDxuiControl *>>    m_keys;
    std::function<bool (int)>                         m_isItemRow;
    std::function<bool (WPARAM)>                      m_onListKey;
    std::function<bool()>                             m_onFitRows;
};





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog
//
//  The characters of a Wizardry roster, grouped as in town, in the maze
//  and Lost, and the selected one's level, experience, awards, attributes,
//  status, alignment, hit points, age, gold, password, spells, abilities,
//  items and place in the maze. OK writes every change through the target in one write, and is
//  disabled while nothing changed or a field is invalid.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryCharacterDialog : public DxuiDialogWindow
{
public:
    //  True when OK wrote the changes.
    static bool  Show (HWND owner, const IDxuiTheme * theme, const std::wstring & title, RosterEditSession & session, IRosterWriteTarget & target);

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
