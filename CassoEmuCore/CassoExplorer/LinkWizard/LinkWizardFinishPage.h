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

    static constexpr size_t  kMaxDrives = 8;

    static constexpr const wchar_t *  kpszHeading = L"You're connected";
    static constexpr const wchar_t *  kpszSaved   = L"Your Apple answered. Its drives:";
    static constexpr const wchar_t *  kpszFinish  = L"Click Finish to save the connection. Your Apple's drives are then listed under CassoLink in Casso Explorer.";
    static constexpr const wchar_t *  kpszDrive   = L"Slot {}, drive {}";
    static constexpr const wchar_t *  kpszNamed   = L"Slot {}, drive {} ({})";
    static constexpr const wchar_t *  kpszReading = L"Your Apple's drives are listed here once they're read.";
    static constexpr const wchar_t *  kpszTour    = L"Take the CassoLink tour";


private:
    void  FillDrives ();

    std::vector<DxuiLabel *>  m_drives;
    DxuiLabel               * m_reading = nullptr;
    bool                      m_hasRead = false;
};
