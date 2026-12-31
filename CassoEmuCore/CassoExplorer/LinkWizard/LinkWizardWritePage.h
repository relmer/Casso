#pragma once

#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardPageBase.h"
#include "CassoExplorer/Model/TreeModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardWritePage
//
//  The CassoLink disk written over the link to a blank disk in one of the
//  Apple's drives, with its progress. An empty drive or a failed write
//  turns Write into Try again. Next is enabled once the write is done.
//
////////////////////////////////////////////////////////////////////////////////

class LinkWizardWritePage : public LinkWizardPageBase
{
public:
    LinkWizardWritePage (std::wstring title, CassoLinkWizard & wizard);

    void  OnEnterPage () override;
    int   GetNextPage () const override;
    void  Poll        (int64_t nowMs) override;

    //  What the Write button does, to the drive chosen.
    void  Write ();

    static constexpr const wchar_t *  kpszHeading = L"Write the CassoLink disk";
    static constexpr const wchar_t *  kpszIntro   = L"Put a blank disk in the computer's drive, choose the drive, and click Write. Everything on the disk is replaced.";
    static constexpr const wchar_t *  kpszDrive   = L"Drive";
    static constexpr const wchar_t *  kpszSlot    = L"Slot {}, drive {}";
    static constexpr const wchar_t *  kpszNamed   = L"Slot {}, drive {} ({})";
    static constexpr const wchar_t *  kpszNoDrive = L"The computer's drives aren't listed yet.";
    static constexpr const wchar_t *  kpszWrite   = L"Write";
    static constexpr const wchar_t *  kpszWriting = L"Writing the CassoLink disk...";
    static constexpr const wchar_t *  kpszNoDisk  = L"There's no disk in the drive. Put a blank disk in it, then click Try again.";

    static constexpr int  kLabelWidthDip = 50;
    static constexpr int  kFieldWidthDip = 260;


private:
    void  FillDrives ();

    DxuiComboBox                        * m_drive    = nullptr;
    DxuiLabel                           * m_noDrive  = nullptr;
    DxuiButton                          * m_write    = nullptr;
    std::vector<LinkTreeEntry::Drive>     m_drives;
    bool                                  m_writing  = false;
    std::shared_ptr<std::atomic<bool>>    m_noDisk   = std::make_shared<std::atomic<bool>> (false);
};
