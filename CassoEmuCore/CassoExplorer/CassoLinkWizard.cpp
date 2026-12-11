#include "Pch.h"

#include "CassoExplorer/CassoLinkWizard.h"
#include "CassoExplorer/ILinkWizardHost.h"
#include "CassoExplorer/LinkWizard/LinkWizardAdtProPage.h"
#include "CassoExplorer/LinkWizard/LinkWizardBootPage.h"
#include "CassoExplorer/LinkWizard/LinkWizardChecklistPage.h"
#include "CassoExplorer/LinkWizard/LinkWizardConnectionPage.h"
#include "CassoExplorer/LinkWizard/LinkWizardFinishPage.h"
#include "CassoExplorer/LinkWizard/LinkWizardIntroPage.h"
#include "CassoExplorer/LinkWizard/LinkWizardRoutePage.h"
#include "CassoExplorer/LinkWizard/LinkWizardSavePage.h"
#include "CassoExplorer/LinkWizard/LinkWizardSetupPage.h"
#include "CassoExplorer/LinkWizard/LinkWizardWritePage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizard::CassoLinkWizard
//
//  The step list starts with the labels of the route the checklist allows,
//  or the one-time setup's when it allows none.
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkWizard::CassoLinkWizard (ILinkWizardHost & host, const LinkWizardChecklist & checklist)
    : m_host      (host),
      m_checklist (checklist)
{
    LinkWizardRoutes::ApplyModel (m_checklist);
    ChooseRoute();

    SetDesignWidthDip  (kWidthDip);
    SetDesignHeightDip (kHeightDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizard::~CassoLinkWizard
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkWizard::~CassoLinkWizard()
{
    DestroyBackend();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizard::Open
//
//  As the Options dialog's frame: a close box only, below the caption,
//  centered on the owner and fitted to its monitor.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkWizard::Open (HWND owner, const IDxuiTheme * theme)
{
    HRESULT                   hr     = S_OK;
    DxuiWindow::CreateParams  params;



    params.title                    = kpszTitle;
    params.hInstance                = (owner != nullptr) ? (HINSTANCE) GetWindowLongPtrW (owner, GWLP_HINSTANCE) : GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { kWidthDip, kHeightDip };
    params.minSizeDip               = { kWidthDip, kMinHeightDip };
    params.fitToWorkArea            = true;
    params.resizable                = true;
    params.insetContentBelowCaption = true;
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    hr = Create (params);
    CHRA (hr);

    SetTheme (theme);
    ShowModelessDialog (IDOK);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizard::OnBuildPages
//
//  In LinkWizardPage's order, so each page's index is its place.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkWizard::OnBuildPages()
{
    CreatePage<LinkWizardIntroPage>      (L"Get started",     *this);
    CreatePage<LinkWizardChecklistPage>  (L"What you have",   *this);
    CreatePage<LinkWizardConnectionPage> (L"Connection",      *this);
    CreatePage<LinkWizardRoutePage>      (L"How to connect",  *this);
    CreatePage<LinkWizardSavePage>       (L"Save",            *this);
    CreatePage<LinkWizardAdtProPage>     (L"ADTPro",          *this);
    CreatePage<LinkWizardSetupPage>      (L"Start CassoLink", *this);
    CreatePage<LinkWizardWritePage>      (L"Write",           *this);
    CreatePage<LinkWizardBootPage>       (L"Boot",            *this);
    CreatePage<LinkWizardFinishPage>     (L"Done",            *this);

    SetPageSteps();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizard::GetLinkPage
//
////////////////////////////////////////////////////////////////////////////////

LinkWizardPageBase * CassoLinkWizard::GetLinkPage (LinkWizardPage page) const
{
    return dynamic_cast<LinkWizardPageBase *> (GetPage ((int) page));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizard::ChooseRoute
//
//  The first route the checklist allows. With none, the step list ends at
//  How to connect.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkWizard::ChooseRoute()
{
    std::vector<LinkWizardRoute>  routes = LinkWizardRoutes::GetRoutes (m_checklist);
    std::vector<std::wstring>     steps;



    m_hasRoute = !routes.empty();

    if (m_hasRoute)
    {
        SetRoute (routes.front());
    }
    else
    {
        //  With no way to connect, the list ends at the page of missing items.
        steps = LinkWizardRoutes::GetSteps (m_route);
        steps.resize (kRouteStepCount);
        SetSteps (steps);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizard::SetRoute
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkWizard::SetRoute (LinkWizardRoute route)
{
    m_route    = route;
    m_hasRoute = true;

    SetPageSteps();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizard::SetPageSteps
//
//  The step list's labels for the route, and each page's row in it: the
//  pages before Route in order, then the route's pages after them.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkWizard::SetPageSteps()
{
    std::vector<LinkWizardPage>  sequence = LinkWizardRoutes::GetPageSequence (m_route);
    DxuiWizardPage             * page     = nullptr;



    SetSteps (LinkWizardRoutes::GetSteps (m_route));

    for (int i = 0; i < GetPageCount(); i++)
    {
        page = dynamic_cast<DxuiWizardPage *> (GetPage (i));

        if (page != nullptr && i < kRouteStepCount)
        {
            page->SetStep (i);
        }
    }

    for (size_t i = 0; i < sequence.size(); i++)
    {
        page = dynamic_cast<DxuiWizardPage *> (GetPage ((int) sequence[i]));

        if (page != nullptr)
        {
            page->SetStep (kRouteStepCount + (int) i);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizard::GetPageAfter
//
////////////////////////////////////////////////////////////////////////////////

int CassoLinkWizard::GetPageAfter (LinkWizardPage page) const
{
    std::vector<LinkWizardPage>  sequence = LinkWizardRoutes::GetPageSequence (m_route);
    auto                         found    = std::find (sequence.begin(), sequence.end(), page);



    if (page == LinkWizardPage::Route)
    {
        return sequence.empty() ? DxuiWizardPage::kFinishPage : (int) sequence.front();
    }

    if (found == sequence.end() || found + 1 == sequence.end())
    {
        return DxuiWizardPage::kFinishPage;
    }

    return (int) *(found + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizard::MakeSettings
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkSettings CassoLinkWizard::MakeSettings() const
{
    return LinkWizardRoutes::MakeSettings (m_checklist, m_fields);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizard::MakeAdtProSettings
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkSettings CassoLinkWizard::MakeAdtProSettings() const
{
    return LinkWizardRoutes::MakeAdtProSettings (m_checklist, m_fields);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizard::HasAdtProPort
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkWizard::HasAdtProPort() const
{
    return LinkWizardRoutes::HasAdtProPort (m_checklist, m_fields);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizard::UseLink
//
//  A connection with the same name is the one in use, so nothing is
//  restarted.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkWizard::UseLink (const CassoLinkSettings & settings)
{
    HRESULT  hr = S_OK;



    BAIL_OUT_IF (!m_linkName.empty() && m_linkName == settings.name, S_OK);

    m_linkName = settings.name;

    hr = m_host.SetWizardLink (&settings);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizard::ClearLink
//
//  Any offer to ADTPro goes with the connection.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkWizard::ClearLink()
{
    if (m_linkName.empty())
    {
        return;
    }

    m_host.WithdrawDisk  (m_linkName);
    m_host.SetWizardLink (nullptr);

    m_linkName.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizard::SaveConnection
//
//  The connection the Apple boots into, saved or the saved one with its
//  settings reused. The last page saves it when it opens, so the Apple's
//  drives are under CassoLink while the page is read. The saved connection
//  is added before the wizard's is cleared, so a saved connection with the
//  wizard's settings takes over its session and the port stays open.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkWizard::SaveConnection()
{
    if (m_isSaved)
    {
        return;
    }

    m_isSaved = true;

    m_savedName = m_host.FindOrAddConnection (MakeSettings());
    ClearLink();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizard::TakeTour
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkWizard::TakeTour()
{
    SaveConnection();
    EndDialog (IDOK);
    m_host.StartTour();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizard::OnFinish
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkWizard::OnFinish()
{
    SaveConnection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizard::OnCancel
//
//  Nothing is saved but the checklist, which the wizard's owner saves when
//  the window closes.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkWizard::OnCancel()
{
    ClearLink();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizard::Poll
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkWizard::Poll (int64_t nowMs)
{
    LinkWizardPageBase  * page = dynamic_cast<LinkWizardPageBase *> (GetPage (GetActiveIndex()));



    if (page != nullptr)
    {
        page->Poll (nowMs);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizard::OnDialogTick
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkWizard::OnDialogTick()
{
    DxuiWizard::OnDialogTick();

    Poll ((int64_t) GetTickCount64());
}





