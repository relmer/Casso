#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/UltimaItemPicker.h"
#include "CassoExplorer/UltimaItemList.h"

class IDxuiTheme;
class UltimaEditSession;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaAddItemsPanel
//
//  The search box over the list, and a line for a message under it.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaAddItemsPanel : public DxuiPanel
{
public:
    struct Parts
    {
        DxuiTextInput   * search = nullptr;
        UltimaItemList  * items  = nullptr;
        DxuiLabel       * note   = nullptr;
    };

    void  Init              (const Parts & parts);
    void  SetOnChildPressed (std::function<void (IDxuiControl *)> fn) { m_onPressed = std::move (fn); }
    void  Layout            (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    bool  OnMouse           (const DxuiMouseEvent & ev) override;
    bool  OnDescendantKey   (const DxuiKeyEvent & ev) override;

private:
    static constexpr int  kSearchDip = 30;
    static constexpr int  kGapDip    = 8;
    static constexpr int  kNoteDip   = 24;

    Parts                                   m_parts;
    std::function<void (IDxuiControl *)>    m_onPressed;
};





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaAddItemsDialog
//
//  Every item of the game with a count for each, and a box that filters them.
//  Add writes the counts into the session's entry.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaAddItemsDialog : public DxuiDialogWindow
{
public:
    //  True when Add changed the entry.
    static bool  Show (HWND owner, const IDxuiTheme * theme, UltimaEditSession & session, size_t entry, const std::wstring & name);

    explicit UltimaAddItemsDialog (UltimaItemPicker picker) : m_picker (std::move (picker)) {}

protected:
    void  OnCreate () override;
    void  Paint    (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

private:
    void  Refresh  ();

    static constexpr int  s_kWidthDip  = 440;
    static constexpr int  s_kHeightDip = 620;

    //  Often enough for a group of the list to slide open or closed.
    static constexpr UINT  s_kSlideTickMs = 50;

    const IDxuiTheme     * m_theme = nullptr;
    UltimaItemPicker       m_picker;
    DxuiTextInput          m_search;
    UltimaItemList         m_items;
    DxuiLabel              m_note;
    DxuiButton           * m_add   = nullptr;
};
