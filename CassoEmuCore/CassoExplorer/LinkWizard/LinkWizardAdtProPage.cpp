#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardAdtProPage.h"
#include "CassoExplorer/CassoLinkWizard.h"
#include "CassoExplorer/ILinkWizardHost.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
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

    for (size_t i = 0; i < kMaxSteps; i++)
    {
        m_steps.push_back (AddText (std::wstring(), kIndentDip));
    }

    m_timeout  = AddText (std::wstring());
    m_observed = AddText (std::wstring());
    m_dsrHint  = AddText (std::wstring());

    m_dsrHint->SetVisible (false);

    AddStatusLine();

    m_tryAgain = AddButton (kpszTryAgain, [this]() { Offer(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage::GetCommsDevice
//
//  The //c and //c Plus connect on the port the checklist selects, which
//  ADTPro lists as the slot with the same number. The IIgs and the Apple ///
//  each have a separate entry for the built-in port.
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
    else if (checklist.model == AppleModel::Apple3)
    {
        device = kpszApple3;
    }
    else
    {
        device = std::vformat (kpszSsc, std::make_wformat_args (checklist.sscSlot));
    }

    return device;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage::GetStartupKey
//
//  ADTPro's startup menu lists (S)ERIAL, (A)UDIO and (E)THERNET. An Uthernet
//  and an Uthernet II both use Ethernet.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LinkWizardAdtProPage::GetStartupKey (LinkWizardMedium medium)
{
    std::wstring  key;



    switch (medium)
    {
        case LinkWizardMedium::SerialCable:
            key = kpszKeySerial;
            break;

        case LinkWizardMedium::AudioCable:
            key = kpszKeyAudio;
            break;

        case LinkWizardMedium::Uthernet2:
        case LinkWizardMedium::Uthernet:
            key = kpszKeyEthernet;
            break;

        default:
            break;
    }

    return key;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage::HasStartupMenu
//
//  The Apple /// client is a SOS program with no startup menu, so the page
//  has no startup key step for it.
//
////////////////////////////////////////////////////////////////////////////////

bool LinkWizardAdtProPage::HasStartupMenu (const LinkWizardChecklist & checklist)
{
    return checklist.model != AppleModel::Apple3;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage::AddStep
//
//  The step's number is one more than the count of steps before it.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardAdtProPage::AddStep (std::vector<std::wstring> & ioSteps, const wchar_t * format, const std::wstring & value)
{
    int  number = (int) ioSteps.size() + 1;



    ioSteps.push_back (std::vformat (format, std::make_wformat_args (number, value)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage::GetSteps
//
//  A serial cable sets the comms device and baud rate in Configure. An
//  Ethernet card sets its slot and the PC's address, or a generic phrase
//  when the list is empty. An audio cable has nothing to configure. The
//  Apple /// has no startup menu.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> LinkWizardAdtProPage::GetSteps (
    const LinkWizardChecklist        & checklist,
    LinkWizardMedium                   medium,
    DWORD                              baud,
    const std::vector<std::wstring>  & addresses,
    const std::wstring               & fileName)
{
    std::vector<std::wstring>  steps;
    std::wstring               key        = GetStartupKey (medium);
    bool                       hasMenu    = HasStartupMenu (checklist) && !key.empty();
    bool                       isSerial   = medium == LinkWizardMedium::SerialCable;
    bool                       isEthernet = medium == LinkWizardMedium::Uthernet2 || medium == LinkWizardMedium::Uthernet;
    int                        slot       = (medium == LinkWizardMedium::Uthernet2) ? checklist.uthernet2Slot : checklist.uthernetSlot;



    AddStep (steps, kpszBoot);

    if (hasMenu)
    {
        AddStep (steps, kpszStartup, key);
    }

    if (isSerial || isEthernet)
    {
        AddStep (steps, kpszConfigure);
    }

    if (isSerial)
    {
        AddStep (steps, kpszCommsDevice, GetCommsDevice (checklist));
        AddStep (steps, kpszBaudRate,    std::to_wstring (baud));
    }

    if (isEthernet)
    {
        AddStep (steps, kpszEthernetSlot,  std::to_wstring (slot));
        AddStep (steps, kpszServerAddress, addresses.empty() ? std::wstring (kpszAddress) : addresses.front());
        AddStep (steps, kpszDownArrow);
    }

    if (isSerial || isEthernet)
    {
        AddStep (steps, kpszBackToMenu);
    }

    AddStep (steps, kpszReceive);
    AddStep (steps, kpszFileName, fileName);
    AddStep (steps, kpszWrite);

    return steps;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage::GetTimeoutHint
//
//  The check to make after a HOST TIMEOUT message. An audio cable has no
//  settings to check.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LinkWizardAdtProPage::GetTimeoutHint (LinkWizardMedium medium)
{
    std::wstring  hint;



    if (medium == LinkWizardMedium::SerialCable)
    {
        hint = kpszTimeoutSerial;
    }
    else if (medium == LinkWizardMedium::Uthernet2 || medium == LinkWizardMedium::Uthernet)
    {
        hint = kpszTimeoutEthernet;
    }

    return hint;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage::DescribeObserved
//
//  A datagram on Ethernet is ADTPro's or is dropped, and no setting on the
//  Apple turns one into the other, so Ethernet has no line for bytes that
//  aren't ADTPro's.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LinkWizardAdtProPage::DescribeObserved (LinkWizardMedium medium, const LinkOfferProgress & progress, const std::wstring & fileName)
{
    std::wstring  text = kpszNothingYet;



    if (!progress.openFailure.empty())
    {
        text = TextEncoding::NarrowToWide (progress.openFailure);
    }
    else if (progress.requestsReceived > 0)
    {
        text = std::vformat (kpszAsked, std::make_wformat_args (fileName));
    }
    else if (progress.bytesReceived > 0 && medium == LinkWizardMedium::SerialCable)
    {
        text = kpszNotAdtProSerial;
    }
    else if (progress.bytesReceived > 0 && medium == LinkWizardMedium::AudioCable)
    {
        text = kpszNotAdtProAudio;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage::GetDsrHint
//
//  ADTPro sends only when the 6551's DSR input reads ready, which it never
//  does on an Apple //c's port 1. The hint is for a serial cable on a //c
//  while nothing has arrived.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LinkWizardAdtProPage::GetDsrHint (const LinkWizardChecklist & checklist, LinkWizardMedium medium, const LinkOfferProgress & progress)
{
    std::wstring  hint;
    bool          isIIcSerial = checklist.model == AppleModel::AppleIIc && medium == LinkWizardMedium::SerialCable;
    bool          hasNothing  = progress.openFailure.empty() && progress.requestsReceived == 0 && progress.bytesReceived == 0;



    if (isIIcSerial && hasNothing)
    {
        hint = kpszDsrHint;
    }

    return hint;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage::OnEnterPage
//
//  One label per step; the labels past the last step are hidden.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardAdtProPage::OnEnterPage()
{
    LinkWizardChecklist        & checklist = m_wizard.GetChecklist();
    LinkDiskChoices::Size        size      = LinkWizardRoutes::GetDiskSize (checklist, LinkWizardRoute::AdtPro);
    DWORD                        baud      = m_wizard.MakeAdtProSettings().baud;
    std::vector<std::wstring>    addresses = m_wizard.GetHost().GetPcAddresses();
    std::vector<std::wstring>    steps;
    std::wstring                 hint;



    m_medium   = LinkWizardRoutes::GetAdtProMedium (checklist);
    m_fileName = (size == LinkDiskChoices::Size::Disk35) ? kpszFile800 : kpszFile140;
    steps      = GetSteps (checklist, m_medium, baud, addresses, m_fileName);
    hint       = GetTimeoutHint (m_medium);

    for (size_t i = 0; i < kMaxSteps; i++)
    {
        m_steps[i]->SetVisible (i < steps.size());
        m_steps[i]->SetText    (Named ((i < steps.size()) ? steps[i] : std::wstring()));
    }

    m_timeout->SetText    (Named (hint));
    m_timeout->SetVisible (!hint.empty());

    Offer();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage::Offer
//
//  The disk is made for the connection the Apple boots into, and offered on
//  the one ADTPro's client uses. A serial cable with no COM port chosen is
//  not opened, because ADTPro's client is never found on Any; the status
//  line lists the choice to make and there is no Try again button. The line
//  about what has arrived is visible only while the disk is offered.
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
    bool                   hasPort   = true;



    m_isDone = false;
    m_tryAgain->SetVisible (false);
    m_observed->SetVisible (false);
    m_dsrHint->SetVisible  (false);
    SetNextEnabled (false);

    hasPort = m_wizard.HasAdtProPort();
    CBRF (hasPort, error = kpszChoosePort);

    std::transform (lower.begin(), lower.end(), lower.begin(), [] (wchar_t c) { return (wchar_t) towlower (c); });

    hr = m_wizard.UseLink (m_wizard.MakeAdtProSettings());
    CHRF (hr, error = kpszPortBusy);

    error = host.MakeDiskImage (size, kind, m_wizard.MakeSettings(), checklist.sosDiskPath, lower, bytes);
    isMade = error.empty();
    CBR (isMade);

    hr = host.OfferDisk (m_wizard.GetLinkName(), TextEncoding::WideToNarrow (m_fileName), std::move (bytes));
    CHRF (hr, error = kpszPortBusy);

    SetStatus (DxuiProgressBar::State::Indeterminate, kpszWaiting);

    m_observed->SetVisible (true);
    ShowObserved (host.GetOfferProgress (m_wizard.GetLinkName()));

Error:
    if (FAILED (hr))
    {
        SetStatus (DxuiProgressBar::State::Failed, hasPort ? kpszFailed + error : error);
        m_tryAgain->SetVisible (hasPort);
    }

    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage::ShowObserved
//
//  The DSR hint under the line is visible while its text is not empty. The
//  page is laid out again only when the line's text or the hint changes.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardAdtProPage::ShowObserved (const LinkOfferProgress & progress)
{
    std::wstring  text        = DescribeObserved (m_medium, progress, m_fileName);
    std::wstring  hint        = GetDsrHint (m_wizard.GetChecklist(), m_medium, progress);
    bool          showHint    = !hint.empty();
    bool          textChanged = false;
    bool          hintChanged = false;



    if (!m_observed->IsVisible())
    {
        return;
    }

    textChanged = text != m_observed->GetText();
    hintChanged = showHint != m_dsrHint->IsVisible() || hint != m_dsrHint->GetText();

    if (!textChanged && !hintChanged)
    {
        return;
    }

    m_observed->SetText     (Named (text));
    m_observed->SetTextRole (progress.openFailure.empty() ? DxuiTextRole::Body : DxuiTextRole::Error);
    m_dsrHint->SetText      (Named (hint));
    m_dsrHint->SetVisible   (showHint);
    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage::Poll
//
//  The line about what has arrived follows the connection. The bar follows
//  the blocks ADTPro has read; Next is enabled once ADTPro acknowledges the
//  last.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardAdtProPage::Poll (int64_t nowMs)
{
    LinkOfferProgress  progress = m_wizard.GetHost().GetOfferProgress (m_wizard.GetLinkName());
    bool               isDone   = progress.isDone;



    UNREFERENCED_PARAMETER (nowMs);

    if (m_isDone)
    {
        return;
    }

    ShowObserved (progress);

    if (progress.totalBlocks <= 0)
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
//  LinkWizardAdtProPage::GetStepText
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> LinkWizardAdtProPage::GetStepText() const
{
    std::vector<std::wstring>  lines;



    for (const DxuiLabel * label : m_steps)
    {
        if (label->IsVisible())
        {
            lines.push_back (label->GetText());
        }
    }

    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage::GetObservedText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LinkWizardAdtProPage::GetObservedText() const
{
    return m_observed->IsVisible() ? m_observed->GetText() : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage::GetDsrHintText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LinkWizardAdtProPage::GetDsrHintText() const
{
    return m_dsrHint->IsVisible() ? m_dsrHint->GetText() : std::wstring();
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





