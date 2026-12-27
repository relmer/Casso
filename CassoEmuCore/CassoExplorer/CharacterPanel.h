#pragma once

#include "Pch.h"

class AppleFilePropertiesPanel;





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterPanel
//
//  The content of a character editor's dialog: the character list at the
//  left, if the game has more than one character, and beside it the selected character's header, two columns of
//  labels and values, and the sections below them. A dialog's lists and
//  body buttons get their color and width here too.
//
////////////////////////////////////////////////////////////////////////////////

class CharacterPanel : public DxuiPanel, public IDxuiMeasuredContent
{
public:
    static constexpr int  kLeftColumnDip = 128;

    //  The sections are from top to bottom, each under a rule. The list is null
    //  for a game with one character.
    struct Parts
    {
        DxuiListView                            * list        = nullptr;
        AppleFilePropertiesPanel                * header      = nullptr;
        AppleFilePropertiesPanel                * leftColumn  = nullptr;
        AppleFilePropertiesPanel                * rightColumn = nullptr;
        std::vector<AppleFilePropertiesPanel *>   sections;

        int  leftColumnDip = kLeftColumnDip;
    };

    void     Init               (const Parts & parts);

    //  Other parts in place of the ones displayed, with the same list.
    void     SetParts           (const Parts & parts);
    void     SetOnChildPressed  (std::function<void (IDxuiControl *)> fn) { m_onPressed = std::move (fn); }
    void     SetOnMouse         (std::function<void (const DxuiMouseEvent &)> fn) { m_onMouse = std::move (fn); }
    void     SetIsItemRow       (std::function<bool (int)> fn) { m_isItemRow = std::move (fn); }
    void     SetOnListKey       (std::function<bool (WPARAM)> fn) { m_onListKey = std::move (fn); }
    void     SetTextRenderer    (IDxuiTextRenderer * text) { m_text = text; }

    //  Called once the controls have their widths. It sets the heights of the
    //  rows of wrapped text, and returns whether one changed.
    void     SetOnFitRows       (std::function<bool()> fn) { m_onFitRows = std::move (fn); }
    void     Layout             (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    bool     OnMouse            (const DxuiMouseEvent & ev) override;
    bool     OnDescendantKey    (const DxuiKeyEvent & ev) override;
    LPCWSTR  GetCursorForPoint  (POINT clientPx) const override;
    void     Paint              (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool     TryMeasureHeightPx (IDxuiTextRenderer & text, const IDxuiTheme & theme, int widthPx, int & heightPx) override;

    static constexpr int    kListMinWidthDip = 160;
    static constexpr int    kListMaxWidthDip = 240;
    static constexpr int    kGapDip          = 16;
    static constexpr int    kSectionGapDip   = 5;
    static constexpr int    kRosterPadDip    = 12;
    static constexpr int    kSheetPadDip     = 16;
    static constexpr float  kCardRadiusDip   = 8.0f;
    static constexpr float  kInsetShadeDark  = 0.25f;
    static constexpr float  kInsetShadeLight = 0.06f;

    //  The card's fill, a darker shade of the dialog's background.
    static uint32_t  GetInsetColor (const IDxuiTheme & theme);

    //  Thousands separators in a number field.
    static void  GroupDigits (DxuiTextInput & input);

    //  One width for all the buttons in a dialog's body: the widest label's.
    static int  GetButtonWidthDip (std::initializer_list<const DxuiButton *> buttons);

    //  The whole height a label's text takes, wrapped at the label's width.
    static int  GetTextHeightDip (const DxuiLabel & label);

    //  True when a press over the list lands on a heading, which can't be
    //  selected; false for an item, empty space or the scrollbar.
    static bool  IsHeadingPress (const DxuiListView & list, const DxuiMouseEvent & ev, const std::function<bool (int)> & isItemRow);

protected:
    //  Called with every mouse event, before the list and the other parts.
    virtual void  OnEveryMouse (const DxuiMouseEvent & ev);

private:
    void  LayoutParts       (const RECT & boundsPx, const DxuiDpiScaler & scaler);
    int   GetRightHeightDip () const;
    int   GetListWidthPx    (const RECT & boundsPx, const DxuiDpiScaler & scaler) const;

    Parts                                           m_parts;
    std::vector<AppleFilePropertiesPanel *>         m_panels;               // every part except the list
    std::set<AppleFilePropertiesPanel *>            m_adopted;              // of every page
    IDxuiTextRenderer                             * m_text    = nullptr;
    std::vector<RECT>                               m_rules;
    RECT                                            m_divider = {};
    DxuiDpiScaler                                   m_scaler;
    std::function<void (IDxuiControl *)>            m_onPressed;
    std::function<void (const DxuiMouseEvent &)>    m_onMouse;
    std::function<bool (int)>                       m_isItemRow;
    std::function<bool (WPARAM)>                    m_onListKey;
    std::function<bool()>                           m_onFitRows;
};
