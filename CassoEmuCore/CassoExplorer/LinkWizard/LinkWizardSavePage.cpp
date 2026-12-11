#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardSavePage.h"
#include "CassoExplorer/CassoLinkWizard.h"
#include "CassoExplorer/ILinkWizardHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardSavePage::LinkWizardSavePage
//
////////////////////////////////////////////////////////////////////////////////

LinkWizardSavePage::LinkWizardSavePage (std::wstring title, CassoLinkWizard & wizard)
    : LinkWizardPageBase (std::move (title), wizard)
{
    AddHeading (kpszHeading);

    m_size = AddText (std::wstring());

    AddButton (kpszSaveAs, [this]() { Save(); });
    AddStatusLine();

    m_after = AddText (std::wstring());
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardSavePage::OnEnterPage
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardSavePage::OnEnterPage()
{
    LinkWizardChecklist  & checklist = m_wizard.GetChecklist();
    LinkDiskChoices::Size  size      = LinkWizardRoutes::GetDiskSize (checklist, m_wizard.GetRoute());
    bool                   saved     = !m_wizard.GetProgress().imagePath.empty();
    bool                   isDevice  = m_wizard.GetRoute() == LinkWizardRoute::SaveToDevice;
    bool                   isCard    = isDevice && LinkWizardRoutes::UsesStorageCard (checklist);



    if (checklist.model == AppleModel::Apple3)
    {
        m_size->SetText (kpszSizeSos);
    }
    else if (isCard)
    {
        m_size->SetText (kpszSizeCard);
    }
    else
    {
        m_size->SetText ((size == LinkDiskChoices::Size::Disk35) ? kpszSize800 : kpszSize140);
    }

    m_after->SetText    (Named ((m_wizard.GetRoute() == LinkWizardRoute::SaveForDiskWriter) ? kpszWriter : (isCard ? kpszCard : kpszEmulator)));
    m_after->SetVisible (saved);

    SetNextEnabled (saved);
    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardSavePage::GetNextPage
//
////////////////////////////////////////////////////////////////////////////////

int LinkWizardSavePage::GetNextPage() const
{
    return m_wizard.GetPageAfter (LinkWizardPage::Save);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardSavePage::Save
//
//  The image is made for the connection the Apple boots into.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardSavePage::Save()
{
    LinkWizardChecklist  & checklist = m_wizard.GetChecklist();
    ILinkWizardHost      & host      = m_wizard.GetHost();
    LinkDiskChoices::Size  size      = LinkWizardRoutes::GetDiskSize (checklist, m_wizard.GetRoute());
    LinkDiskChoices::Kind  kind      = LinkWizardRoutes::GetDiskKind (checklist);
    std::wstring           path      = m_wizard.GetProgress().imagePath;
    std::wstring           error;



    if (!host.BrowseSavePath (kind, size, path))
    {
        return;
    }

    error = host.SaveImage (path, size, kind, m_wizard.MakeSettings(), checklist.sosDiskPath);

    if (!error.empty())
    {
        SetStatus (DxuiProgressBar::State::Failed, kpszFailed + error);
        return;
    }

    m_wizard.GetProgress().imagePath = path;

    SetStatus (DxuiProgressBar::State::Done, std::vformat (kpszSaved, std::make_wformat_args (path)), 1.0f);

    m_after->SetVisible (true);
    SetNextEnabled (true);
    Relayout();
}





