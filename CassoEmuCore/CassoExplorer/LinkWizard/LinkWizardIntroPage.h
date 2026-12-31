#pragma once

#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardPageBase.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardIntroPage
//
//  The first page: what the wizard does, that the first connection takes a
//  one-time setup, and that the result is a CassoLink disk to boot.
//
////////////////////////////////////////////////////////////////////////////////

class LinkWizardIntroPage : public LinkWizardPageBase
{
public:
    //  The model is chosen on a later page, or on this one.
    bool  HasModelName () const override { return false; }

    LinkWizardIntroPage (std::wstring title, CassoLinkWizard & wizard);

    static constexpr const wchar_t *  kpszHeading = L"Connect your Apple computer to your PC";
    static constexpr const wchar_t *  kpszWhat    = L"CassoLink lets you transfer files and whole disks between your PC and your Apple computer.";
    static constexpr const wchar_t *  kpszSetup   = L"The first connection takes a one-time setup. You check off what you have, and the "
                                                    L"wizard picks the quickest way to get CassoLink onto the computer.";
    static constexpr const wchar_t *  kpszResult  = L"When you're done, you'll have a CassoLink disk. Boot it on the computer whenever you "
                                                    L"want to connect.";
    static constexpr const wchar_t *  kpszNext    = L"Click Next to start.";
};
