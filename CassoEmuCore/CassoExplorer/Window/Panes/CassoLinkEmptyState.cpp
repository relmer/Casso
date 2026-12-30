#include "Pch.h"

#include "CassoExplorer/Window/Panes/CassoLinkEmptyState.h"
#include "CassoExplorer/Window/Panes/CassoLinkConnectPicture.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoExplorer/Window/IExplorerWindow.h"
#include "CassoExplorer/Window/Managers/CassoLinkDriveManager.h"
#include "CassoExplorer/Window/Managers/CassoLinkManager.h"
#include "CassoExplorer/Window/Managers/CassoLinkWizardManager.h"
#include "CassoExplorer/Window/Managers/ExplorerInput.h"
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
//  CassoLinkEmptyState::GetStartLighten
//
//  A sine wave over kPulsePeriodMs, starting at the normal fill.
//
////////////////////////////////////////////////////////////////////////////////

float CassoLinkEmptyState::GetStartLighten (int64_t elapsedMs)
{
    int64_t  inPeriod = (elapsedMs > 0) ? elapsedMs % kPulsePeriodMs : 0;
    double   angle    = 2.0 * std::numbers::pi * (double) inPeriod / (double) kPulsePeriodMs;



    return kPulseLighten * (float) ((1.0 - std::cos (angle)) / 2.0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkEmptyState::Create
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkEmptyState::Create()
{
    m_page = m_context.window.CreateChild<MarkdownPane>();
    m_page->SetMarkdown   (kAbout);
    m_page->SetOnOpenLink ([this] (const std::string & url) { OpenLink (url); });

    m_picture = m_context.window.CreateChild<CassoLinkConnectPicture>();

    m_start = m_context.window.CreateChild<DxuiButton> (kStartLabel);
    m_start->SetVariant (DxuiButton::Variant::Primary);
    m_start->SetOnClick ([this]() { m_context.linkWizard.Open(); });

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
//  Top to bottom in one column: the page as tall as its text, the picture,
//  Get started, and the tour and save buttons side by side while they fit
//  and one under another when they don't. Everything below the page is
//  centered on the column.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkEmptyState::Layout (const RECT & rect)
{
    int  pad      = m_context.scaler.ToPx (kPaddingDip);
    int  section  = m_context.scaler.ToPx (kSectionGapDip);
    int  gap      = m_context.scaler.ToPx (kButtonGapDip);
    int  height   = m_context.scaler.ToPx (kButtonHeightDip);
    int  tourW    = m_context.scaler.ToPx (kButtonWidthDip);
    int  saveW    = tourW;
    int  pictureW = m_context.scaler.ToPx (CassoLinkConnectPicture::GetWidthDip());
    int  pictureH = m_context.scaler.ToPx (CassoLinkConnectPicture::kIconDip);
    int  spare    = (std::max) (0, (int) (rect.right - rect.left) - 2 * pad - m_context.scaler.ToPx (kPageWidthDip));
    int  left     = rect.left + pad + spare / 2;
    int  right    = (std::max) (left, (std::min) ((int) rect.right - pad, left + m_context.scaler.ToPx (kPageWidthDip)));
    int  widest   = (std::max) (pictureW, tourW);
    int  centerX  = (std::max) ((left + right) / 2, left + widest / 2);    // a narrow pane cuts off the right side, not the left
    int  y        = rect.top + pad;
    int  pageH    = 0;



    m_rect = rect;

    //  The page is laid out at the column's width first, so its height is
    //  measured at that width.
    m_page->Layout (RECT { left, y, right, (std::max) (y, (int) rect.bottom) }, m_context.scaler);
    pageH = (std::min) (m_page->GetContentHeightPx(), (std::max) (0, (int) rect.bottom - y));
    m_page->Layout (RECT { left, y, right, y + pageH }, m_context.scaler);
    y += pageH + m_context.scaler.ToPx (kPictureGapDip);

    m_picture->Layout (RECT { centerX - pictureW / 2, y, centerX + pictureW / 2, y + pictureH }, m_context.scaler);
    y += pictureH + section;

    LayoutCentered (m_start, centerX, y, tourW, m_context.scaler.ToPx (kStartHeightDip));
    y += m_context.scaler.ToPx (kStartHeightDip + kStartGapDip);

    if (tourW + gap + saveW <= right - left)
    {
        LayoutCentered (m_tour, centerX - (gap + saveW) / 2, y, tourW, height);
        LayoutCentered (m_save, centerX + (tourW + gap) / 2, y, saveW, height);
    }
    else
    {
        LayoutCentered (m_tour, centerX, y,                tourW, height);
        LayoutCentered (m_save, centerX, y + height + gap, saveW, height);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkEmptyState::LayoutCentered
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkEmptyState::LayoutCentered (DxuiButton * button, int centerX, int top, int widthPx, int heightPx)
{
    button->Layout (RECT { centerX - widthPx / 2, top, centerX - widthPx / 2 + widthPx, top + heightPx }, m_context.scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkEmptyState::SetVisible
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkEmptyState::SetVisible (bool visible)
{
    bool  isShown = visible && !m_isVisible;



    m_isVisible = visible;

    if (!visible)
    {
        m_focusedButton = -1;
    }

    m_page->SetVisible    (visible);
    m_picture->SetVisible (visible);
    m_start->SetVisible   (visible);
    m_tour->SetVisible    (visible);
    m_save->SetVisible    (visible);

    //  The animation runs on the window's tick, which stops once the empty
    //  state is hidden and Tick returns false.
    if (isShown)
    {
        m_shownMs = -1;
        m_context.window.ArmTick();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkEmptyState::Tick
//
//  Time is counted from the first tick after the empty state appears. Once
//  a paint measures the page at a new height, everything under it moves.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkEmptyState::Tick (int64_t nowMs)
{
    int64_t  elapsedMs = 0;



    if (!m_isVisible)
    {
        return false;
    }

    if (m_shownMs < 0)
    {
        m_shownMs = nowMs;
    }

    elapsedMs = nowMs - m_shownMs;

    if (m_page->SyncHeight())
    {
        Layout (m_rect);
    }

    m_picture->SetElapsedMs (elapsedMs);
    m_start->SetFillLighten (GetStartLighten (elapsedMs));

    //  A click in another pane takes focus off the buttons.
    if (m_focusedButton >= 0 && m_context.input.GetFocusPane() != ExplorerPane::List)
    {
        FocusButton (-1);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkEmptyState::HandleFocusEntered
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkEmptyState::HandleFocusEntered (bool forward)
{
    if (m_isVisible)
    {
        FocusButton (forward ? 0 : kButtonCount - 1);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkEmptyState::HandleTabKey
//
//  Returns false once the walk passes the first or last button, so the walk
//  moves on to the next pane.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkEmptyState::HandleTabKey (const DxuiKeyEvent & ev)
{
    if (!m_isVisible || m_focusedButton < 0)
    {
        return false;
    }

    FocusButton (GetTabButton (m_focusedButton, ev.shift));

    return m_focusedButton >= 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkEmptyState::GetTabButton
//
////////////////////////////////////////////////////////////////////////////////

int CassoLinkEmptyState::GetTabButton (int focused, bool backward)
{
    int  next = focused + (backward ? -1 : 1);



    return (next >= 0 && next < kButtonCount) ? next : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkEmptyState::HandleKey
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkEmptyState::HandleKey (const DxuiKeyEvent & ev)
{
    DxuiButton  * buttons[kButtonCount] = { m_start, m_tour, m_save };
    bool          isHandled             = false;



    if (!m_isVisible || ev.kind != DxuiKeyEventKind::Down || ev.ctrl || ev.alt)
    {
        return false;
    }

    switch (ev.vk)
    {
        case VK_RETURN:
        case VK_SPACE:
            if (m_focusedButton >= 0)
            {
                buttons[m_focusedButton]->Click();
                isHandled = true;
            }

            break;

        case VK_LEFT:
        case VK_UP:
            FocusButton ((std::max) (0, m_focusedButton - 1));
            isHandled = true;
            break;

        case VK_RIGHT:
        case VK_DOWN:
            FocusButton ((std::min) (kButtonCount - 1, m_focusedButton + 1));
            isHandled = true;
            break;
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkEmptyState::FocusButton
//
//  -1 takes focus off every button.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkEmptyState::FocusButton (int index)
{
    DxuiButton  * buttons[kButtonCount] = { m_start, m_tour, m_save };



    m_focusedButton = index;

    for (int i = 0; i < kButtonCount; i++)
    {
        buttons[i]->SetFocusCueVisible (true);
        buttons[i]->SetFocused (i == index);
    }

    m_context.window.Invalidate();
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
    std::string        section;



    if (ExplorerHelpTopics::TryParseLink (url, topic, section))
    {
        if (m_context.app.help != nullptr)
        {
            m_context.app.help->ShowHelp (topic, section, m_context.window.GetHwnd(), m_context.theme);
        }
    }
    else if (url.starts_with ("https://"))
    {
        ShellExecuteW (m_context.window.GetHwnd(), L"open", TextEncoding::Utf8ToWide (url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}
