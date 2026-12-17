#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardBootPage.h"
#include "CassoExplorer/CassoLinkWizard.h"
#include "CassoExplorer/ILinkWizardHost.h"
#include "Core/TextEncoding.h"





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
//  LinkWizardBootPage::OnEnterPage
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardBootPage::OnEnterPage()
{
    bool  answered = m_wizard.GetProgress().isAnswered;



    m_first->SetText (Named ((m_wizard.GetRoute() == LinkWizardRoute::SaveToDevice) ? kpszDevice : kpszDisk));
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



    //  After the one-time setup the Apple is replying already, from the
    //  program that was typed in. Its reply counts once it has stopped and
    //  started again, which is the restart from the disk.
    m_isOldReply = SUCCEEDED (hr) && m_wizard.GetHost().IsConnectionReplying (m_wizard.GetLinkName());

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
    bool          replying = false;
    std::wstring  busy;



    if (!m_waiting)
    {
        return;
    }

    if (m_startMs < 0)
    {
        m_startMs = nowMs;
    }

    replying = m_wizard.GetHost().IsConnectionReplying (m_wizard.GetLinkName());
    busy     = TextEncoding::NarrowToWide (m_wizard.GetHost().GetOfferProgress (m_wizard.GetLinkName()).openFailure);

    //  The connection opens its port again by itself. The wait for the
    //  Apple starts once the open succeeds.
    if (!replying && !busy.empty())
    {
        m_isBusyShown = true;
        m_startMs     = nowMs;
        SetStatus (DxuiProgressBar::State::Failed, kpszFailed + busy);
        return;
    }

    if (m_isBusyShown)
    {
        m_isBusyShown = false;
        SetStatus (DxuiProgressBar::State::Indeterminate, kpszWaiting);
    }

    //  The wait for the Apple is counted from its restart.
    if (m_isOldReply)
    {
        m_isOldReply = replying;
        m_startMs    = nowMs;
        return;
    }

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





