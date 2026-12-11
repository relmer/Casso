#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardWritePage.h"
#include "CassoExplorer/CassoLinkWizard.h"
#include "CassoExplorer/ILinkWizardHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardWritePage::LinkWizardWritePage
//
////////////////////////////////////////////////////////////////////////////////

LinkWizardWritePage::LinkWizardWritePage (std::wstring title, CassoLinkWizard & wizard)
    : LinkWizardPageBase (std::move (title), wizard)
{
    DxuiLabel  * label = nullptr;
    Row          labelRow;
    Row          driveRow;



    AddHeading (kpszHeading);
    AddText    (kpszIntro);

    label   = CreateChild<DxuiLabel> (std::wstring (kpszDrive));
    m_drive = CreateChild<DxuiComboBox>();
    m_drive->SetPopupHost (m_wizard.GetPopupHost());

    labelRow.control  = label;
    labelRow.widthDip = kLabelWidthDip;
    driveRow.control  = m_drive;
    driveRow.widthDip = kFieldWidthDip;
    driveRow.isBeside = true;
    AddRow (labelRow);
    AddRow (driveRow);

    m_write   = AddButton (kpszWrite, [this]() { Write(); }, 0, true);
    m_noDrive = AddText   (kpszNoDrive);
    AddStatusLine();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardWritePage::OnEnterPage
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardWritePage::OnEnterPage()
{
    FillDrives();
    SetNextEnabled (m_wizard.GetProgress().isWritten);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardWritePage::FillDrives
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardWritePage::FillDrives()
{
    std::vector<std::wstring>  labels;
    bool                       hasDrives = false;



    m_drives = m_wizard.GetHost().GetDrives (m_wizard.GetLinkName());

    for (const LinkTreeEntry::Drive & drive : m_drives)
    {
        labels.push_back (drive.volume.empty() ? std::vformat (kpszSlot,  std::make_wformat_args (drive.slot, drive.drive))
                                               : std::vformat (kpszNamed, std::make_wformat_args (drive.slot, drive.drive, drive.volume)));
    }

    hasDrives = !m_drives.empty();

    m_drive->SetItems    (labels);
    m_drive->SetSelected (hasDrives ? 0 : -1);
    m_drive->SetEnabled  (hasDrives);
    m_write->SetEnabled  (hasDrives && !m_writing);
    m_noDrive->SetVisible (!hasDrives);

    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardWritePage::GetNextPage
//
////////////////////////////////////////////////////////////////////////////////

int LinkWizardWritePage::GetNextPage() const
{
    return m_wizard.GetPageAfter (LinkWizardPage::Write);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardWritePage::Write
//
//  A write with no dialogs or job window. An empty drive is recorded from
//  whichever thread reports it, and read by the next poll.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardWritePage::Write()
{
    LinkWizardChecklist                 & checklist = m_wizard.GetChecklist();
    int                                   index     = m_drive->GetSelectedIndex();
    std::shared_ptr<std::atomic<bool>>    noDisk    = m_noDisk;



    if (index < 0 || index >= (int) m_drives.size())
    {
        return;
    }

    m_noDisk->store (false);
    m_writing = true;

    m_write->SetEnabled (false);
    m_write->SetLabel   (kpszWrite);
    SetStatus (DxuiProgressBar::State::Indeterminate, kpszWaiting);

    m_wizard.GetHost().StartDiskWrite (m_wizard.GetLinkName(), m_drives[(size_t) index].drive, LinkWizardRoutes::GetDiskKind (checklist), checklist.sosDiskPath,
                                       [noDisk]() { noDisk->store (true); });

    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardWritePage::Poll
//
//  The drive list is read again until it has drives. While writing, the bar
//  follows the write; an empty drive or a failure ends it with Try again.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardWritePage::Poll (int64_t nowMs)
{
    LinkWriteProgress  progress;
    std::wstring       failure;



    UNREFERENCED_PARAMETER (nowMs);

    if (m_drives.empty())
    {
        FillDrives();
    }

    if (!m_writing)
    {
        return;
    }

    progress = m_wizard.GetHost().GetDiskWriteProgress (m_wizard.GetLinkName());

    if (m_noDisk->load())
    {
        failure = kpszNoDisk;
    }
    else if (progress.state == LinkWriteProgress::State::Failed)
    {
        failure = progress.message;
    }

    if (!failure.empty())
    {
        m_writing = false;
        SetStatus (DxuiProgressBar::State::Failed, kpszFailed + failure);
        m_write->SetLabel   (kpszTryAgain);
        m_write->SetEnabled (true);
        Relayout();
    }
    else if (progress.state == LinkWriteProgress::State::Done)
    {
        m_writing = false;
        m_wizard.GetProgress().isWritten = true;
        SetStatus (DxuiProgressBar::State::Done, kpszDone, 1.0f);
        m_write->SetEnabled (true);
        SetNextEnabled (true);
    }
    else if (progress.state == LinkWriteProgress::State::Running)
    {
        SetStatus (DxuiProgressBar::State::Running, kpszWriting, (float) progress.progress);
    }
}





