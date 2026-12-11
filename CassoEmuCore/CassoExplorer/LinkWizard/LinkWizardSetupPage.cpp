#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardSetupPage.h"
#include "CassoExplorer/CassoLinkBootstrapDialog.h"
#include "CassoExplorer/CassoLinkWizard.h"
#include "CassoExplorer/ILinkWizardHost.h"
#include "Core/TextEncoding.h"
#include "Core/UnicodeSymbols.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardSetupPage::LinkWizardSetupPage
//
////////////////////////////////////////////////////////////////////////////////

LinkWizardSetupPage::LinkWizardSetupPage (std::wstring title, CassoLinkWizard & wizard)
    : LinkWizardPageBase (std::move (title), wizard)
{
    AddHeading (kpszHeading);

    m_intro      = AddText (kpszIntro);
    m_wrongSpeed = AddText (kpszTooFast);
    m_wrongSpeed->SetTextRole (DxuiTextRole::Error);

    for (size_t i = 0; i < kMaxSteps; i++)
    {
        CassoLinkCommandBox  * box = nullptr;
        Row                    row;



        m_texts.push_back (AddText (std::wstring()));

        box = CreateChild<CassoLinkCommandBox>();

        row.control   = box;
        row.indentDip = kIndentDip;
        row.measure   = [box] (int widthPx, const DxuiDpiScaler & scaler) { return box->MeasureHeightPx (widthPx, scaler); };
        AddRow (row);

        m_boxes.push_back (box);
    }

    m_send = AddButton (kpszSend, [this]() { Send(); });
    AddStatusLine();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardSetupPage::OnEnter
//
//  Opens the wizard's connection and lists the steps for it. A Wi-Fi modem
//  dials the PC at its first address. A Wi-Fi modem at any speed but 9600
//  lists no steps, the speed to choose is shown, and Send is disabled.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardSetupPage::OnEnter()
{
    HRESULT                                hr        = S_OK;
    LinkWizardChecklist                  & checklist = m_wizard.GetChecklist();
    ILinkWizardHost                      & host      = m_wizard.GetHost();
    CassoLinkSettings                      settings  = m_wizard.MakeSettings();
    LinkBootstrapChoices                   choices   = LinkWizardRoutes::MakeBootstrapChoices (checklist);
    bool                                   isModem   = LinkWizardRoutes::GetMedium (checklist) == LinkWizardMedium::WifiModem;
    std::vector<LinkBootstrapSteps::Step>  steps;
    std::vector<std::wstring>              addresses;
    std::wstring                           address   = kpszYourPc;
    bool                                   tooFast   = false;



    hr = m_wizard.UseLink (settings);
    m_isOpen = SUCCEEDED (hr);

    if (isModem)
    {
        addresses = host.GetPcAddresses();
        address   = addresses.empty() ? address : addresses.front();
        steps     = LinkBootstrapSteps::BuildForModem (choices, settings.baud, address, CassoLinkSettings::kModemPort);
    }
    else
    {
        steps = host.GetBootstrapSteps (m_wizard.GetLinkName(), choices);
    }

    tooFast     = isModem && steps.empty();
    m_powerStep =!steps.empty() && steps.front().text == LinkBootstrapSteps::kpszPowerOff;

    m_wrongSpeed->SetVisible (tooFast);
    m_send->SetEnabled       (!tooFast);

    for (size_t i = 0; i < kMaxSteps; i++)
    {
        bool  hasStep    = i < steps.size();
        bool  hasCommand = hasStep && !steps[i].command.empty();



        m_texts[i]->SetVisible (hasStep);
        m_texts[i]->SetText    (hasStep ? std::format (L"{}. {}", i + 1, steps[i].text) : std::wstring());
        m_boxes[i]->SetVisible (hasCommand);
        m_boxes[i]->SetCommand (hasCommand ? steps[i].command : std::wstring());
    }

    SetNextEnabled (m_wizard.GetProgress().isSent);

    if (!m_isOpen)
    {
        SetStatus (DxuiProgressBar::State::Failed, kpszFailed + std::wstring (kpszPortBusy));
        m_send->SetLabel (kpszTryAgain);
    }

    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardSetupPage::GetListedSteps
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::pair<std::wstring, std::wstring>> LinkWizardSetupPage::GetListedSteps() const
{
    std::vector<std::pair<std::wstring, std::wstring>>  steps;



    for (size_t i = 0; i < kMaxSteps; i++)
    {
        if (m_texts[i]->IsVisible())
        {
            steps.emplace_back (m_texts[i]->GetText(), m_boxes[i]->IsVisible() ? m_boxes[i]->GetCommand() : std::wstring());
        }
    }

    return steps;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardSetupPage::GetNextPage
//
////////////////////////////////////////////////////////////////////////////////

int LinkWizardSetupPage::GetNextPage() const
{
    return m_wizard.GetPageAfter (LinkWizardPage::Setup);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardSetupPage::Send
//
//  Opens the connection again if it failed to open, then sends CassoLink.
//  The completion can run after the page is destroyed, so the result is
//  recorded only while the page exists.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardSetupPage::Send()
{
    HRESULT                        hr    = S_OK;
    std::weak_ptr<int>             alive = m_alive;
    std::shared_ptr<std::wstring>  error = std::make_shared<std::wstring>();
    bool                           isSet = false;



    m_error.reset();

    if (!m_isOpen)
    {
        m_wizard.ClearLink();

        hr = m_wizard.UseLink (m_wizard.MakeSettings());
        CHR (hr);

        m_isOpen = true;
    }

    hr = m_wizard.GetHost().StartBootstrap (m_wizard.GetLinkName(), LinkWizardRoutes::MakeBootstrapChoices (m_wizard.GetChecklist()),
                                            [this, alive, error, isSet] (const std::wstring & text) mutable
                                            {
                                                if (!alive.expired() && !isSet)
                                                {
                                                    *error  = text;
                                                    m_error = error;
                                                    isSet   = true;
                                                }
                                            });
    CHR (hr);

    m_waiting = true;
    m_startMs = -1;
    m_send->SetLabel (kpszSend);
    SetStatus (DxuiProgressBar::State::Indeterminate, kpszWaiting);

Error:
    if (FAILED (hr))
    {
        SetStatus (DxuiProgressBar::State::Failed, kpszFailed + std::wstring (kpszPortBusy));
        m_send->SetLabel (kpszTryAgain);
    }

    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardSetupPage::GetModelName
//
//  In AppleModel's order.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LinkWizardSetupPage::GetModelName (AppleModel model)
{
    size_t                            index      = (size_t) model;
    static constexpr const wchar_t *  s_kNames[] =
    {
        L"Apple II",
        L"Apple //e",
        L"Apple //c",
        L"Apple //c Plus",
        L"Apple IIgs",
        L"Apple ///",
    };



    return (index < std::size (s_kNames)) ? s_kNames[index] : L"Apple";
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardSetupPage::GetConnectedText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LinkWizardSetupPage::GetConnectedText (AppleModel model)
{
    std::wstring  popper = s_kpszPartyPopper;
    std::wstring  name   = GetModelName (model);



    return std::vformat (kpszConnected, std::make_wformat_args (popper, name));
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardSetupPage::Poll
//
//  Done once the Apple answers. A failed bootstrap, or a minute with no
//  answer, lists what to check, and Send becomes Try again.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardSetupPage::Poll (int64_t nowMs)
{
    bool          replying = m_isOpen && m_wizard.GetHost().IsConnectionReplying (m_wizard.GetLinkName());
    bool          loading  = m_isOpen && m_wizard.GetHost().IsConnectionLoading (m_wizard.GetLinkName());
    bool          failed   = m_error != nullptr && !m_error->empty();
    std::wstring  busy     = m_isOpen ? TextEncoding::NarrowToWide (m_wizard.GetHost().GetOfferProgress (m_wizard.GetLinkName()).openFailure) : std::wstring();
    bool          late     = false;



    //  An Apple with CassoLink running from an earlier bootstrap answers on
    //  the wizard's connection with nothing typed, after the connection
    //  sends its program.
    if (!m_waiting && replying && !m_wizard.GetProgress().isSent)
    {
        m_wizard.GetProgress().isSent = true;
        SetStatus (DxuiProgressBar::State::Done, GetConnectedText (m_wizard.GetChecklist().model), 1.0f);
        SetNextEnabled (true);
    }
    else if (!m_waiting && loading && !m_wizard.GetProgress().isSent)
    {
        SetStatus (DxuiProgressBar::State::Indeterminate, kpszRunning);
    }
    else if (!m_waiting && !busy.empty())
    {
        //  The connection opens its port again by itself, so the text is
        //  cleared once the open succeeds.
        m_isBusyShown = true;
        SetStatus (DxuiProgressBar::State::Failed, kpszFailed + busy);
    }
    else if (!m_waiting && m_isBusyShown)
    {
        m_isBusyShown = false;
        SetStatus (DxuiProgressBar::State::Idle, L"");
    }

    if (!m_waiting)
    {
        return;
    }

    if (m_startMs < 0)
    {
        m_startMs = nowMs;
    }

    late = nowMs - m_startMs >= CassoLinkWizard::kAnswerTimeoutMs;

    if (replying)
    {
        m_waiting = false;
        m_wizard.GetProgress().isSent = true;
        SetStatus (DxuiProgressBar::State::Done, GetConnectedText (m_wizard.GetChecklist().model), 1.0f);
        SetNextEnabled (true);
    }
    else if (failed || late)
    {
        m_waiting = false;
        SetStatus (DxuiProgressBar::State::Failed, kpszFailed + (failed ? *m_error : std::wstring (kpszNoReply)) + ((m_powerStep && busy.empty()) ? kpszRetry : L""));
        m_send->SetLabel (kpszTryAgain);
        Relayout();
    }
}





