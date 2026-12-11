#pragma once

#include "Pch.h"

#include "CassoExplorer/ILinkWizardHost.h"

class CassoLinkWizard;
struct ExplorerContext;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager
//
//  Getting started with CassoLink's window, one per process: opening it
//  while it is open brings the open one forward. Its calls into CassoLink
//  go to the window's managers. When the window closes, the checklist is
//  saved, and the wizard's connection and any offer to ADTPro end.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkWizardManager : public ILinkWizardHost
{
public:
    explicit CassoLinkWizardManager (ExplorerContext & context);
    ~CassoLinkWizardManager() override;

    void  Open   ();
    bool  IsOpen () const;

    //  An open wizard is drawn in the theme from then on.
    void  ApplyTheme (const IDxuiTheme * theme);

    HRESULT                                SetWizardLink        (const CassoLinkSettings * settings) override;
    HRESULT                                StartBootstrap       (const std::string & link, const LinkBootstrapChoices & choices, BootstrapDone done) override;
    std::vector<LinkBootstrapSteps::Step>  GetBootstrapSteps    (const std::string & link, const LinkBootstrapChoices & choices) override;
    HRESULT                                OfferDisk            (const std::string & link, const std::string & fileName, std::vector<Byte> bytes) override;
    void                                   WithdrawDisk         (const std::string & link) override;
    LinkOfferProgress                      GetOfferProgress     (const std::string & link) const override;
    void                                   StartDiskWrite       (const std::string & link, int drive, LinkDiskChoices::Kind kind, const std::wstring & usersDisk, std::function<void()> onNoDisk) override;
    LinkWriteProgress                      GetDiskWriteProgress (const std::string & link) const override;
    std::vector<LinkTreeEntry::Drive>      GetDrives            (const std::string & link) const override;
    std::wstring                           SaveImage            (const std::wstring & path, LinkDiskChoices::Size size, LinkDiskChoices::Kind kind, const CassoLinkSettings & settings,
                                                                 const std::wstring & sosDiskPath) override;
    std::wstring                           MakeDiskImage        (LinkDiskChoices::Size size, LinkDiskChoices::Kind kind, const CassoLinkSettings & settings, const std::wstring & sosDiskPath,
                                                                 const std::wstring & fileName, std::vector<Byte> & outBytes) override;
    bool                                   BrowseSavePath       (LinkDiskChoices::Kind kind, LinkDiskChoices::Size size, std::wstring & ioPath) override;
    bool                                   BrowseSosDisk        (std::wstring & ioPath) override;
    bool                                   IsConnectionReplying (const std::string & link) const override;
    bool                                   IsConnectionLoading  (const std::string & link) const override;
    HRESULT                                ListComPorts         (std::vector<std::wstring> & outPorts) override;
    HRESULT                                ListAudioDevices     (bool inputs, std::vector<AudioDeviceChoice> & outDevices) override;
    std::vector<std::wstring>              GetPcAddresses       () override;
    std::string                            FindOrAddConnection  (const CassoLinkSettings & settings) override;
    void                                   SaveChecklist        (const LinkWizardChecklist & checklist) override;
    void                                   StartTour            () override;
    void                                   ShowHelp             () override;


private:
    void  OnClosed ();
    HWND  GetOwner () const;

    //  The manager whose wizard is open, in any of the process's windows.
    static inline CassoLinkWizardManager  * s_pOpen = nullptr;

    ExplorerContext                    & m_context;
    std::unique_ptr<CassoLinkWizard>     m_window;
};
