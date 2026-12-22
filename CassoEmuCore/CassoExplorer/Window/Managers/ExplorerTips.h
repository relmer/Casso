#pragma once

#include "Pch.h"


struct ExplorerContext;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTips
//
//  The hover tooltip: whose it is, and the tree's, the list's, the status
//  bar's and a cut-off tree name's tips.
//
////////////////////////////////////////////////////////////////////////////////

class ExplorerTips
{
public:
    //  Which part of the window the hover tooltip belongs to.
    enum class TipOwner { None, Toolbar, Tree, List, Status, Menu, Caption, Search, Preview };

    explicit ExplorerTips (ExplorerContext & context);

    void  ShowHoverTip        (TipOwner owner, const RECT & anchor, const std::wstring & text,
                               float maxWidthDip = DxuiTooltip::kDefaultMaxTextWidthDip);
    void  ShowHoverTipBelow   (TipOwner owner, const RECT & anchor, const std::wstring & text);

    //  A notice below its anchor wherever the pointer is, for a few seconds,
    //  as typing brings up and no pointer move takes down.
    void  ShowNoticeBelow     (TipOwner owner, const RECT & anchor, const std::wstring & text);

    //  A hover tip with a link under its text, which stays up while the
    //  pointer is on it so the link can be clicked.
    void  ShowLinkTip         (TipOwner owner, const RECT & anchor, const std::wstring & text,
                               const std::wstring & link, DxuiTooltip::LinkFn onLink);

    //  A tip with a color swatch beside some of its lines, as the inspector's
    //  tip about the color under the pointer has, put up at once below the
    //  pointer with no delay, as it follows the pointer from cell to cell.
    void  ShowSwatchTip       (TipOwner owner, const RECT & anchor, const std::wstring & text, const std::vector<DxuiTooltipSwatch> & swatches);
    void  HideHoverTip        (TipOwner owner);

    //  The tooltip, which follows the pointer, at the window's DPI and size.
    void  Create        (DxuiHwndSource * popupHost) { m_tooltip.SetPopupHost (popupHost); m_tooltip.SetFollowPointer (true); }
    void  ApplyTheme    (const DxuiTheme & theme) { m_tooltip.SetTheme (theme); }
    void  Layout        (const DxuiDpiScaler & scaler, int widthPx, int heightPx) { m_tooltip.Layout (m_tooltip.GetBounds(), scaler); m_tooltip.SetViewportSize (widthPx, heightPx); }
    void  HideImmediate () { m_tooltip.HideImmediate(); }

    TipOwner             GetOwner   () const { return m_tipOwner; }
    const DxuiTooltip  & GetTooltip () const { return m_tooltip; }

    bool  WantsTick     () const { return m_tooltip.WantsTick() || m_tooltip.IsVisible(); }
    void  Tick          (int64_t nowMs);

private:
    ExplorerContext  & m_context;
    DxuiTooltip        m_tooltip;
    POINT              m_listTipPoint  = {};   // where the pointer last was over the list
    bool               m_listTipActive = false;
    TipOwner           m_tipOwner      = TipOwner::None;
};
