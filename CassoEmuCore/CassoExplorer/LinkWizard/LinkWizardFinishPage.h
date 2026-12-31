#pragma once

#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardPageBase.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardFinishPage
//
//  The last page: the Apple's drives on the connection, and Take the
//  CassoLink tour. Finish, or the tour, saves the connection, reusing a
//  saved one with the same settings.
//
////////////////////////////////////////////////////////////////////////////////

class LinkWizardFinishPage : public LinkWizardPageBase
{
public:
    LinkWizardFinishPage (std::wstring title, CassoLinkWizard & wizard);

    void  OnEnterPage () override;
    int   GetNextPage () const override { return kFinishPage; }
    void  Poll        (int64_t nowMs) override;

    //  The connection is saved when the page opens.
    bool  HasBack     () const override { return false; }

    static constexpr size_t  kMaxDrives = 8;

    static constexpr const wchar_t *  kpszHeading = L"You're connected";
    static constexpr const wchar_t *  kpszSaved   = L"The computer answered, and your CassoLink connection is ready. The computer's drives are listed under CassoLink in Casso Explorer:";
    static constexpr const wchar_t *  kpszDrive   = L"Slot {}, drive {}";
    static constexpr const wchar_t *  kpszNamed   = L"Slot {}, drive {} ({})";
    static constexpr const wchar_t *  kpszReading = L"The computer's drives are listed here once they're read.";
    static constexpr const wchar_t *  kpszTour    = L"Take the CassoLink tour";


private:
    void  FillDrives ();

    std::vector<DxuiLabel *>  m_drives;
    DxuiLabel               * m_reading = nullptr;
    bool                      m_hasRead = false;
    size_t                    m_shown   = 0;   // drives listed
};
