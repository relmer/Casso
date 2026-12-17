#include "Pch.h"

#include "CassoExplorer/ExplorerHelpWindow.h"
#include "Core/TextEncoding.h"
#include "Ui/Dialogs/MarkdownPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerHelpWindow::Open
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<ExplorerHelpWindow> ExplorerHelpWindow::Open (HWND owner, const IDxuiTheme * theme, ExplorerHelpTopic topic)
{
    HRESULT                              hr     = S_OK;
    std::unique_ptr<ExplorerHelpWindow>  window = std::make_unique<ExplorerHelpWindow>();
    DxuiWindow::CreateParams             params;



    window->m_topic = topic;

    params.title                    = GetTitle (topic);
    params.hInstance                = (owner != nullptr) ? (HINSTANCE) GetWindowLongPtrW (owner, GWLP_HINSTANCE) : GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { kWidthDip, kHeightDip };
    params.minSizeDip               = { kMinWidthDip, kMinHeightDip };
    params.resizable                = true;
    params.insetContentBelowCaption = true;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    hr = window->Create (params);
    CHRA (hr);

    window->SetTheme (theme);
    window->ShowModelessDialog (IDCANCEL);

Error:
    return SUCCEEDED (hr) ? std::move (window) : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerHelpWindow::ShowTopic
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerHelpWindow::ShowTopic (ExplorerHelpTopic topic)
{
    m_topic = topic;

    SetTitle (GetTitle (topic));

    if (m_pane != nullptr)
    {
        m_pane->SetMarkdown (ExplorerHelpTopics::GetTopic (topic).markdown);
    }

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerHelpWindow::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerHelpWindow::OnCreate()
{
    m_pane = CreateDialogContent<MarkdownPane>();

    m_pane->SetOnOpenLink ([this] (const std::string & url) { OpenLink (url); });
    m_pane->SetMarkdown   (ExplorerHelpTopics::GetTopic (m_topic).markdown);

    AddDialogButton (L"Close", IDCANCEL);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerHelpWindow::OnDialogTick
//
//  Fits the scroll area to the page once painting has measured it.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerHelpWindow::OnDialogTick()
{
    if (m_pane != nullptr && m_pane->SyncHeight())
    {
        Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerHelpWindow::GetTitle
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ExplorerHelpWindow::GetTitle (ExplorerHelpTopic topic)
{
    return std::wstring (L"Casso Explorer help: ") + ExplorerHelpTopics::GetTopic (topic).title;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerHelpWindow::OpenLink
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerHelpWindow::OpenLink (const std::string & url)
{
    ExplorerHelpTopic  topic = ExplorerHelpTopic::Search;



    if (ExplorerHelpTopics::TryParseLink (url, topic))
    {
        ShowTopic (topic);
    }
    else if (url.starts_with ("https://"))
    {
        ShellExecuteW (GetHwnd(), L"open", TextEncoding::Utf8ToWide (url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerHelp::ShowHelp
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerHelp::ShowHelp (ExplorerHelpTopic topic, HWND owner, const IDxuiTheme * theme)
{
    if (m_window != nullptr && m_window->IsCreated())
    {
        m_window->ShowTopic (topic);
        m_window->ShowModelessDialog (IDCANCEL);
        return;
    }

    m_window = ExplorerHelpWindow::Open (owner, theme, topic);
}
