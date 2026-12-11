#pragma once

#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardPageBase.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardSavePage
//
//  The CassoLink disk image saved where the user picks, at the size the
//  model and the checked disks call for, then the steps to put it on the
//  floppy emulator or storage card, or to write it with the disk writer.
//  Next is enabled once the image is saved.
//
////////////////////////////////////////////////////////////////////////////////

class LinkWizardSavePage : public LinkWizardPageBase
{
public:
    LinkWizardSavePage (std::wstring title, CassoLinkWizard & wizard);

    void  OnEnterPage () override;
    int   GetNextPage () const override;

    //  What the Save as button does.
    void  Save ();

    static constexpr const wchar_t *  kpszHeading  = L"Save the CassoLink disk image";
    static constexpr const wchar_t *  kpszSize140  = L"The disk image is 140K, for a 5.25\" disk.";
    static constexpr const wchar_t *  kpszSize800  = L"The disk image is 800K, for a 3.5\" disk.";
    static constexpr const wchar_t *  kpszSizeCard = L"The disk image is 800K, for your storage card.";
    static constexpr const wchar_t *  kpszSizeSos  = L"The disk image is 140K, for a 5.25\" disk. It needs a few boot files from your SOS disk.";
    static constexpr const wchar_t *  kpszSaveAs   = L"Save as...";
    static constexpr const wchar_t *  kpszSaved    = L"Saved to \"{}\"";
    static constexpr const wchar_t *  kpszEmulator = L"Copy the disk image to your floppy emulator. Then choose Next.";
    static constexpr const wchar_t *  kpszCard     = L"Copy the disk image to your storage card. Then choose Next.";
    static constexpr const wchar_t *  kpszWriter   = L"Write the disk image to a blank disk with the software for your Applesauce, Greaseweazle, "
                                                     L"or other disk writer. Then choose Next.";


private:
    DxuiLabel  * m_size  = nullptr;
    DxuiLabel  * m_after = nullptr;
};
