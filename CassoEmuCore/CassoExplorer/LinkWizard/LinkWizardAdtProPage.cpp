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

    m_startup = AddText (std::wstring(), kIndentDip);
    m_config  = AddText (std::wstring(), kIndentDip);
    m_receive = AddText (std::wstring(), kIndentDip);
    m_write   = AddText (std::wstring(), kIndentDip);
    m_timeout = AddText (std::wstring());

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
//  LinkWizardAdtProPage::GetConfigText
//
//  A serial cable sets the comms device and baud rate. An Ethernet card sets its
//  slot and the PC's address, or a generic phrase when the list is empty.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LinkWizardAdtProPage::GetConfigText (
    const LinkWizardChecklist        & checklist,
    LinkWizardMedium                   medium,
    int                                step,
    DWORD                              baud,
    const std::vector<std::wstring>  & addresses)
{
    std::wstring  text;
    std::wstring  device;
    std::wstring  address;
    int           slot = 0;



    if (medium == LinkWizardMedium::SerialCable)
    {
        device = GetCommsDevice (checklist);
        text   = std::vformat (kpszConfig, std::make_wformat_args (step, device, baud));
    }
    else if (medium == LinkWizardMedium::Uthernet2 || medium == LinkWizardMedium::Uthernet)
    {
        slot    = (medium == LinkWizardMedium::Uthernet2) ? checklist.uthernet2Slot : checklist.uthernetSlot;
        address = addresses.empty() ? std::wstring (kpszAddress) : addresses.front();
        text    = std::vformat (kpszConfigEth, std::make_wformat_args (step, slot, address));
    }

    return text;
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
//  LinkWizardAdtProPage::OnEnter
//
//  The startup key step is numbered 2 when the model has a startup menu. A
//  serial cable or an Ethernet card gets a step for ADTPro's settings. The
//  steps after a missing step are numbered one lower.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardAdtProPage::OnEnter()
{
    LinkWizardChecklist       & checklist = m_wizard.GetChecklist();
    LinkDiskChoices::Size       size      = LinkWizardRoutes::GetDiskSize (checklist, LinkWizardRoute::AdtPro);
    LinkWizardMedium            medium    = LinkWizardRoutes::GetAdtProMedium (checklist);
    std::wstring                key       = GetStartupKey (medium);
    bool                        hasMenu   = HasStartupMenu (checklist) && !key.empty();
    int                         step      = 2;
    DWORD                       baud      = m_wizard.MakeAdtProSettings().baud;
    std::vector<std::wstring>   addresses = m_wizard.GetHost().GetPcAddresses();
    std::wstring                config;
    std::wstring                hint      = GetTimeoutHint (medium);



    m_fileName = (size == LinkDiskChoices::Size::Disk35) ? kpszFile800 : kpszFile140;

    m_startup->SetVisible (hasMenu);

    if (hasMenu)
    {
        m_startup->SetText (std::vformat (kpszStartup, std::make_wformat_args (step, key)));
        step++;
    }

    config = GetConfigText (checklist, medium, step, baud, addresses);
    m_config->SetVisible (!config.empty());

    if (!config.empty())
    {
        m_config->SetText (config);
        step++;
    }

    m_receive->SetText (std::vformat (kpszReceive, std::make_wformat_args (step, m_fileName)));
    step++;

    m_write->SetText (std::vformat (kpszWrite, std::make_wformat_args (step)));

    m_timeout->SetText (hint);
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
//  line lists the choice to make and there is no Try again button.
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





