#pragma once

#include "Pch.h"

#include "CassoExplorer/AppleFilePropertiesDialog.h"
#include "CassoExplorer/CharacterPanel.h"
#include "CassoExplorer/Model/UltimaEditSession.h"

class IDxuiTheme;
class IRosterWriteTarget;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPanel
//
//  A CharacterPanel with a second list, the inventory, in one of its sections.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaCharacterPanel : public CharacterPanel
{
public:
    void  SetItemList          (DxuiListView * list) { m_items = list; }
    void  SetIsInventoryRow    (std::function<bool (int)> fn) { m_isInventoryRow = std::move (fn); }
    void  SetOnItemListKey     (std::function<bool (WPARAM)> fn) { m_onItemListKey = std::move (fn); }
    void  SetOnItemListPressed (std::function<void()> fn) { m_onItemListPressed = std::move (fn); }
    bool  OnMouse              (const DxuiMouseEvent & ev) override;
    bool  OnDescendantKey      (const DxuiKeyEvent & ev) override;

private:
    DxuiListView                 * m_items = nullptr;
    std::function<bool (int)>      m_isInventoryRow;
    std::function<bool (WPARAM)>   m_onItemListKey;
    std::function<void()>          m_onItemListPressed;
};





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog
//
//  The characters of an Ultima saved game, grouped as in the party and not in
//  it, and the selected one's fields. The rows are made from the fields the
//  session has, so a game has rows only for the fields it can edit. OK writes
//  every change through the target in one write, and is disabled while nothing
//  changed or a field is invalid.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaCharacterDialog : public DxuiDialogWindow
{
public:
    //  True when OK wrote the changes.
    static bool  Show (HWND owner, const IDxuiTheme * theme, const std::wstring & title, UltimaEditSession & session, IRosterWriteTarget & target);

protected:
    void  OnCreate     () override;
    void  OnDialogTick () override;
    void  Paint        (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

private:
    using Id  = UltimaField::Id;
    using Row = AppleFilePropertiesPanel::Row;

    struct Number
    {
        UltimaField    field;
        DxuiLabel      label;
        DxuiTextInput  input;
    };

    struct Choice
    {
        UltimaField       field;
        DxuiLabel         label;
        DxuiComboBox      combo;
        std::vector<int>  values;      // of the drop-down's items
    };

    struct Flag
    {
        UltimaField   field;
        DxuiCheckbox  box;
    };

    void           CreateFields    ();
    void           CreateField     (const UltimaField & field);
    void           CreateLists     ();
    void           StyleLabels     ();
    void           StyleInput      (DxuiTextInput & input);
    void           CreateRows      ();
    void           AddAttributes   ();
    void           AddCondition    ();
    void           AddInventory    ();
    void           AddFlags        ();
    void           SetTabOrder     ();
    void           SetKeys         ();
    Number       * FindNumber      (Id id, int index = 0) const;
    Choice       * FindChoice      (Id id) const;
    static bool    HasSpin         (Id id);
    bool           HasLevelDialog  () const;

    void           FillList        ();
    void           RefreshList     ();
    void           OnListSelection (int row);
    void           SelectEntry     (size_t entry);
    void           FillItems       ();
    void           SelectItem      (int row);
    bool           OnListKey       (WPARAM vk);
    bool           OnItemListKey   (WPARAM vk);
    static int     GetItemRow      (const std::vector<bool> & isItem, int row, int previous);

    //  A flag for each row, set for one that isn't a heading.
    template <typename T>
    static std::vector<bool>  GetIsItem (const std::vector<std::optional<T>> & rows)
    {
        std::vector<bool>  isItem;

        for (const std::optional<T> & row : rows)
        {
            isItem.push_back (row.has_value());
        }

        return isItem;
    }

    void           LoadFields      ();
    void           LoadNumber      (Number & number);
    void           LoadCount       ();
    void           OnName          (const std::wstring & text);
    void           OnNumber        (const Number & number, const std::wstring & text);
    void           OnCount         (const std::wstring & text);
    void           OnChoice        (const Choice & choice, int index);
    void           UpdateState     ();
    DxuiLabel    * FindLabel       (const UltimaEntryEdit::Problem & problem);
    void           Relayout        ();
    void           ShowTip         (const DxuiMouseEvent & ev);
    bool           Commit          ();
    void           Cancel          ();

    static constexpr int    s_kWidthDip        = 800;
    static constexpr int    s_kHeightDip       = 904;
    static constexpr int    s_kRowDip          = 28;
    static constexpr int    s_kRowGapDip       = 4;
    static constexpr int    s_kHeadingDip      = 26;
    static constexpr int    s_kLineDip         = 20;
    static constexpr int    s_kItemListDip     = 212;
    static constexpr int    s_kCountRowDip     = 36;
    static constexpr int    s_kNoteDip         = 36;
    static constexpr int    s_kShortDip        = 56;
    static constexpr int    s_kComboDip        = 150;
    static constexpr int    s_kNameDip         = 150;
    static constexpr int    s_kOfDip           = 18;
    static constexpr int    s_kMostDip         = 60;
    static constexpr int    s_kLongDip         = 120;
    static constexpr int    s_kLevelDip        = 100;
    static constexpr int    s_kExperienceDip   = 200;
    static constexpr int    s_kFlagDip         = 90;
    static constexpr int    s_kCountColumnDip  = 80;
    static constexpr int    s_kAttrColumnDip   = 148;
    static constexpr int    s_kAttrLabelDip    = 84;
    static constexpr int    s_kFormLabelDip    = 84;
    static constexpr float  s_kNameFontDip     = 20.0f;
    static constexpr float  s_kHeadingFontDip  = 12.0f;
    static constexpr UINT   s_kTipTickMs       = 50;

    const IDxuiTheme                         * m_theme   = nullptr;
    UltimaEditSession                        * m_session = nullptr;
    IRosterWriteTarget                       * m_target  = nullptr;
    size_t                                     m_current = 0;
    int                                        m_listRow = -1;
    int                                        m_itemRow = -1;
    bool                                       m_loading = false;
    std::vector<std::optional<size_t>>         m_rowEntries;     // empty for a heading
    std::vector<std::optional<UltimaField>>    m_rowItems;

    DxuiListView                               m_list;
    DxuiLabel                                  m_name;
    DxuiLabel                                  m_identity;
    DxuiLabel                                  m_level;
    DxuiLabel                                  m_exp;
    DxuiLabel                                  m_nameLabel;
    DxuiTextInput                              m_nameEdit;
    DxuiLabel                                  m_attrLabel;
    DxuiLabel                                  m_conditionLabel;
    DxuiLabel                                  m_hpOf;
    DxuiLabel                                  m_magicMost;
    DxuiLabel                                  m_inventoryLabel;
    DxuiListView                               m_items;
    DxuiLabel                                  m_countLabel;
    DxuiTextInput                              m_count;
    DxuiLabel                                  m_marksLabel;
    DxuiLabel                                  m_cardsLabel;
    DxuiLabel                                  m_note;
    DxuiTooltip                                m_tip;
    std::vector<std::unique_ptr<Number>>       m_numbers;
    std::vector<std::unique_ptr<Choice>>       m_choices;
    std::vector<std::unique_ptr<Flag>>         m_flags;
    AppleFilePropertiesPanel                   m_header;
    AppleFilePropertiesPanel                   m_attributes;
    AppleFilePropertiesPanel                   m_condition;
    AppleFilePropertiesPanel                   m_inventoryPart;
    AppleFilePropertiesPanel                   m_flagsPart;
    UltimaCharacterPanel                     * m_body    = nullptr;
    DxuiButton                               * m_ok      = nullptr;
    DxuiButton                               * m_undo    = nullptr;
};
