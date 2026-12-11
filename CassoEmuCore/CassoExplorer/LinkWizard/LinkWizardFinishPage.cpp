#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardFinishPage.h"
#include "CassoExplorer/CassoLinkWizard.h"
#include "CassoExplorer/ILinkWizardHost.h"
#include "Core/UnicodeSymbols.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardFinishPage::LinkWizardFinishPage
//
////////////////////////////////////////////////////////////////////////////////

LinkWizardFinishPage::LinkWizardFinishPage (std::wstring title, CassoLinkWizard & wizard)
    : LinkWizardPageBase (std::move (title), wizard)
{
    AddHeading (kpszHeading);
    AddText    (kpszSaved);

    for (size_t i = 0; i < kMaxDrives; i++)
    {
        m_drives.push_back (AddText (std::wstring(), kIndentDip));
    }

    m_reading = AddText (kpszReading, kIndentDip);

    AddLink (kpszTour, [this]() { m_wizard.TakeTour(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardFinishPage::OnEnterPage
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardFinishPage::OnEnterPage()
{
    m_wizard.SaveConnection();
    FillDrives();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardFinishPage::Poll
//
//  The drives are read on each poll, as the Apple lists them one at a time.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardFinishPage::Poll (int64_t nowMs)
{
    UNREFERENCED_PARAMETER (nowMs);

    FillDrives();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardFinishPage::FillDrives
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardFinishPage::FillDrives()
{
    std::vector<LinkTreeEntry::Drive>  drives = m_wizard.GetHost().GetDrives (m_wizard.GetSavedName());



    if (m_hasRead && drives.size() == m_shown)
    {
        return;
    }

    m_hasRead = !drives.empty();
    m_shown   = drives.size();

    for (size_t i = 0; i < kMaxDrives; i++)
    {
        bool  has = i < drives.size();



        m_drives[i]->SetVisible (has);

        if (has)
        {
            m_drives[i]->SetText (std::wstring (s_kpszBullet) + L" "
                                  + (drives[i].volume.empty() ? std::vformat (kpszDrive, std::make_wformat_args (drives[i].slot, drives[i].drive))
                                                              : std::vformat (kpszNamed, std::make_wformat_args (drives[i].slot, drives[i].drive, drives[i].volume))));
        }
    }

    m_reading->SetVisible (!m_hasRead);
    Relayout();
}





