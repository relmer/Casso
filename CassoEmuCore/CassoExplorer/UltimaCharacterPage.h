#pragma once

#include "Pch.h"

#include "CassoExplorer/AppleFilePropertiesDialog.h"
#include "CassoExplorer/CharacterPanel.h"
#include "CassoExplorer/UltimaFieldControls.h"
#include "CassoExplorer/UltimaItemList.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage
//
//  The controls of one character in the Ultima editor. The rows are made
//  from the fields the session has, so a game has rows only for the fields
//  it can edit.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaCharacterPage
{
public:
    //  `entry` is any character, since each has the same fields. In a game
    //  with one character, the page also has the character's place.
    void                                                 Create        (const UltimaPageHost & host, UltimaEditSession & session, size_t entry);

    //  The page's parts, without the list of characters.
    CharacterPanel::Parts                                GetParts      ();
    void                                                 Load          (size_t entry);

    //  The labels of the invalid fields in the error color, the header, and
    //  the note with the messages and the warnings.
    void                                                 Refresh       ();

    std::vector<IDxuiControl *>                          GetTabOrder   ();
    std::vector<std::pair<WPARAM, IDxuiControl *>>       GetAccessKeys ();

    //  The keys that focus the first control of a group.
    std::vector<std::pair<WPARAM, IDxuiControl *>>       GetGroupKeys  ();

    //  Null in a game with no items.
    UltimaItemList                                     * GetItemList   () { return m_hasItems ? &m_items : nullptr; }
    DxuiLabel                                          & GetNote       () { return m_note; }

private:
    using Id  = UltimaField::Id;
    using Row = AppleFilePropertiesPanel::Row;

    void          CreateFields    ();
    void          StyleLabels     ();
    void          AddHeader       ();
    void          AddAttributes   ();
    void          AddCondition    ();
    void          AddInventory    ();
    void          AddFlags        ();
    void          FillItems       ();
    void          ShowAddItems    ();
    bool          HasLevelDialog  () const;
    DxuiLabel   * FindLabel       (const UltimaEntryEdit::Problem & problem);

    static constexpr int    s_kRowDip          = 28;
    static constexpr int    s_kRowGapDip       = 4;
    static constexpr int    s_kHeadingDip      = 26;
    static constexpr int    s_kLineDip         = 20;
    static constexpr int    s_kItemListDip     = 212;
    static constexpr int    s_kButtonRowDip    = 32;
    static constexpr int    s_kButtonTallDip   = 28;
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
    static constexpr int    s_kAttrColumnDip   = 148;
    static constexpr int    s_kAttrLabelDip    = 84;
    static constexpr int    s_kFormLabelDip    = 84;
    static constexpr float  s_kNameFontDip     = 20.0f;
    static constexpr float  s_kHeadingFontDip  = 12.0f;

    //  The condition column's fields, from top to bottom.
    static constexpr Id     s_kCondition[]     = { Id::Status, Id::HitPointsLeft, Id::MagicPoints, Id::Experience, Id::Food, Id::Gold, Id::EquippedWeapon, Id::EquippedArmor, Id::ReadiedSpell };

    UltimaPageHost              m_host;
    UltimaEditSession         * m_session  = nullptr;
    size_t                      m_entry    = 0;
    bool                        m_hasItems = false;
    bool                        m_hasName  = false;

    UltimaFieldControls         m_fields;
    UltimaItemList              m_items;
    DxuiLabel                   m_name;
    DxuiLabel                   m_identity;
    DxuiLabel                   m_level;
    DxuiLabel                   m_exp;
    DxuiLabel                   m_nameLabel;
    DxuiTextInput               m_nameEdit;
    DxuiLabel                   m_attrLabel;
    DxuiLabel                   m_conditionLabel;
    DxuiLabel                   m_hpOf;
    DxuiLabel                   m_magicMost;
    DxuiLabel                   m_inventoryLabel;
    DxuiButton                  m_addItems { L"Add items..." };
    DxuiLabel                   m_marksLabel;
    DxuiLabel                   m_cardsLabel;
    DxuiLabel                   m_rowLevel;
    DxuiLabel                   m_locationLabel;
    DxuiLabel                   m_location;
    DxuiLabel                   m_vehiclesLabel;
    DxuiLabel                   m_vehicles;
    DxuiLabel                   m_note;
    AppleFilePropertiesPanel    m_header;
    AppleFilePropertiesPanel    m_attributes;
    AppleFilePropertiesPanel    m_condition;
    AppleFilePropertiesPanel    m_inventoryPart;
    AppleFilePropertiesPanel    m_flagsPart;
};
