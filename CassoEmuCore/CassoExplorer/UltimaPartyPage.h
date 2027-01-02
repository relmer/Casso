#pragma once

#include "Pch.h"

#include "CassoExplorer/IUltimaPage.h"
#include "CassoExplorer/UltimaFieldControls.h"
#include "CassoExplorer/UltimaItemList.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPageTabs
//
//  A tab strip that sizes its tabs to their labels.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaPageTabs : public DxuiTabStrip
{
public:
    void  SetLabels (IDxuiTextRenderer * text, std::vector<std::wstring> labels);
    void  Layout    (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;

private:
    static constexpr float  s_kPadDip = 16.0f;

    IDxuiTextRenderer          * m_text = nullptr;
    std::vector<std::wstring>    m_labels;
};





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPartyPage
//
//  What the party has together, and where it is. In Ultima IV, the virtues
//  and the quest's items are on a second page. In Ultima III, the party has
//  only its place.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaPartyPage : public IUltimaPage
{
public:
    void                                             Create        (const UltimaPageHost & host, UltimaEditSession & session, size_t entry);

    //  Called when the user selects the other page. GetParts then has it.
    void                                             SetOnPage     (std::function<void()> fn) { m_onPage = std::move (fn); }

    CharacterPanel::Parts                            GetParts      () override;
    void                                             Load          (size_t entry) override;
    void                                             Refresh       () override;
    std::vector<IDxuiControl *>                      GetTabOrder   () override;
    std::vector<std::pair<WPARAM, IDxuiControl *>>   GetAccessKeys () override;
    std::vector<std::pair<WPARAM, IDxuiControl *>>   GetGroupKeys  () override;
    UltimaItemList                                 * GetItemList   () override { return m_hasItems && !m_isQuest ? &m_items : nullptr; }
    bool                                             TryGetTip     (POINT point, RECT & outBounds, std::wstring & outText) const override;

private:
    using Id  = UltimaField::Id;
    using Row = AppleFilePropertiesPanel::Row;

    void          CreateFields  ();
    void          StyleLabels   ();
    void          AddHeader     ();
    void          AddSupplies   ();
    void          AddInventory  ();
    void          AddVirtues    ();
    void          AddQuestItems ();
    void          AddFlagRows   (Id id, DxuiLabel & label, std::vector<Row> & ioRows);
    void          FillItems     ();
    void          ShowAddItems  ();

    static constexpr int    s_kRowDip         = 28;
    static constexpr int    s_kRowGapDip      = 4;
    static constexpr int    s_kHeadingDip     = 26;
    static constexpr int    s_kLineDip        = 20;
    static constexpr int    s_kTabsDip        = 34;
    static constexpr int    s_kItemListDip    = 316;
    static constexpr int    s_kButtonRowDip   = 32;
    static constexpr int    s_kButtonTallDip  = 28;
    static constexpr int    s_kNoteDip        = 52;
    static constexpr int    s_kCountDip       = 120;
    static constexpr int    s_kLabelDip       = 84;
    static constexpr int    s_kSupplyDip      = 90;
    static constexpr int    s_kSecondLabelDip = 76;
    static constexpr int    s_kWideColumnDip  = 480;
    static constexpr int    s_kVirtueLabelDip = 90;
    static constexpr int    s_kVirtueDip      = 56;
    static constexpr int    s_kAvatarDip      = 76;
    static constexpr int    s_kVirtuesDip     = 240;
    static constexpr int    s_kQuestLabelDip  = 60;
    static constexpr int    s_kQuestComboDip  = 130;
    static constexpr int    s_kQuestFlagDip   = 150;
    static constexpr int    s_kFlagLabelDip   = 60;
    static constexpr int    s_kFlagDip        = 96;
    static constexpr size_t s_kFlagsInRow     = 4;
    static constexpr size_t s_kSuppliesInRow  = 2;
    static constexpr float  s_kNameFontDip    = 20.0f;
    static constexpr float  s_kHeadingFontDip = 12.0f;

    UltimaPageHost                               m_host;
    UltimaEditSession                          * m_session   = nullptr;
    size_t                                       m_entry     = 0;
    bool                                         m_hasItems  = false;
    bool                                         m_hasQuest  = false;
    bool                                         m_isQuest   = false;       // the second page is selected
    bool                                         m_isLoading = false;
    std::function<void()>                        m_onPage;

    UltimaFieldControls                          m_fields;
    std::vector<std::unique_ptr<DxuiCheckbox>>   m_avatars;                // by virtue
    UltimaItemList                               m_items;
    UltimaPageTabs                               m_tabs;
    DxuiLabel                                    m_name;
    DxuiLabel                                    m_count;
    DxuiLabel                                    m_members;
    DxuiLabel                                    m_locationLabel;
    DxuiLabel                                    m_location;
    DxuiButton                                   m_move { L"Move to a safe place" };
    DxuiLabel                                    m_transportLabel;
    DxuiLabel                                    m_transport;
    DxuiLabel                                    m_suppliesLabel;
    DxuiLabel                                    m_inventoryLabel;
    DxuiButton                                   m_addItems { L"Add items..." };
    DxuiLabel                                    m_virtuesLabel;
    DxuiLabel                                    m_questLabel;
    DxuiLabel                                    m_stonesLabel;
    DxuiLabel                                    m_runesLabel;
    DxuiLabel                                    m_note;
    AppleFilePropertiesPanel                     m_header;
    AppleFilePropertiesPanel                     m_supplies;
    AppleFilePropertiesPanel                     m_noColumn;               // at the right of the supplies
    AppleFilePropertiesPanel                     m_inventoryPart;
    AppleFilePropertiesPanel                     m_virtuesPart;
    AppleFilePropertiesPanel                     m_questPart;
    AppleFilePropertiesPanel                     m_flagsPart;
    AppleFilePropertiesPanel                     m_notePart;
};
