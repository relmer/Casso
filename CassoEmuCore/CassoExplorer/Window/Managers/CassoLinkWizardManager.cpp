#include "Pch.h"

#include "CassoExplorer/Window/Managers/CassoLinkWizardManager.h"
#include "CassoExplorer/Window/Managers/CassoLinkDriveManager.h"
#include "CassoExplorer/Window/Managers/CassoLinkManager.h"
#include "CassoExplorer/Window/Managers/ExplorerWalkthroughs.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoExplorer/Window/IExplorerWindow.h"
#include "CassoExplorer/Window/Panes/ExplorerListPane.h"
#include "CassoExplorer/Actions/ActionsLinkDisk.h"
#include "CassoExplorer/CassoExplorerActions.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/CassoLinkWizard.h"
#include "CassoExplorer/IExplorerHelp.h"
#include "CassoExplorer/Model/CassoExplorerPrefs.h"
#include "CassoExplorer/Model/CassoLinkShimBuilder.h"
#include "CassoExplorer/Model/ExplorerHelpTopics.h"
#include "CassoExplorer/Model/ExplorerWalkthroughTopics.h"
#include "Core/TextEncoding.h"
#include "Seams/Win32NetworkAdapters.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::CassoLinkWizardManager
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkWizardManager::CassoLinkWizardManager (ExplorerContext & context)
    : m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::~CassoLinkWizardManager
//
//  A wizard still open with its window's Casso Explorer window ends its
//  connection and offer.
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkWizardManager::~CassoLinkWizardManager()
{
    if (m_window != nullptr)
    {
        m_window->ClearLink();
    }

    if (s_pOpen == this)
    {
        s_pOpen = nullptr;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::IsOpen
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkWizardManager::IsOpen() const
{
    return m_window != nullptr && m_window->IsCreated() && IsWindowVisible (m_window->GetHwnd());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::Open
//
//  An open wizard, in this window or another, is brought forward. Otherwise
//  a new one opens with the checklist as last saved.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkWizardManager::Open()
{
    HRESULT  hr = S_OK;



    if (m_context.app.links == nullptr)
    {
        return;
    }

    if (s_pOpen != nullptr && s_pOpen->IsOpen())
    {
        s_pOpen->m_window->Show();
        return;
    }

    m_window = std::make_unique<CassoLinkWizard> (*this, m_context.prefs.linkWizard);
    m_window->SetOnDialogEnd ([this] (int result) { UNREFERENCED_PARAMETER (result); OnClosed(); });

    hr = m_window->Open (m_context.window.GetHwnd(), m_context.theme);

    if (FAILED (hr))
    {
        m_window.reset();
        return;
    }

    s_pOpen = this;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::ApplyTheme
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkWizardManager::ApplyTheme (const IDxuiTheme * theme)
{
    if (m_window != nullptr && IsOpen())
    {
        m_window->SetTheme (theme);
        m_window->Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::OnClosed
//
//  Finish, Cancel, the tour, or the close box. The window is hidden, and
//  replaced at the next Open.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkWizardManager::OnClosed()
{
    if (m_window == nullptr)
    {
        return;
    }

    m_window->ClearLink();

    m_context.prefs.linkWizard = m_window->GetChecklist();
    m_context.window.SaveSession();

    if (s_pOpen == this)
    {
        s_pOpen = nullptr;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::GetOwner
//
//  The wizard, for the pickers and the help it opens, or Casso Explorer
//  before it exists.
//
////////////////////////////////////////////////////////////////////////////////

HWND CassoLinkWizardManager::GetOwner() const
{
    return (m_window != nullptr && m_window->IsCreated()) ? m_window->GetHwnd() : m_context.window.GetHwnd();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::SetWizardLink
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkWizardManager::SetWizardLink (const CassoLinkSettings * settings)
{
    HRESULT  hr = S_OK;



    m_context.app.links->SetWizardLink (settings);
    BAIL_OUT_IF (settings == nullptr, S_OK);

    hr = m_context.app.links->Start (settings->name);
    CHR (hr);

Error:
    m_context.cassoLinkManager.HandleConnectionChanged();
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::StartBootstrap
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkWizardManager::StartBootstrap (const std::string & link, const LinkBootstrapChoices & choices, BootstrapDone done)
{
    return m_context.cassoLinkManager.StartBootstrap (link, choices, std::move (done));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::GetBootstrapSteps
//
//  A cassette bootstrap's steps depend on its audio, so the audio is made
//  here to list them.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<LinkBootstrapSteps::Step> CassoLinkWizardManager::GetBootstrapSteps (const std::string & link, const LinkBootstrapChoices & choices)
{
    HRESULT                       hr = S_OK;
    LinkBootstrapSteps::Cassette  cassette;
    std::vector<Byte>             wav;



    hr = m_context.cassoLinkManager.MakeBootstrapAudio (link, cassette, wav);
    IGNORE_RETURN_VALUE (hr, S_OK);

    return LinkBootstrapSteps::Build (choices, cassette);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::OfferDisk
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkWizardManager::OfferDisk (const std::string & link, const std::string & fileName, std::vector<Byte> bytes)
{
    return m_context.app.links->OfferDisk (link, fileName, std::move (bytes));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::WithdrawDisk
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkWizardManager::WithdrawDisk (const std::string & link)
{
    m_context.app.links->WithdrawDisk (link);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::GetOfferProgress
//
////////////////////////////////////////////////////////////////////////////////

LinkOfferProgress CassoLinkWizardManager::GetOfferProgress (const std::string & link) const
{
    return m_context.app.links->GetOfferProgress (link);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::StartDiskWrite
//
//  With no job window; the wizard reads the progress itself.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkWizardManager::StartDiskWrite (const std::string & link, int drive, LinkDiskChoices::Kind kind, const std::wstring & usersDisk, std::function<void()> onNoDisk)
{
    m_context.linkDrives.StartLinkDiskWrite (std::format (L"drive {}", drive), link, drive, kind, usersDisk, std::move (onNoDisk), false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::GetDiskWriteProgress
//
////////////////////////////////////////////////////////////////////////////////

LinkWriteProgress CassoLinkWizardManager::GetDiskWriteProgress (const std::string & link) const
{
    return m_context.app.links->GetWriteProgress (link);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::GetDrives
//
//  From the tree's entries with the wizard's connection included.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<LinkTreeEntry::Drive> CassoLinkWizardManager::GetDrives (const std::string & link) const
{
    std::vector<LinkTreeEntry>  entries = m_context.app.links->BuildTreeEntries (true);
    std::wstring                name    = TextEncoding::NarrowToWide (link);
    auto                        found   = std::find_if (entries.begin(), entries.end(), [&name] (const LinkTreeEntry & entry) { return entry.name == name; });



    return (found != entries.end()) ? found->drives : std::vector<LinkTreeEntry::Drive>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::SaveImage
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoLinkWizardManager::SaveImage (
    const std::wstring         & path,
    LinkDiskChoices::Size        size,
    LinkDiskChoices::Kind        kind,
    const CassoLinkSettings    & settings,
    const std::wstring         & sosDiskPath)
{
    ActionsLinkDisk                & disks = m_context.actions.GetLinkDisks();
    CassoExplorerActions::Outcome    outcome;



    switch (kind)
    {
        case LinkDiskChoices::Kind::AppleIIBoot:
            outcome = disks.SaveLinkDiskImage (path, size, settings);
            break;

        case LinkDiskChoices::Kind::ProDosVirtualDrives:
            outcome = disks.SaveLinkProDosDisk (sosDiskPath, path, size, settings);
            break;

        case LinkDiskChoices::Kind::Apple3Boot:
            outcome = disks.SaveLinkSosDisk (sosDiskPath, path, settings);
            break;
    }

    return outcome.Succeeded() ? std::wstring() : outcome.message;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::MakeDiskImage
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoLinkWizardManager::MakeDiskImage (
    LinkDiskChoices::Size        size,
    LinkDiskChoices::Kind        kind,
    const CassoLinkSettings    & settings,
    const std::wstring         & sosDiskPath,
    const std::wstring         & fileName,
    std::vector<Byte>          & outBytes)
{
    CassoExplorerActions::Outcome  outcome = m_context.actions.GetLinkDisks().MakeLinkDiskImage (kind, size, settings, sosDiskPath, fileName, outBytes);



    return outcome.Succeeded() ? std::wstring() : outcome.message;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::BrowseSavePath
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkWizardManager::BrowseSavePath (LinkDiskChoices::Kind kind, LinkDiskChoices::Size size, std::wstring & ioPath)
{
    return m_context.linkDrives.BrowseSavePath (GetOwner(), kind, size, ioPath);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::BrowseSosDisk
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkWizardManager::BrowseSosDisk (std::wstring & ioPath)
{
    return m_context.linkDrives.BrowseUsersDisk (GetOwner(), LinkDiskChoices::Kind::Apple3Boot, LinkDiskChoices::Size::Disk525, ioPath);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::IsConnectionReplying
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkWizardManager::IsConnectionReplying (const std::string & link) const
{
    return m_context.cassoLinkManager.IsConnectionReplying (link);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::IsConnectionLoading
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkWizardManager::IsConnectionLoading (const std::string & link) const
{
    CassoLinkSession  * session = m_context.app.links->GetSession (link);



    return session != nullptr && session->GetState() == LinkState::LoadingProgram;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::ListComPorts
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkWizardManager::ListComPorts (std::vector<std::wstring> & outPorts)
{
    return m_context.app.links->ListComPorts (outPorts);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::ListAudioDevices
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkWizardManager::ListAudioDevices (bool inputs, std::vector<AudioDeviceChoice> & outDevices)
{
    return WasapiCassetteAudio::ListDevices (inputs, outDevices);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::GetPcAddresses
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> CassoLinkWizardManager::GetPcAddresses()
{
    HRESULT                      hr        = S_OK;
    std::vector<NetworkAdapter>  adapters;
    std::vector<std::wstring>    addresses;



    hr = Win32NetworkAdapters::List (adapters);
    CHR (hr);

    addresses = CassoLinkShimBuilder::GetPcAddresses (adapters);

Error:
    return addresses;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::FindOrAddConnection
//
//  The connection saved, and the session with it. The connection is
//  started, as one added in the connection dialog is, and opened in a new
//  tab of the window the wizard was opened from.
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkWizardManager::FindOrAddConnection (const CassoLinkSettings & settings)
{
    std::string  name = m_context.cassoLinkManager.FindOrAddConnection (settings);



    m_context.cassoLinkManager.Connect (name);

    m_context.browser.GetNavigator().OpenInNewTab (Location::MakeRoot (TreeModel::MakeLinkId (TextEncoding::NarrowToWide (name))));
    m_context.listPane.FillList();

    m_context.window.SaveSession();
    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::SaveChecklist
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkWizardManager::SaveChecklist (const LinkWizardChecklist & checklist)
{
    m_context.prefs.linkWizard = checklist;
    m_context.window.SaveSession();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::StartTour
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkWizardManager::StartTour()
{
    m_context.walkthroughs.Start (ExplorerTopic::CassoLink);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardManager::ShowHelp
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkWizardManager::ShowHelp()
{
    if (m_context.app.help != nullptr)
    {
        m_context.app.help->ShowHelp (ExplorerHelpTopic::CassoLink, std::string(), GetOwner(), m_context.theme);
    }
}





