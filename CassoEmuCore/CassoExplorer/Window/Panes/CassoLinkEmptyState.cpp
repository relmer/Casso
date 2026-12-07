#include "Pch.h"

#include "CassoExplorer/Window/Panes/CassoLinkEmptyState.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoExplorer/Window/IExplorerWindow.h"
#include "CassoExplorer/Window/Managers/CassoLinkDriveManager.h"
#include "CassoExplorer/Window/Managers/CassoLinkManager.h"
#include "CassoExplorer/Window/Managers/ExplorerWalkthroughs.h"
#include "CassoExplorer/IExplorerHelp.h"
#include "CassoExplorer/Model/ExplorerHelpTopics.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "Core/TextEncoding.h"
#include "Ui/Dialogs/MarkdownPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkEmptyState::CassoLinkEmptyState
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkEmptyState::CassoLinkEmptyState (ExplorerContext & context)
    : m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkEmptyState::IsEmptyCassoLink
//
//  A connection's row has its link id as its path. The Full Send folder and
//  the Add a CassoLink connection row are not connections.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkEmptyState::IsEmptyCassoLink (const Location & location, const std::vector<CatalogRow> & rows)
{
    if (location.kind != Location::Kind::Root || location.path != TreeModel::kCassoLinkRootId)
    {
        return false;
    }

    return std::none_of (rows.begin(), rows.end(), [] (const CatalogRow & row)
    {
        std::wstring  link;
        int           slot  = 0;
        int           drive = 0;

        return TreeModel::TryParseLinkId (row.hostPath, link, slot, drive);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkEmptyState::Create
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkEmptyState::Create()
{
    m_page = m_context.window.CreateChild<MarkdownPane>();
    m_page->SetMarkdown   (ExplorerHelpTopics::GetTopic (ExplorerHelpTopic::CassoLink).markdown);
    m_page->SetOnOpenLink ([this] (const std::string & url) { OpenLink (url); });

    m_add = m_context.window.CreateChild<DxuiButton> (kAddLabel);
    m_add->SetVariant (DxuiButton::Variant::Primary);
    m_add->SetOnClick ([this]() { m_context.cassoLinkManager.EditConnection (std::string()); });

    m_tour = m_context.window.CreateChild<DxuiButton> (kTourLabel);
    m_tour->SetOnClick ([this]() { m_context.walkthroughs.Start (ExplorerTopic::CassoLink); });

    m_save = m_context.window.CreateChild<DxuiButton> (kSaveLabel);
    m_save->SetOnClick ([this]() { m_context.linkDrives.SaveLinkDisk (CassoLinkSettings()); });

    SetVisible (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkEmptyState::Layout
//
//  The buttons in a row at the top, left to right while they fit and one
//  under another when they don't, and the page under them.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkEmptyState::Layout (const RECT & rect)
{
    int                          pad     = m_context.scaler.ToPx (kPaddingDip);
    int                          gap     = m_context.scaler.ToPx (kButtonGapDip);
    int                          height  = m_context.scaler.ToPx (kButtonHeightDip);
    int                          left    = rect.left + pad;
    int                          right   = (std::max) (left, (std::min) ((int) rect.right - pad, left + m_context.scaler.ToPx (kPageWidthDip)));
    int                          x       = left;
    int                          y       = rect.top + pad;
    std::array<DxuiButton *, 3>  buttons = { m_add, m_tour, m_save };
    std::array<int, 3>           widths  = { kAddWidthDip, kTourWidthDip, kSaveWidthDip };



    for (size_t i = 0; i < buttons.size(); i++)
    {
        int  width = m_context.scaler.ToPx (widths[i]);

        if (x > left && x + width > right)
        {
            x  = left;
            y += height + gap;
        }

        buttons[i]->Layout (RECT { x, y, x + width, y + height }, m_context.scaler);
        x += width + gap;
    }

    y += height + pad / 2;

    m_page->Layout (RECT { left, (std::min) (y, (int) rect.bottom), right, (std::max) (y, (int) rect.bottom) }, m_context.scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkEmptyState::SetVisible
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkEmptyState::SetVisible (bool visible)
{
    m_isVisible = visible;

    m_page->SetVisible (visible);
    m_add->SetVisible  (visible);
    m_tour->SetVisible (visible);
    m_save->SetVisible (visible);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkEmptyState::Tick
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkEmptyState::Tick()
{
    return m_isVisible && m_page->SyncHeight();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkEmptyState::OpenLink
//
//  A link to another help page opens it in the help window; a web link opens
//  in the browser.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkEmptyState::OpenLink (const std::string & url)
{
    ExplorerHelpTopic  topic = ExplorerHelpTopic::CassoLink;



    if (ExplorerHelpTopics::TryParseLink (url, topic))
    {
        if (m_context.app.help != nullptr)
        {
            m_context.app.help->ShowHelp (topic, m_context.window.GetHwnd(), m_context.theme);
        }
    }
    else if (url.starts_with ("https://"))
    {
        ShellExecuteW (m_context.window.GetHwnd(), L"open", TextEncoding::Utf8ToWide (url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}
