#pragma once

#include "Pch.h"

#include "FileTypes/WizardryCharacter.h"

class IDxuiTheme;
class RosterEditSession;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookPanel
//
//  The spell book's content: a line of advice, then one card with the Mage
//  page at the left and the Priest page at the right, then the selected
//  spell's detail. Left and Right switch pages.
//
////////////////////////////////////////////////////////////////////////////////

class WizardrySpellBookPanel : public DxuiPanel
{
public:
    struct Page
    {
        DxuiLabel     * title = nullptr;
        DxuiLabel     * count = nullptr;
        DxuiListView  * list  = nullptr;
    };

    struct Parts
    {
        DxuiLabel  * prompt  = nullptr;
        DxuiLabel  * detail  = nullptr;
        DxuiLabel  * facts   = nullptr;
        Page         pages[2];      // Mage, then Priest
    };

    void     Init              (const Parts & parts);
    void     SetOnChildPressed (std::function<void (IDxuiControl *)> fn) { m_onPressed = std::move (fn); }
    void     SetIsItemRow      (std::function<bool (int, int)> fn) { m_isItemRow = std::move (fn); }
    void     SetOnListKey      (std::function<bool (int, WPARAM)> fn) { m_onListKey = std::move (fn); }
    void     SetOnMouse        (std::function<void (const DxuiMouseEvent &)> fn) { m_onMouse = std::move (fn); }
    void     Layout            (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void     Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool     OnMouse           (const DxuiMouseEvent & ev) override;
    bool     OnDescendantKey   (const DxuiKeyEvent & ev) override;
    LPCWSTR  GetCursorForPoint (POINT clientPx) const override;

    static constexpr int    kLineDip       = 28;
    static constexpr int    kDetailLineDip = 20;
    static constexpr int    kDetailLines   = 3;
    static constexpr int    kPageTitleDip  = 56;
    static constexpr int    kGapDip        = 8;
    static constexpr int    kPadDip        = 16;
    static constexpr float  kCardRadiusDip = 8.0f;

private:
    void  LayoutPage        (const Page & page, const RECT & boundsPx, const DxuiDpiScaler & scaler);
    void  PaintHeadingRules (IDxuiPainter & painter, const IDxuiTheme & theme, int page) const;

    Parts                                           m_parts;
    RECT                                            m_card    = {};
    RECT                                            m_divider = {};
    DxuiDpiScaler                                   m_scaler;
    std::function<void (IDxuiControl *)>            m_onPressed;
    std::function<bool (int, int)>                  m_isItemRow;
    std::function<bool (int, WPARAM)>               m_onListKey;
    std::function<void (const DxuiMouseEvent &)>    m_onMouse;
};





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookDialog
//
//  Every spell of the character's game on two pages, Mage and Priest, by
//  spell level, with a check box on each known spell and each level's
//  casts as OK would write them. OK adds and removes the spells whose
//  check changed, and the session sets the spell points by the game's
//  formula.
//
////////////////////////////////////////////////////////////////////////////////

class WizardrySpellBookDialog : public DxuiDialogWindow
{
public:
    //  True when OK changed the spells known.
    static bool  Show (HWND owner, const IDxuiTheme * theme, RosterEditSession & session, size_t edit);

protected:
    void  OnCreate     () override;
    void  OnDialogTick () override;
    void  Paint        (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

private:
    void  SetUpList   (DxuiListView & list, int page);
    void  FillPages   ();
    void  FillPage    (int page);
    void  OnSelection (int page, int row);
    void  OnToggle    (int page, int row);
    bool  OnListKey   (int page, WPARAM vk);
    bool  IsItemRow   (int page, int row) const;
    void  ShowDetail  (int spell);
    void  ShowTip     (const DxuiMouseEvent & ev);

    static constexpr int    s_kWidthDip     = 820;
    static constexpr int    s_kHeightDip    = 640;
    static constexpr int    s_kNoSpell      = -1;
    static constexpr UINT   s_kTipTickMs    = 50;
    static constexpr float  s_kTitleFontDip = 15.0f;

    const IDxuiTheme          * m_theme   = nullptr;
    RosterEditSession         * m_session = nullptr;
    size_t                      m_edit    = 0;
    uint64_t                    m_known   = 0;
    uint64_t                    m_before  = 0;
    std::vector<int>            m_rowSpells[2];
    int                         m_rows[2] = { -1, -1 };
    DxuiLabel                   m_prompt;
    DxuiLabel                   m_detail;
    DxuiLabel                   m_facts;
    DxuiTooltip                 m_tip;
    DxuiLabel                   m_titles[2];
    DxuiLabel                   m_counts[2];
    DxuiListView                m_lists[2];
    WizardrySpellBookPanel    * m_body    = nullptr;
};
