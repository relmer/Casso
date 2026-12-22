#include "Pch.h"

#include "CassoExplorer/Window/Managers/ExplorerTips.h"
#include "CassoExplorer/CassoExplorerShell.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTips::ExplorerTips
//
////////////////////////////////////////////////////////////////////////////////

ExplorerTips::ExplorerTips (ExplorerContext & context)
    : m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTips::ShowHoverTip
//
//  One tooltip serves every part of the window. Each part hides only a tip it
//  showed itself, so a move that one part has no tip for does not take down
//  another's.
//
////////////////////////////////////////////////////////////////////////////////

//  ExplorerTips::ShowHoverTipBelow
//
//  Below its anchor rather than at the pointer, or above where there is no room.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTips::ShowHoverTipBelow (TipOwner owner, const RECT & anchor, const std::wstring & text)
{
    m_tipOwner = owner;
    m_tooltip.SetLink (L"", nullptr);
    m_tooltip.SetFollowPointer (false);
    m_tooltip.RequestShow (anchor, text, CassoExplorerWindow::GetNowMs());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTips::ShowNoticeBelow
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTips::ShowNoticeBelow (TipOwner owner, const RECT & anchor, const std::wstring & text)
{
    static constexpr int  s_kNoticeMs = 6000;



    m_tipOwner = owner;
    m_tooltip.SetLink (L"", nullptr);
    m_tooltip.SetSwatches ({});
    m_tooltip.SetFollowPointer (false);
    m_tooltip.ShowTimed (anchor, text, CassoExplorerWindow::GetNowMs(), s_kNoticeMs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTips::ShowHoverTip
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTips::ShowHoverTip (TipOwner owner, const RECT & anchor, const std::wstring & text, float maxWidthDip)
{
    m_tipOwner = owner;
    m_tooltip.SetLink (L"", nullptr);
    m_tooltip.SetSwatches ({});
    m_tooltip.SetFollowPointer (true);
    m_tooltip.SetMaxTextWidthDip (maxWidthDip);
    m_tooltip.RequestShow (anchor, text, CassoExplorerWindow::GetNowMs());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTips::ShowLinkTip
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTips::ShowLinkTip (TipOwner owner, const RECT & anchor, const std::wstring & text, const std::wstring & link, DxuiTooltip::LinkFn onLink)
{
    //  Skip SetLink when this owner's link tip is already up, so a move over
    //  the control doesn't reset the link's hover state.
    if (m_tipOwner != owner || !m_tooltip.HasLink())
    {
        m_tooltip.SetLink (link, std::move (onLink));
    }

    m_tipOwner = owner;
    m_tooltip.SetSwatches ({});
    m_tooltip.SetFollowPointer (true);
    m_tooltip.SetMaxTextWidthDip (DxuiTooltip::kDefaultMaxTextWidthDip);
    m_tooltip.RequestShow (anchor, text, CassoExplorerWindow::GetNowMs());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTips::ShowSwatchTip
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTips::ShowSwatchTip (TipOwner owner, const RECT & anchor, const std::wstring & text, const std::vector<DxuiTooltipSwatch> & swatches)
{
    m_tipOwner = owner;
    m_tooltip.SetLink            (L"", nullptr);
    m_tooltip.SetFollowPointer   (true);
    m_tooltip.SetMaxTextWidthDip (DxuiTooltip::kDefaultMaxTextWidthDip);
    m_tooltip.SetSwatches        (swatches);
    m_tooltip.RequestShowNowBelowPointer (POINT { anchor.left, anchor.top }, text, CassoExplorerWindow::GetNowMs());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTips::HideHoverTip
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTips::HideHoverTip (TipOwner owner)
{
    if (m_tipOwner == owner)
    {
        m_tooltip.RequestHide (CassoExplorerWindow::GetNowMs());
        m_tipOwner = TipOwner::None;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTips::Tick
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTips::Tick (int64_t nowMs)
{
    if (m_tooltip.WantsTick())
    {
        m_tooltip.Tick (nowMs);
    }
}
