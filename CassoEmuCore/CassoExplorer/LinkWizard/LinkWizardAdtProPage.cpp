#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardAdtProPage.h"
#include "CassoExplorer/CassoLinkWizard.h"
#include "CassoExplorer/ILinkWizardHost.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage::LinkWizardAdtProPage
//
////////////////////////////////////////////////////////////////////////////////

LinkWizardAdtProPage::LinkWizardAdtProPage (std::wstring title, CassoLinkWizard & wizard)
    : LinkWizardPageBase (std::move (title), wizard)
{
    AddHeading (kpszHeading);
    AddText    (kpszIntro);
    AddText    (kpszStep1, kIndentDip);

    m_config  = AddText (std::wstring(), kIndentDip);
    m_receive = AddText (std::wstring(), kIndentDip);
    m_write   = AddText (std::wstring(), kIndentDip);

    AddStatusLine();

    m_tryAgain = AddButton (kpszTryAgain, [this]() { Offer(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage::GetCommsDevice
//
//  The //c and //c Plus connect on the port the checklist selects, which
//  ADTPro lists as the slot with the same number.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LinkWizardAdtProPage::GetCommsDevice (const LinkWizardChecklist & checklist)
{
    std::wstring  device;



    if (checklist.model == AppleModel::AppleIIc || checklist.model == AppleModel::AppleIIcPlus)
    {
        device = (checklist.iicPort == LinkWizardChecklist::kMinIIcPort) ? kpszIIcPort1 : kpszIIcPort2;
    }
    else if (checklist.model == AppleModel::AppleIIgs)
    {
        device = kpszIIgs;
    }
    else
    {
        device = std::vformat (kpszSsc, std::make_wformat_args (checklist.sscSlot));
    }

    return device;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage::OnEnter
//
//  A serial cable gets a step for ADTPro's serial settings. The other
//  connections have none, so the steps after it are numbered one lower.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardAdtProPage::OnEnter()
{
    LinkWizardChecklist  & checklist = m_wizard.GetChecklist();
    LinkDiskChoices::Size  size      = LinkWizardRoutes::GetDiskSize (checklist, LinkWizardRoute::AdtPro);
    bool                   isSerial  = LinkWizardRoutes::GetAdtProMedium (checklist) == LinkWizardMedium::SerialCable;
    int                    step      = 2;
    std::wstring           device    = GetCommsDevice (checklist);
    DWORD                  baud      = m_wizard.MakeAdtProSettings().baud;



    m_fileName = (size == LinkDiskChoices::Size::Disk35) ? kpszFile800 : kpszFile140;

    m_config->SetVisible (isSerial);

    if (isSerial)
    {
        m_config->SetText (std::vformat (kpszConfig, std::make_wformat_args (step, device, baud)));
        step++;
    }

    m_receive->SetText (std::vformat (kpszReceive, std::make_wformat_args (step, m_fileName)));
    step++;

    m_write->SetText (std::vformat (kpszWrite, std::make_wformat_args (step)));

    Offer();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage::Offer
//
//  The disk is made for the connection the Apple boots into, and offered on
//  the one ADTPro's client uses.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardAdtProPage::Offer()
{
    HRESULT                hr        = S_OK;
    LinkWizardChecklist  & checklist = m_wizard.GetChecklist();
    ILinkWizardHost      & host      = m_wizard.GetHost();
    LinkDiskChoices::Size  size      = LinkWizardRoutes::GetDiskSize (checklist, LinkWizardRoute::AdtPro);
    LinkDiskChoices::Kind  kind      = LinkWizardRoutes::GetDiskKind (checklist);
    std::wstring           lower     = m_fileName;
    std::vector<Byte>      bytes;
    std::wstring           error;
    bool                   isMade    = false;



    m_isDone = false;
    m_tryAgain->SetVisible (false);
    SetNextEnabled (false);

    std::transform (lower.begin(), lower.end(), lower.begin(), [] (wchar_t c) { return (wchar_t) towlower (c); });

    hr = m_wizard.UseLink (m_wizard.MakeAdtProSettings());
    CHRF (hr, error = kpszPortBusy);

    error = host.MakeDiskImage (size, kind, m_wizard.MakeSettings(), checklist.sosDiskPath, lower, bytes);
    isMade = error.empty();
    CBR (isMade);

    hr = host.OfferDisk (m_wizard.GetLinkName(), TextEncoding::WideToNarrow (m_fileName), std::move (bytes));
    CHRF (hr, error = kpszPortBusy);

    SetStatus (DxuiProgressBar::State::Indeterminate, kpszWaiting);

Error:
    if (FAILED (hr))
    {
        SetStatus (DxuiProgressBar::State::Failed, kpszFailed + error);
        m_tryAgain->SetVisible (true);
    }

    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage::Poll
//
//  The bar follows the blocks ADTPro has read; Next is enabled after the
//  last.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardAdtProPage::Poll (int64_t nowMs)
{
    LinkOfferProgress  progress = m_wizard.GetHost().GetOfferProgress (m_wizard.GetLinkName());
    bool               isDone   = progress.isDone || (progress.totalBlocks > 0 && progress.blocksSent >= progress.totalBlocks);



    UNREFERENCED_PARAMETER (nowMs);

    if (m_isDone || progress.totalBlocks <= 0)
    {
        return;
    }

    if (isDone)
    {
        m_isDone = true;
        SetStatus (DxuiProgressBar::State::Done, kpszDone, 1.0f);
        SetNextEnabled (true);
        return;
    }

    SetStatus (DxuiProgressBar::State::Running, std::wstring(), (float) progress.blocksSent / (float) progress.totalBlocks);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage::OnNext
//
//  The offer ends, and the wizard's connection becomes the one CassoLink
//  uses after boot, which differs for an Uthernet II.
//
////////////////////////////////////////////////////////////////////////////////

bool LinkWizardAdtProPage::OnNext()
{
    HRESULT  hr = S_OK;



    m_wizard.GetHost().WithdrawDisk (m_wizard.GetLinkName());

    hr = m_wizard.UseLink (m_wizard.MakeSettings());
    IGNORE_RETURN_VALUE (hr, S_OK);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage::OnBack
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardAdtProPage::OnBack()
{
    m_wizard.GetHost().WithdrawDisk (m_wizard.GetLinkName());
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage::GetNextPage
//
////////////////////////////////////////////////////////////////////////////////

int LinkWizardAdtProPage::GetNextPage() const
{
    return m_wizard.GetPageAfter (LinkWizardPage::AdtPro);
}





