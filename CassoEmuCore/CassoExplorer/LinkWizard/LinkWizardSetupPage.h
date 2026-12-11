#pragma once

#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardPageBase.h"
#include "CassoExplorer/Model/LinkWizardChecklist.h"

class CassoLinkCommandBox;





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardSetupPage
//
//  The one-time setup: the steps Bootstrap the Apple lists for the checked
//  port and slot, or for a Wi-Fi modem the steps that set its speed and dial
//  the PC, each command in a monospace box, and Send, which sends CassoLink
//  to the Apple.
//  Next is enabled once the Apple answers; after a minute without an
//  answer, what to check is listed with Try again.
//
////////////////////////////////////////////////////////////////////////////////

class LinkWizardSetupPage : public LinkWizardPageBase
{
public:
    LinkWizardSetupPage (std::wstring title, CassoLinkWizard & wizard);

    void  OnEnter     () override;
    int   GetNextPage () const override;
    void  Poll        (int64_t nowMs) override;

    //  What the Send button does.
    void  Send ();

    //  The steps listed, each its text and its command.
    std::vector<std::pair<std::wstring, std::wstring>>  GetListedSteps () const;

    bool  IsWrongSpeedShown () const { return m_wrongSpeed->IsVisible(); }
    bool  IsSendEnabled     () const { return m_send->IsEnabled(); }

    static constexpr size_t  kMaxSteps = 6;

    static constexpr const wchar_t *  kpszHeading = L"Start CassoLink on your Apple";
    static constexpr const wchar_t *  kpszIntro   = L"Follow these steps on your Apple.";
    static constexpr const wchar_t *  kpszTooFast = L"The one-time setup works with a Wi-Fi modem at 9600. Go back, choose 9600, and set your Wi-Fi modem to it.";
    static constexpr const wchar_t *  kpszYourPc  = L"your PC's address";
    static constexpr const wchar_t *  kpszSend    = L"Bootstrap";
    static constexpr const wchar_t *  kpszNoReply = L"Your Apple didn't answer. Check the cable, the slot or port, and the command you typed.";
    static constexpr const wchar_t *  kpszRetry   = L" Turn your Apple off, confirm that there is NO DISK in the drive, then turn it back on and press Ctrl+Reset.";
    static constexpr const wchar_t *  kpszRunning = L"CassoLink is already running on your Apple. Connecting...";
    static constexpr const wchar_t *  kpszConnected = L"{0} Congratulations, your {1} is connected! {0}\n\nHit Next, and let's make a boot disk.";

    //  The model's name in the line for a connection.
    static std::wstring  GetModelName      (AppleModel model);
    static std::wstring  GetConnectedText  (AppleModel model);


private:
    DxuiLabel                           * m_intro       = nullptr;
    DxuiLabel                           * m_wrongSpeed  = nullptr;
    std::vector<DxuiLabel *>              m_texts;
    std::vector<CassoLinkCommandBox *>    m_boxes;
    DxuiButton                          * m_send        = nullptr;
    std::shared_ptr<int>                  m_alive       = std::make_shared<int> (0);
    bool                                  m_isOpen      = false;   // the wizard's connection opened
    bool                                  m_waiting     = false;
    bool                                  m_powerStep   = false;   // the steps start with the power cycle
    bool                                  m_isBusyShown = false;   // the status is the connection's open failure
    int64_t                               m_startMs     = -1;      // set on the first poll after Send
    std::shared_ptr<std::wstring>         m_error;                 // the bootstrap's failure, once it ends
};
