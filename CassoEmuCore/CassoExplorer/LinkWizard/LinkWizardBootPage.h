#pragma once

#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardPageBase.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardBootPage
//
//  The steps to boot the CassoLink disk, on the connection CassoLink uses
//  after boot. Next is enabled once the Apple answers; after a minute
//  without an answer, what to check is listed with Try again.
//
////////////////////////////////////////////////////////////////////////////////

class LinkWizardBootPage : public LinkWizardPageBase
{
public:
    LinkWizardBootPage (std::wstring title, CassoLinkWizard & wizard);

    void  OnEnterPage () override;
    int   GetNextPage () const override;
    void  Poll        (int64_t nowMs) override;

    //  What the Try again button does.
    void  TryAgain ();

    static constexpr const wchar_t *  kpszHeading = L"Boot the CassoLink disk";
    static constexpr const wchar_t *  kpszDevice  = L"1. Choose the CassoLink disk image on your floppy emulator or storage card.";
    static constexpr const wchar_t *  kpszDisk    = L"1. Put the CassoLink disk in the computer's Drive 1.";
    static constexpr const wchar_t *  kpszRestart = L"2. Restart the computer so it boots the disk.";
    static constexpr const wchar_t *  kpszWait    = L"3. Wait here. Next is enabled when the computer answers.";
    static constexpr const wchar_t *  kpszNoReply = L"The computer didn't answer. Check the cable, the slot or port, and that the CassoLink disk booted.";


private:
    void  Wait ();

    DxuiLabel   * m_first       = nullptr;
    DxuiButton  * m_tryAgain    = nullptr;
    bool          m_isOpen      = false;
    bool          m_waiting     = false;
    bool          m_isOldReply  = false;   // the Apple replies from before its restart
    bool          m_isBusyShown = false;   // the status is the connection's open failure
    int64_t       m_startMs     = -1;      // set on the first poll of a wait
};
