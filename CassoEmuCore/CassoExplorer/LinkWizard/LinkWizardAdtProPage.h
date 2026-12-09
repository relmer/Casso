#pragma once

#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardPageBase.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage
//
//  The CassoLink disk offered to ADTPro's client on the wizard's connection,
//  first in the list ADTPro shows, with the steps in ADTPro and a bar as
//  ADTPro receives it. Next is enabled once the whole disk is sent. Leaving
//  the page withdraws the offer; going on switches an Uthernet II to the
//  connection CassoLink uses after boot.
//
////////////////////////////////////////////////////////////////////////////////

class LinkWizardAdtProPage : public LinkWizardPageBase
{
public:
    LinkWizardAdtProPage (std::wstring title, CassoLinkWizard & wizard);

    void  OnEnter     () override;
    bool  OnNext      () override;
    void  OnBack      () override;
    int   GetNextPage () const override;
    void  Poll        (int64_t nowMs) override;

    //  The file name ADTPro lists.
    const std::wstring  & GetFileName () const { return m_fileName; }

    static constexpr const wchar_t *  kpszHeading = L"Send the CassoLink disk with ADTPro";
    static constexpr const wchar_t *  kpszIntro   = L"Follow these steps on your Apple. The next page opens once ADTPro has the whole disk.";
    static constexpr const wchar_t *  kpszStep1   = L"1. Boot your ADTPro disk on your Apple.";
    static constexpr const wchar_t *  kpszStep2   = L"2. Choose Receive.";
    static constexpr const wchar_t *  kpszStep3   = L"3. Pick {} at the top of the list.";
    static constexpr const wchar_t *  kpszStep4   = L"4. Write it to a blank disk.";
    static constexpr const wchar_t *  kpszFile140 = L"CASSOLINK.DSK";
    static constexpr const wchar_t *  kpszFile800 = L"CASSOLINK.PO";


private:
    void  Offer ();

    DxuiLabel     * m_pick     = nullptr;
    DxuiButton    * m_tryAgain = nullptr;
    std::wstring    m_fileName;
    bool            m_isDone   = false;
};
