#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardBootPage.h"
#include "CassoExplorer/CassoLinkWizard.h"
#include "CassoExplorer/ILinkWizardHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardBootPage::LinkWizardBootPage
//
////////////////////////////////////////////////////////////////////////////////

LinkWizardBootPage::LinkWizardBootPage (std::wstring title, CassoLinkWizard & wizard)
    : LinkWizardPageBase (std::move (title), wizard)
{
    AddHeading (kpszHeading);

    m_first = AddText (std::wstring(), kIndentDip);

    AddText (kpszRestart, kIndentDip);
    AddText (kpszWait,    kIndentDip);
    AddStatusLine();

    m_tryAgain = AddButton (kpszTryAgain, [this]() { TryAgain(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardBootPage::OnEnter
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardBootPage::OnEnter()
{
    bool  answered = m_wizard.GetProgress().isAnswered;



    m_first->SetText ((m_wizard.GetRoute() == LinkWizardRoute::SaveToDevice) ? kpszDevice : kpszDisk);
    SetNextEnabled (answered);

    if (answered)
    {
        SetStatus (DxuiProgressBar::State::Done, kpszDone, 1.0f);
        m_tryAgain->SetVisible (false);
        Relayout();
    }
    else
    {
        Wait();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardBootPage::GetNextPage
//
////////////////////////////////////////////////////////////////////////////////

int LinkWizardBootPage::GetNextPage() const
{
    return m_wizard.GetPageAfter (LinkWizardPage::Boot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardBootPage::Wait
//
//  Opens the connection CassoLink uses after boot, and starts the wait for
//  the Apple.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardBootPage::Wait()
{
    HRESULT  hr = m_wizard.UseLink (m_wizard.MakeSettings());



    m_isOpen  = SUCCEEDED (hr);
    m_waiting = m_isOpen;
    m_startMs = -1;

    m_tryAgain->SetVisible (!m_isOpen);

    if (m_isOpen)
    {
        SetStatus (DxuiProgressBar::State::Indeterminate, kpszWaiting);
    }
    else
    {
        SetStatus (DxuiProgressBar::State::Failed, kpszFailed + std::wstring (kpszPortBusy));
    }

    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardBootPage::TryAgain
//
//  A connection that failed to open is opened again from the start.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardBootPage::TryAgain()
{
    if (!m_isOpen)
    {
        m_wizard.ClearLink();
    }

    Wait();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardBootPage::Poll
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardBootPage::Poll (int64_t nowMs)
{
    bool  replying = false;



    if (!m_waiting)
    {
        return;
    }

    if (m_startMs < 0)
    {
        m_startMs = nowMs;
    }

    replying = m_wizard.GetHost().IsConnectionReplying (m_wizard.GetLinkName());

    if (replying)
    {
        m_waiting = false;
        m_wizard.GetProgress().isAnswered = true;
        SetStatus (DxuiProgressBar::State::Done, kpszDone, 1.0f);
        SetNextEnabled (true);
    }
    else if (nowMs - m_startMs >= CassoLinkWizard::kAnswerTimeoutMs)
    {
        m_waiting = false;
        SetStatus (DxuiProgressBar::State::Failed, kpszFailed + std::wstring (kpszNoReply));
        m_tryAgain->SetVisible (true);
        Relayout();
    }
}





