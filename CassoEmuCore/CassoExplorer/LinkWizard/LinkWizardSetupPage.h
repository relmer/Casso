#pragma once

#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardPageBase.h"

class CassoLinkCommandBox;





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardSetupPage
//
//  The one-time setup: the steps Bootstrap the Apple lists for the checked
//  port and slot, each command in a monospace box, a first step that dials
//  the PC for a Wi-Fi modem, and Send, which sends CassoLink to the Apple.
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

    static constexpr size_t  kMaxSteps = 5;

    static constexpr const wchar_t *  kpszHeading = L"Start CassoLink on your Apple";
    static constexpr const wchar_t *  kpszIntro   = L"Follow these steps on your Apple, then choose Send.";
    static constexpr const wchar_t *  kpszDial    = L"Dial your PC from your Apple through the Wi-Fi modem:";
    static constexpr const wchar_t *  kpszDialCmd = L"ATDT {}:{}";
    static constexpr const wchar_t *  kpszYourPc  = L"your PC's address";
    static constexpr const wchar_t *  kpszSend    = L"Send";
    static constexpr const wchar_t *  kpszNoReply = L"Your Apple didn't answer. Check the cable, the slot or port, and the command you typed.";


private:
    DxuiLabel                            * m_intro   = nullptr;
    std::vector<DxuiLabel *>               m_texts;
    std::vector<CassoLinkCommandBox *>     m_boxes;
    DxuiButton                           * m_send    = nullptr;
    std::shared_ptr<int>                   m_alive   = std::make_shared<int> (0);
    bool                                   m_isOpen  = false;     // the wizard's connection opened
    bool                                   m_waiting = false;
    int64_t                                m_startMs = -1;        // set on the first poll after Send
    std::shared_ptr<std::wstring>          m_error;               // the bootstrap's failure, once it ends
};
