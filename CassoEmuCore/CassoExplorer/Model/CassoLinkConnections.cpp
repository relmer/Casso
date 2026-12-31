#include "Pch.h"

#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/CassoLinkConnectionText.h"
#include "CassoExplorer/Model/CassoLinkShimBuilder.h"
#include "CassoLink/Host/CassoLinkAdtProServer.h"
#include "Core/TextEncoding.h"
#include "Seams/IByteStreamFactory.h"
#include "Net/FirewallMonitor.h"
#include "Net/FirewallText.h"
#include "Seams/ILinkAnnouncements.h"
#include "Seams/Win32NetworkAdapters.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::CassoLinkConnections
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkConnections::CassoLinkConnections (IByteStreamFactory & factory, ICassoLinkFolder & folder, IDiskFileIo & fileIo) :
    m_factory (factory),
    m_folder  (folder),
    m_fileIo  (fileIo)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::~CassoLinkConnections
//
//  Each session's thread is stopped before the state it posts to goes.
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkConnections::~CassoLinkConnections()
{
    for (std::unique_ptr<Link> & link : m_started)
    {
        link->session.reset();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::SetLinks
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::SetLinks (const std::vector<CassoLinkSettings> & links)
{
    m_saved = links;

    //  The verdicts are read before a link starts or the listener opens, so
    //  no port the firewall does not admit is opened at launch.
    if (m_firewall != nullptr)
    {
        m_firewall->Update();
        m_gate.Set (m_firewall->GetSnapshot(), m_firewall->GetProgram());
    }

    ApplyListening();
    Merge();

    //  A search's Apple is started again when the search's drive images were
    //  edited, as Merge stops a changed link.
    StartAnnounced();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::SetRunning
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::SetRunning (const std::vector<RunningCasso> & running)
{
    m_running = running;
    Merge();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::SetAnnounced
//
//  Each Apple an announcement lists is connected to, as a saved connection
//  is at launch, so an Apple is connected again after the link drops or
//  Casso Explorer restarts. One the user disconnected is left disconnected.
//  A wizard's search connects once an announcement gives it an address.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::SetAnnounced (const std::vector<LinkAnnouncement> & announced)
{
    std::vector<LinkAnnouncement>  before = std::exchange (m_announced, announced);
    bool                           passed = false;



    NoteNewApples (before);

    passed = TryPassDrives();
    IGNORE_RETURN_VALUE (passed, false);

    Merge();
    StartAnnounced();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::IsDiscovered
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::IsDiscovered (const std::string & name) const
{
    bool  saved  = std::any_of (m_saved.begin(), m_saved.end(), [&name] (const CassoLinkSettings & settings) { return settings.name == name; });
    bool  listed = std::any_of (m_links.begin(), m_links.end(), [&name] (const CassoLinkSettings & settings) { return settings.name == name; });



    return listed && !saved && !IsWizardLink (name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::GetDiskSettings
//
//  An Uthernet or Uthernet II's address is included only when the user set
//  it, and is left out when it is from an announcement.
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkSettings CassoLinkConnections::GetDiskSettings (const std::string & name) const
{
    CassoLinkSettings  found;



    for (const CassoLinkSettings & settings : m_links)
    {
        if (settings.name == name)
        {
            found = settings;
        }
    }

    if (found.transport != LinkTransport::Uthernet && found.transport != LinkTransport::Udp)
    {
        return found;
    }

    if (IsWizardLink (name))
    {
        found.address = m_wizard->address;
    }
    else if (IsDiscovered (name))
    {
        found.address.clear();
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::SetWizardLink
//
//  The connection joins the running set without joining the saved ones, so
//  no preference is written for it. A wizard connection replaced or removed
//  is stopped by Merge, as a changed saved one is. A search turns the
//  announcement listener on while it is the wizard's connection.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::SetWizardLink (const CassoLinkSettings * settings)
{
    if (m_wizard.has_value())
    {
        std::lock_guard<std::mutex>  lock (m_lock);

        m_offers.erase (m_wizard->name);
        m_quietWrites.erase (m_wizard->name);
        m_writes.erase (m_wizard->name);
    }

    if (settings != nullptr)
    {
        m_wizard = *settings;
    }
    else
    {
        m_wizard.reset();
    }

    ApplyListening();
    Merge();
    Notify();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::IsWizardLink
//
//  False for a name a saved connection has, as the saved one is used in the
//  wizard connection's place.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::IsWizardLink (const std::string & name) const
{
    bool  wizard = m_wizard.has_value() && m_wizard->name == name;
    bool  saved  = std::any_of (m_saved.begin(), m_saved.end(), [&name] (const CassoLinkSettings & settings) { return settings.name == name; });



    return wizard && !saved;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::FindOrAddSaved
//
//  CassoLinkSettings::MakeName makes a connection's name from its settings,
//  so equal settings find the saved connection and add no second one.
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkConnections::FindOrAddSaved (std::vector<CassoLinkSettings> & ioLinks, const CassoLinkSettings & settings)
{
    bool  saved = std::any_of (ioLinks.begin(), ioLinks.end(), [&settings] (const CassoLinkSettings & link) { return link.name == settings.name; });



    if (!saved)
    {
        ioLinks.push_back (settings);
    }

    return settings.name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::OfferDisk
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkConnections::OfferDisk (const std::string & name, const std::string & fileName, std::vector<Byte> bytes)
{
    HRESULT              hr      = S_OK;
    Link               * link    = nullptr;
    LinkOfferProgress    progress;



    hr = Start (name);
    CHR (hr);

    link = FindLink (name);
    CBRAEx (link != nullptr && link->offer, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    progress.fileName    = fileName;
    progress.totalBlocks = (int) (bytes.size() / CassoLinkAdtProServer::kBlockSize);

    {
        std::lock_guard<std::mutex>  lock (m_lock);

        m_offers[name] = progress;
    }

    link->offer->Offer (fileName, std::move (bytes));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::WithdrawDisk
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::WithdrawDisk (const std::string & name)
{
    Link  * link = FindLink (name);



    if (link != nullptr && link->offer)
    {
        link->offer->Withdraw();
    }

    {
        std::lock_guard<std::mutex>  lock (m_lock);

        m_offers.erase (name);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::GetOfferProgress
//
//  A copy, read on the window thread while the session's thread updates it.
//  The open failure is the started connection's, with or without an offer.
//
////////////////////////////////////////////////////////////////////////////////

LinkOfferProgress CassoLinkConnections::GetOfferProgress (const std::string & name) const
{
    std::lock_guard<std::mutex>  lock (m_lock);
    auto                         found    = m_offers.find (name);
    auto                         started  = std::find_if (m_started.begin(), m_started.end(), [&name] (const std::unique_ptr<Link> & link) { return link->settings.name == name; });
    LinkOfferProgress            progress = (found != m_offers.end()) ? found->second : LinkOfferProgress();



    if (started != m_started.end() && (*started)->session)
    {
        progress.openFailure = (*started)->session->GetOpenFailure();
    }

    return progress;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::MakeRunningName
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkConnections::MakeRunningName (const RunningCasso & running)
{
    size_t       colon   = running.address.rfind (':');
    std::string  port    = colon == std::string::npos ? running.address : running.address.substr (colon + 1);
    std::string  machine = running.machine.empty() ? std::string ("Casso") : running.machine;



    UNREFERENCED_PARAMETER (machine);

    return std::format ("Casso on port {}", port);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::ListComPorts
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkConnections::ListComPorts (std::vector<std::wstring> & outPorts)
{
    return m_factory.ListComPorts (outPorts);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::Merge
//
//  The saved links, the running Cassos and the announcements' Apples into the
//  one list the tree and the sessions use; a started link no longer in it, or
//  changed, is stopped. A change to userDisconnected, lastPort, or lastUsed
//  alone stops nothing, so the wizard's session continues under a saved
//  connection with the wizard's settings.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::Merge()
{
    std::vector<CassoLinkSettings>    links        = m_saved;
    std::vector<std::string>          stale;
    const CassoLinkSettings         * search       = FindDriveSearch();
    std::string                       driveAddress;



    ChooseDriveApple();
    driveAddress = GetDriveAddress();

    //  The wizard's connection follows the saved ones, so a running Casso or
    //  an announced Apple at its address is left out as for a saved one.
    if (m_wizard.has_value() && IsWizardLink (m_wizard->name))
    {
        links.push_back (MakeWizardSettings());
    }

    for (const RunningCasso & running : m_running)
    {
        CassoLinkSettings  settings;
        bool               covered  = false;

        settings.name      = MakeRunningName (running);
        settings.transport = LinkTransport::Emulated;
        settings.address   = running.address;

        //  A saved link at the running Casso's address has its port, and so
        //  does an ADTPro server there: the port is one serial line, and a
        //  second connection to it would wait for good on a line the first
        //  one holds.
        covered = std::any_of (links.begin(), links.end(), [&settings] (const CassoLinkSettings & link)
        {
            bool  onTcp       = link.transport == LinkTransport::Emulated || link.transport == LinkTransport::Tcp
                             || (link.transport == LinkTransport::AdtProServer && !link.IsComPort());
            bool  sameAddress = onTcp && link.address == settings.address;

            return link.name == settings.name || sameAddress;
        });

        if (covered)
        {
            continue;
        }

        links.push_back (settings);
    }

    for (const LinkAnnouncement & announced : IsSearching() ? m_announced : std::vector<LinkAnnouncement>())
    {
        CassoLinkSettings  settings;
        bool               covered  = false;

        settings.transport = announced.udp ? LinkTransport::Udp : LinkTransport::Uthernet;
        settings.address   = announced.GetAddressText();
        settings.name      = CassoLinkSettings::MakeName (settings);

        //  Only one Apple at a time has the search's drive images, as two
        //  Apples writing one image would corrupt it.
        if (search != nullptr && !announced.udp && settings.address == driveAddress)
        {
            settings.virtualDrives = search->virtualDrives;
        }

        covered = std::any_of (links.begin(), links.end(), [&settings] (const CassoLinkSettings & link)
        {
            return link.name == settings.name || (link.transport == settings.transport && link.address == settings.address);
        });

        if (!covered)
        {
            links.push_back (settings);
        }
    }

    for (const std::unique_ptr<Link> & link : m_started)
    {
        bool  current = std::any_of (links.begin(), links.end(), [&link] (const CassoLinkSettings & settings) { return settings.IsSameConnection (link->settings); });

        if (!current)
        {
            stale.push_back (link->settings.name);
        }
    }

    for (const std::string & name : stale)
    {
        Stop (name);
    }

    m_links = links;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::MakeWizardSettings
//
//  A wizard's search becomes a connection to the Apple announced last, under
//  the wizard connection's name, so the wizard's pages test the Apple the
//  user booted. An Apple a saved connection reaches is passed over, as its
//  saved connection connects to it. With no announcement, the search is
//  returned as set.
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkSettings CassoLinkConnections::MakeWizardSettings() const
{
    CassoLinkSettings  wizard = *m_wizard;



    for (const LinkAnnouncement & announced : wizard.IsSearch() ? m_announced : std::vector<LinkAnnouncement>())
    {
        if (!IsSavedAddress (announced))
        {
            wizard.transport = announced.udp ? LinkTransport::Udp : LinkTransport::Uthernet;
            wizard.address   = announced.GetAddressText();
        }
    }

    return wizard;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::Start
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkConnections::Start (const std::string & name, bool search)
{
    HRESULT  hr = S_OK;



    if (!search)
    {
        hr = TakePort (name);
        CHR (hr);
    }

    hr = StartLink (name, search, nullptr);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::StartIfFree
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkConnections::StartIfFree (const std::string & name)
{
    HRESULT                   hr     = S_OK;
    std::vector<std::string>  rivals = GetPortRivals (name);



    if (!rivals.empty())
    {
        std::lock_guard<std::mutex>  lock (m_lock);

        m_held.insert (name);
        m_heldFor[name] = rivals[0];
    }

    BAIL_OUT_IF (!rivals.empty(), S_OK);

    hr = StartLink (name, false, nullptr);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::SharesPort
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::SharesPort (const CassoLinkSettings & a, const CassoLinkSettings & b, size_t comPortCount)
{
    if (!a.IsComPort() || !b.IsComPort())
    {
        return false;
    }

    if (a.port == b.port)
    {
        return true;
    }

    return (a.port.empty() || b.port.empty()) && comPortCount <= 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::GetPortRivals
//
//  The started connections on the port a connection would open.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> CassoLinkConnections::GetPortRivals (const std::string & name)
{
    std::vector<std::string>   rivals;
    std::vector<std::wstring>  ports;
    HRESULT                    listed   = ListComPorts (ports);
    auto                       settings = std::find_if (m_links.begin(), m_links.end(), [&name] (const CassoLinkSettings & s) { return s.name == name; });



    IGNORE_RETURN_VALUE (listed, S_OK);

    if (settings != m_links.end())
    {
        std::lock_guard<std::mutex>  lock (m_lock);

        for (const std::unique_ptr<Link> & link : m_started)
        {
            if (link->settings.name != name && SharesPort (*settings, link->settings, ports.size()))
            {
                rivals.push_back (link->settings.name);
            }
        }
    }

    return rivals;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::TakePort
//
//  The connections on the port are disconnected with the reason. A connection
//  with a transfer running keeps the port, and this start fails.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkConnections::TakePort (const std::string & name)
{
    HRESULT                   hr     = S_OK;
    std::vector<std::string>  rivals = GetPortRivals (name);
    bool                      idle   = true;



    {
        std::lock_guard<std::mutex>  lock (m_lock);

        for (const std::unique_ptr<Link> & link : m_started)
        {
            if (std::find (rivals.begin(), rivals.end(), link->settings.name) != rivals.end())
            {
                idle = idle && link->session->GetState() != LinkState::Busy;
            }
        }
    }

    CBREx (idle, HRESULT_FROM_WIN32 (ERROR_BUSY));

    for (const std::string & rival : rivals)
    {
        Disconnect (rival);

        std::lock_guard<std::mutex>  lock (m_lock);

        m_heldFor[rival] = name;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::GetOpenPort
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoLinkConnections::GetOpenPort (const std::string & name) const
{
    std::lock_guard<std::mutex>  lock (m_lock);
    auto                         found = std::find_if (m_started.begin(), m_started.end(), [&name] (const std::unique_ptr<Link> & link) { return link->settings.name == name; });



    return found == m_started.end() ? std::wstring() : (*found)->session->GetPort();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::Hold
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::Hold (const std::string & name)
{
    std::lock_guard<std::mutex>  lock (m_lock);



    m_held.insert (name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::IsHeldByUser
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::IsHeldByUser (const std::string & name) const
{
    std::lock_guard<std::mutex>  lock (m_lock);



    return m_held.contains (name) && !m_heldFor.contains (name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::Bootstrap
//
//  The link is started again, typing the loader in first; the completion
//  runs when the program is running or the Apple does not answer.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkConnections::Bootstrap (const std::string & name, bool forScc, Completion completion)
{
    HRESULT                         hr        = S_OK;
    std::shared_ptr<LinkOperation>  operation;



    Stop (name);

    hr = TakePort (name);
    CHR (hr);

    m_bootstrapScc = forScc;
    hr             = StartLink (name, false, &operation);
    m_bootstrapScc = false;
    CHR (hr);

    {
        std::lock_guard<std::mutex>  lock (m_lock);

        m_jobs.push_back (Job { name, operation, std::move (completion) });
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::StartLink
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkConnections::StartLink (const std::string & name, bool search, std::shared_ptr<LinkOperation> * outBootstrap)
{
    HRESULT                hr       = S_OK;
    std::unique_ptr<Link>  link;
    CassoLinkSettings      opening;
    auto                   settings = std::find_if (m_links.begin(), m_links.end(), [&name] (const CassoLinkSettings & s) { return s.name == name; });
    bool                   known    = settings != m_links.end();



    {
        std::lock_guard<std::mutex>  lock (m_lock);

        m_held.erase (name);
        m_heldFor.erase (name);
    }

    BAIL_OUT_IF (IsStarted (name), S_OK);
    CBREx (known, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    //  A search has no Apple to connect to; each Apple it finds is listed as
    //  a separate link.
    BAIL_OUT_IF (settings->IsSearch(), S_OK);

    link           = std::make_unique<Link>();
    link->settings = *settings;
    link->sink     = std::make_unique<Sink> (*this, name);

    if (settings->IsAdtProServer() && m_makeFolder)
    {
        link->folder = m_makeFolder (settings->folder);
    }

    link->offer    = std::make_unique<CassoLinkOfferFolder> (link->folder ? *link->folder : m_folder);
    link->session  = std::make_unique<CassoLinkSession> (m_factory, *link->offer, m_fileIo, *link->sink);
    link->session->SetListenGate (&m_gate);

    {
        std::lock_guard<std::mutex>  lock (m_lock);

        ApplyVerify (*link);
    }

    //  A search opens the ports in turn even when the link has one set.
    opening = link->settings;

    if (search)
    {
        opening.port.clear();
    }
    else if (opening.port.empty())
    {
        opening.port = opening.lastPort;
    }

    if (outBootstrap != nullptr)
    {
        opening.bootstrapScc = m_bootstrapScc;
        hr                   = link->session->StartWithBootstrap (opening, *outBootstrap);
    }
    else
    {
        hr = link->session->Start (opening);
    }

    CHR (hr);

    {
        std::lock_guard<std::mutex>  lock (m_lock);

        m_started.push_back (std::move (link));
    }

    Notify();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::Stop
//
//  The session is stopped outside the lock, as its thread's last calls to the
//  sink take the lock too.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::Stop (const std::string & name)
{
    std::unique_ptr<Link>  stopped;



    {
        std::lock_guard<std::mutex>  lock (m_lock);
        auto                         found = std::find_if (m_started.begin(), m_started.end(), [&name] (const std::unique_ptr<Link> & link) { return link->settings.name == name; });

        if (found != m_started.end())
        {
            stopped = std::move (*found);
            m_started.erase (found);
        }
    }

    if (stopped)
    {
        stopped->session.reset();
        Notify();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::Disconnect
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::Disconnect (const std::string & name)
{
    {
        std::lock_guard<std::mutex>  lock (m_lock);

        m_held.insert (name);
    }

    Stop (name);
    Notify();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::IsHeld
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::IsHeld (const std::string & name) const
{
    std::lock_guard<std::mutex>  lock (m_lock);



    return m_held.contains (name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::SetViewing
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::SetViewing (const void * viewer, const std::string & name)
{
    std::lock_guard<std::mutex>  lock (m_lock);



    if (name.empty())
    {
        m_viewing.erase (viewer);
    }
    else
    {
        m_viewing[viewer] = name;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::IsViewed
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::IsViewed (const std::string & name) const
{
    std::lock_guard<std::mutex>  lock (m_lock);



    return std::ranges::any_of (m_viewing, [&name] (const auto & viewing) { return viewing.second == name; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::IsStarted
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::IsStarted (const std::string & name) const
{
    return FindLink (name) != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::GetSession
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkSession * CassoLinkConnections::GetSession (const std::string & name)
{
    Link  * link = FindLink (name);



    return link != nullptr ? link->session.get() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::BuildTreeEntries
//
//  A drive's volume comes from its catalog once that has been read: a DOS
//  3.3 volume by its number, a ProDOS one by its name. A drive whose catalog
//  found no sectors at all is empty.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<LinkTreeEntry> CassoLinkConnections::BuildTreeEntries (bool includeWizard) const
{
    std::vector<LinkTreeEntry>   entries;
    std::wstring                 pcAddress;
    std::lock_guard<std::mutex>  lock (m_lock);



    for (const CassoLinkSettings & settings : m_links)
    {
        LinkTreeEntry  entry;
        auto           found = std::find_if (m_started.begin(), m_started.end(), [&settings] (const std::unique_ptr<Link> & link) { return link->settings.name == settings.name; });



        if (settings.transport == LinkTransport::AdtProUdp && pcAddress.empty() && m_pcAddresses)
        {
            std::vector<std::wstring>  addresses = m_pcAddresses();



            pcAddress = addresses.empty() ? std::wstring() : addresses.front();
        }

        //  The wizard's connection isn't in the tree until it is saved.
        if (!includeWizard && IsWizardLink (settings.name))
        {
            continue;
        }

        entry.name   = TextEncoding::NarrowToWide (settings.name);
        entry.label  = CassoLinkConnectionText::DescribeName (settings, std::wstring());
        entry.folder = settings.IsAdtProServer() ? settings.folder : std::wstring();

        if (found == m_started.end())
        {
            auto  heldFor = m_heldFor.find (settings.name);

            entry.status = heldFor != m_heldFor.end()          ? std::format (L"{} is disconnected because {} is using its port.", entry.name, TextEncoding::NarrowToWide (heldFor->second))
                         : m_held.contains (settings.name)     ? std::format (L"{} is disconnected.", entry.name)
                                                           : CassoLinkConnectionText::DescribeState (LinkState::Closed, settings, CassoLinkShimBuilder::GetPcName());
        }
        else
        {
            LinkState  state = (*found)->session->GetState();

            std::string  failure = (*found)->session->GetOpenFailure();

            entry.replying = state == LinkState::Ready || state == LinkState::Busy;
            entry.label    = CassoLinkConnectionText::DescribeName (settings, entry.replying ? (*found)->session->GetPort() : std::wstring());
            entry.transferring = (*found)->sink->IsTransferring ((*found)->session->IsServingAdtPro());
            entry.fullSending  = (*found)->sink->IsFullSending();
            entry.model    = entry.replying ? (*found)->session->GetModelName() : std::wstring();
            entry.status   = failure.empty() ? CassoLinkConnectionText::DescribeState (state, settings, CassoLinkShimBuilder::GetPcName(),
                                                                                                 (*found)->session->IsServingVirtualDrives(), (*found)->session->GetModelName(), pcAddress)
                                             : TextEncoding::NarrowToWide (failure);
        }

        AddFirewall (settings, entry);

        if (found == m_started.end())
        {
            entries.push_back (entry);
            continue;
        }

        Byte  map = (*found)->session->GetDriveMap();

        for (int drive = 1; entry.replying && drive <= CassoLinkSessionTypes::kDriveCount; drive++)
        {
            LinkTreeEntry::Drive             row;
            std::string                      key     = MakeKey (drive, std::string(), false);
            auto                             request = (*found)->requests.find (key);
            std::shared_ptr<LinkOperation>   catalog = (request != (*found)->requests.end()) ? request->second : nullptr;

            if ((map & (1 << (drive - 1))) == 0)
            {
                continue;
            }

            row.slot  = 6;
            row.drive = drive;

            //  While a drive is read again, its row has the listing before,
            //  so the node stays in the tree.
            if (catalog == nullptr || catalog->state == LinkOperationState::Queued || catalog->state == LinkOperationState::Running)
            {
                entry.probing = true;
                catalog       = (*found)->shown.contains (key) ? (*found)->shown.at (key) : nullptr;

                if (catalog == nullptr)
                {
                    continue;
                }
            }

            if (catalog->state == LinkOperationState::Done)
            {
                const VolumeListing  & listing = catalog->listing;

                row.volume = (catalog->volumeKind == VolumeKind::Pascal)    ? TextEncoding::NarrowToWide (listing.volumeName) + L":"
                           : (catalog->volumeKind == VolumeKind::Cpm)       ? std::wstring (L"CP/M")
                           : (catalog->volumeKind == VolumeKind::Gutenberg) ? TextEncoding::NarrowToWide (listing.volumeName)
                           : (catalog->volumeKind == VolumeKind::Rdos)      ? std::wstring (L"RDOS")
                           : listing.hasVolumeName                                  ? L"/" + TextEncoding::NarrowToWide (listing.volumeName)
                           : listing.hasVolumeNumber                                ? std::format (L"{} volume {}", listing.isDos32 ? L"DOS 3.2" : L"DOS 3.3", listing.volumeNumber)
                                                                                    : std::wstring();

                for (const FileEntry & entry : listing.entries)
                {
                    if (entry.isDirectory)
                    {
                        row.folders.push_back (TextEncoding::NarrowToWide (entry.name));
                    }
                }
            }
            else if (catalog->state == LinkOperationState::Failed)
            {
                row.empty          = catalog->result == HRESULT_FROM_WIN32 (ERROR_SECTOR_NOT_FOUND);
                row.thirteenSector = catalog->result == CassoLinkSession::kThirteenSectorDisk;
            }

            entry.drives.push_back (row);
        }

        if (entry.replying)
        {
            AddBlockDevices (**found, entry);
            MarkInternalDrive (entry);
        }

        if (entry.probing && entry.drives.empty())
        {
            entry.status = std::format (L"Reading the drives on {}...", entry.model.empty() ? std::wstring (L"the computer") : L"the " + entry.model);
        }

        entries.push_back (entry);
    }

    return entries;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::TryGetListing
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::TryGetListing (const std::string & name, int drive, const std::string & directory,
                                          VolumeListing & outListing, VolumeKind & outKind, HRESULT & outResult, std::string & outMessage,
                                          bool * outKept)
{
    std::shared_ptr<LinkOperation>  operation;
    std::string                     key     = MakeKey (drive, directory, false);
    bool                            arrived = TryGetResult (name, drive, key, LinkOperationKind::Enumerate, directory, operation);



    if (outKept != nullptr)
    {
        *outKept = false;
    }

    //  While a listing is read again, the one before it is listed, so the
    //  rows stay in place rather than empty and refill.
    if (!arrived)
    {
        std::lock_guard<std::mutex>  lock (m_lock);

        for (const std::unique_ptr<Link> & link : m_started)
        {
            if (link->settings.name == name && link->shown.contains (key))
            {
                operation = link->shown.at (key);
                arrived   = true;

                if (outKept != nullptr)
                {
                    *outKept = true;
                }
            }
        }
    }

    if (arrived)
    {
        outListing = operation->listing;
        outKind    = operation->volumeKind;
        outResult  = operation->result;
        outMessage = operation->message;
    }

    return arrived;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::TryGetFile
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::TryGetFile (const std::string & name, int drive, const std::string & path,
                                       FilePayload & outPayload, HRESULT & outResult, std::string & outMessage)
{
    std::shared_ptr<LinkOperation>  operation;
    bool                            arrived = TryGetResult (name, drive, MakeKey (drive, path, true), LinkOperationKind::ReadFile, path, operation);



    if (arrived)
    {
        outPayload = operation->file;
        outResult  = operation->result;
        outMessage = operation->message;
    }

    return arrived;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::Submit
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkConnections::Submit (const std::string & name, const Queuer & queue, Completion completion)
{
    HRESULT  hr      = S_OK;
    Link   * link    = nullptr;
    bool     started = false;



    if (!IsStarted (name))
    {
        hr = StartIfFree (name);
        CHR (hr);
    }

    link    = FindLink (name);
    started = link != nullptr;
    CBREx (started, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    {
        std::lock_guard<std::mutex>  lock (m_lock);

        m_jobs.push_back (Job { name, queue (*link->session), std::move (completion) });
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::RunCompletions
//
//  The finished jobs are taken under the lock and completed outside it, as a
//  completion may queue more.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> CassoLinkConnections::RunCompletions()
{
    std::vector<Job>           finished;
    std::vector<std::wstring>  messages;



    {
        std::lock_guard<std::mutex>  lock (m_lock);

        for (auto job = m_jobs.begin(); job != m_jobs.end(); )
        {
            LinkOperationState  state = job->operation->state;

            if (state == LinkOperationState::Queued || state == LinkOperationState::Running)
            {
                job++;
                continue;
            }

            finished.push_back (std::move (*job));
            job = m_jobs.erase (job);
        }
    }

    for (const Job & job : finished)
    {
        std::wstring  message = job.completion ? job.completion (*job.operation) : std::wstring();
        bool          quiet   = TryNoteQuietWrite (job);

        if (!message.empty() && !quiet)
        {
            messages.push_back (message);
        }
    }

    return messages;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::TryNoteQuietWrite
//
//  A finished disk write on a connection set by SetQuietWrite: its result
//  recorded for GetWriteProgress, with the failure described as a
//  completion would describe it. True when it was recorded.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::TryNoteQuietWrite (const Job & job)
{
    std::lock_guard<std::mutex>  lock (m_lock);
    bool                         quiet  = job.operation->kind == LinkOperationKind::WriteDisk && m_quietWrites.contains (job.link);
    bool                         failed = FAILED (job.operation->result);
    LinkWriteProgress            result;



    if (quiet)
    {
        result.progress = failed ? (job.operation->progress / 100.0) : 1.0;
        result.state    = failed ? LinkWriteProgress::State::Failed : LinkWriteProgress::State::Done;
        result.message  = failed ? CassoLinkConnectionText::DescribeFailure (*job.operation) : std::wstring();

        m_writes[job.link] = result;
        m_quietWrites.erase (job.link);
    }

    return quiet;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::SetQuietWrite
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::SetQuietWrite (const std::string & name)
{
    std::lock_guard<std::mutex>  lock (m_lock);



    m_quietWrites.insert (name);
    m_writes.erase (name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::FailWrite
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::FailWrite (const std::string & name, const std::wstring & message)
{
    std::lock_guard<std::mutex>  lock (m_lock);
    LinkWriteProgress            result;



    result.state   = LinkWriteProgress::State::Failed;
    result.message = message;

    m_writes[name] = result;
    m_quietWrites.erase (name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::GetWriteProgress
//
//  A quiet write still pending is running; otherwise the last result, or
//  State::None.
//
////////////////////////////////////////////////////////////////////////////////

LinkWriteProgress CassoLinkConnections::GetWriteProgress (const std::string & name) const
{
    std::lock_guard<std::mutex>  lock (m_lock);
    LinkWriteProgress            result;
    auto                         pending = std::find_if (m_jobs.begin(), m_jobs.end(), [&name] (const Job & job) { return job.link == name && job.operation->kind == LinkOperationKind::WriteDisk; });
    auto                         written = m_writes.find (name);



    if (pending != m_jobs.end() && m_quietWrites.contains (name))
    {
        result.progress = pending->operation->progress / 100.0;
        result.state    = LinkWriteProgress::State::Running;
    }
    else if (written != m_writes.end())
    {
        result = written->second;
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::GetPendingJobs
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::shared_ptr<LinkOperation>> CassoLinkConnections::GetPendingJobs() const
{
    std::vector<std::shared_ptr<LinkOperation>>  pending;
    std::lock_guard<std::mutex>                  lock (m_lock);



    for (const Job & job : m_jobs)
    {
        LinkOperationState  state = job.operation->state;

        if (state == LinkOperationState::Queued || state == LinkOperationState::Running)
        {
            pending.push_back (job.operation);
        }
    }

    return pending;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::GetPendingJobsByLink
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::pair<std::string, std::shared_ptr<LinkOperation>>> CassoLinkConnections::GetPendingJobsByLink() const
{
    std::vector<std::pair<std::string, std::shared_ptr<LinkOperation>>>  pending;
    std::lock_guard<std::mutex>                                          lock (m_lock);



    for (const Job & job : m_jobs)
    {
        LinkOperationState  state = job.operation->state;

        if (state == LinkOperationState::Queued || state == LinkOperationState::Running)
        {
            pending.push_back ({ job.link, job.operation });
        }
    }

    return pending;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::IsAnyTransferring
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::IsAnyTransferring() const
{
    std::lock_guard<std::mutex>  lock (m_lock);



    return std::any_of (m_started.begin(), m_started.end(), [] (const std::unique_ptr<Link> & link)
    {
        return link->session != nullptr && link->sink->IsTransferring (link->session->IsServingAdtPro());
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::IsAnyBusy
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::IsAnyBusy() const
{
    std::lock_guard<std::mutex>  lock (m_lock);
    bool                         jobs  = std::any_of (m_jobs.begin(), m_jobs.end(), [] (const Job & job)
    {
        return job.operation->state == LinkOperationState::Queued || job.operation->state == LinkOperationState::Running;
    });
    bool                         links = std::any_of (m_started.begin(), m_started.end(), [] (const std::unique_ptr<Link> & link)
    {
        return link->session != nullptr && (link->sink->IsFullSending() || link->sink->IsTransferring (link->session->IsServingAdtPro()));
    });



    return jobs || links;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::IsWritingDisk
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::IsWritingDisk (const std::string & name, int drive) const
{
    std::lock_guard<std::mutex>  lock (m_lock);



    return std::any_of (m_jobs.begin(), m_jobs.end(), [&] (const Job & job)
    {
        LinkOperationState  state = job.operation->state;

        return job.link == name && job.operation->kind == LinkOperationKind::WriteDisk && job.operation->drive == drive
            && (state == LinkOperationState::Queued || state == LinkOperationState::Running);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::IsDriveBusy
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::IsDriveBusy (const std::string & name, int drive) const
{
    std::lock_guard<std::mutex>  lock (m_lock);
    auto                         found = std::find_if (m_started.begin(), m_started.end(), [&name] (const std::unique_ptr<Link> & link) { return link->settings.name == name; });



    if (found != m_started.end() && (*found)->session != nullptr && (*found)->session->IsFullSendRunning())
    {
        return true;
    }

    return std::any_of (m_jobs.begin(), m_jobs.end(), [&] (const Job & job)
    {
        LinkOperationState  state = job.operation->state;

        return job.link == name && job.operation->drive == drive && (state == LinkOperationState::Queued || state == LinkOperationState::Running);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::WaitForFile
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkConnections::WaitForFile (const std::string & name, int drive, const std::string & path, DWORD timeoutMs, const std::function<void (DWORD)> & pause,
                                           FilePayload & outPayload)
{
    HRESULT      hr      = S_OK;
    std::string  message;
    auto         until   = std::chrono::steady_clock::now() + std::chrono::milliseconds (timeoutMs);
    bool         arrived = false;



    while (!arrived && std::chrono::steady_clock::now() < until)
    {
        arrived = TryGetFile (name, drive, path, outPayload, hr, message);

        if (!arrived)
        {
            pause (kWaitPollMs);
        }
    }

    CBREx (arrived, HRESULT_FROM_WIN32 (ERROR_TIMEOUT));
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::SetChosenKind
//
//  The drive's catalog is read again by the next listing.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::SetChosenKind (const std::string & name, int drive, VolumeKind kind)
{
    //  FindLink locks m_lock, which isn't recursive.
    Link  * link = FindLink (name);



    if (link != nullptr && link->session != nullptr)
    {
        link->session->SetChosenKind (drive, kind);
    }

    Invalidate (name, drive);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::GetChosenKind
//
////////////////////////////////////////////////////////////////////////////////

VolumeKind CassoLinkConnections::GetChosenKind (const std::string & name, int drive) const
{
    //  FindLink locks m_lock, which isn't recursive.
    const Link  * link = FindLink (name);



    return (link != nullptr && link->session != nullptr) ? link->session->GetChosenKind (drive) : VolumeKind::Unknown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::Invalidate
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::Invalidate (const std::string & name, int drive)
{
    std::lock_guard<std::mutex>  lock (m_lock);
    std::string                  prefix = std::format ("{}|", drive);



    for (std::unique_ptr<Link> & link : m_started)
    {
        if (link->settings.name == name)
        {
            //  Copy a failed read too, so an empty drive's row stays in the tree
            //  while the drive is read again.
            for (const auto & request : link->requests)
            {
                LinkOperationState  state  = request.second->state;
                bool                listed = request.second->kind == LinkOperationKind::Enumerate
                                             && ((state == LinkOperationState::Done && SUCCEEDED (request.second->result)) || state == LinkOperationState::Failed);

                if (request.first.starts_with (prefix) && listed)
                {
                    link->shown[request.first] = request.second;
                }
            }

            std::erase_if (link->requests, [&prefix] (const auto & request)
            {
                LinkOperationState  state = request.second->state;

                return request.first.starts_with (prefix) && state != LinkOperationState::Queued && state != LinkOperationState::Running;
            });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::RemoveListed
//
//  An entry deleted from a drive is removed from its directory's listing,
//  before the drive is read again.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::RemoveListed (const std::string & name, int drive, const std::string & directory, const std::string & entry)
{
    std::lock_guard<std::mutex>  lock (m_lock);
    std::string                  key  = MakeKey (drive, directory, false);



    for (const std::unique_ptr<Link> & link : m_started)
    {
        for (auto * lists : { &link->shown, &link->requests })
        {
            auto  found = lists->find (key);

            if (link->settings.name == name && found != lists->end() && found->second->state == LinkOperationState::Done)
            {
                std::erase_if (found->second->listing.entries, [&entry] (const FileEntry & each) { return each.name == entry; });
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::TakeChanged
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::TakeChanged()
{
    return m_changed.exchange (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::Sink::OnStateChanged
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::Sink::OnStateChanged (LinkState)
{
    m_owner.Notify();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::Sink::OnProgress
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::Sink::OnProgress (const std::shared_ptr<LinkOperation> & operation)
{
    m_lastProgress = GetTickCount64();
    m_fullSending  = operation != nullptr && operation->kind == LinkOperationKind::FullSend;

    m_owner.Notify();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::Sink::IsTransferring
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::Sink::IsTransferring (bool serving) const
{
    ULONGLONG  now = GetTickCount64();



    return now - m_lastProgress < kTransferWindowMs || (serving && now - m_lastActivity < kTransferWindowMs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::Sink::IsFullSending
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::Sink::IsFullSending() const
{
    return m_fullSending && GetTickCount64() - m_lastProgress < kTransferWindowMs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::SetVerifyDefaults
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::SetVerifyDefaults (bool reads, bool writes, bool autoReads)
{
    std::lock_guard<std::mutex>  lock (m_lock);



    m_verifyReads  = reads;
    m_verifyWrites = writes;
    m_autoVerify   = autoReads;

    for (const std::unique_ptr<Link> & link : m_started)
    {
        ApplyVerify (*link);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::ApplyVerify
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::ApplyVerify (Link & link) const
{
    int  choice = link.settings.verify;



    link.session->SetVerifySettings (choice == CassoLinkSettings::kVerifyOn || (choice == CassoLinkSettings::kVerifyDefault && m_verifyReads),
                                     choice == CassoLinkSettings::kVerifyOn || (choice == CassoLinkSettings::kVerifyDefault && m_verifyWrites),
                                     choice != CassoLinkSettings::kVerifyOff && m_autoVerify);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::NoteBoot
//
//  The lock is taken for the whole call, as the thread that booted the image
//  isn't the one that starts and stops connections.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::NoteBoot (const std::string & link, const std::string & file, const std::string & boot, const std::string & text, const std::string & renamedTo, const std::string & fsCheck)
{
    Activity  entry;



    GetLocalTime (&entry.time);
    entry.connection = TextEncoding::NarrowToWide (link);
    entry.text       = TextEncoding::NarrowToWide (text);

    m_logFile.Append (link, CassoLinkLogFile::kActivity, text);

    {
        std::lock_guard<std::mutex>  lock (m_lock);
        auto                         found = std::find_if (m_started.begin(), m_started.end(), [&link] (const std::unique_ptr<Link> & each) { return each->settings.name == link; });

        if (found != m_started.end() && (*found)->session != nullptr)
        {
            (*found)->session->NoteBoot (file, boot, text, renamedTo, fsCheck);
        }

        m_activity.push_back (std::move (entry));

        while (m_activity.size() > kLogLength)
        {
            m_activity.pop_front();
        }
    }

    Notify();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::Sink::OnOperationQueued
//
//  A job with no completion: the session's result is in the activity log, as
//  the user is at the Apple.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::Sink::OnOperationQueued (const std::shared_ptr<LinkOperation> & operation)
{
    {
        std::lock_guard<std::mutex>  lock (m_owner.m_lock);

        m_owner.m_jobs.push_back (Job { m_name, operation, nullptr });
    }

    m_owner.Notify();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::Sink::OnDone
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::Sink::OnDone (const std::shared_ptr<LinkOperation> & operation)
{
    //  An operation blocked while a Full Send runs never ran, so the Full
    //  Send goes on.
    if (!operation || !operation->isBlocked)
    {
        m_lastProgress = 0;
        m_fullSending  = false;
    }

    m_owner.Notify();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::Sink::OnActivity
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::Sink::OnActivity (const std::string & text)
{
    m_lastActivity = GetTickCount64();

    Log (Activity(), text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::Sink::OnTrace
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::Sink::OnTrace (bool sent, const std::string & text)
{
    m_owner.m_logFile.Append (m_name, sent ? CassoLinkLogFile::kSent : CassoLinkLogFile::kReceived, text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::Sink::OnThroughput
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::Sink::OnThroughput (const std::string & text)
{
    m_owner.m_logFile.Append (m_name, CassoLinkLogFile::kActivity, text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::Sink::OnFinished
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::Sink::OnFinished (const LinkOperation & operation, const std::string & text)
{
    Activity  entry;



    entry.started   = operation.started;
    entry.operation = true;

    Log (std::move (entry), text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::Sink::OnAdtProSend
//
//  Only a Get of the offered file is recorded; ADTPro's client may read any
//  other file in the served folder too. The offer is done once the client
//  acknowledges the last block, not when the last block is sent: the client
//  writes its buffered blocks first.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::Sink::OnAdtProSend (const std::string & fileName, int blocksSent, int totalBlocks, bool isComplete)
{
    {
        std::lock_guard<std::mutex>  lock (m_owner.m_lock);
        auto                         found   = m_owner.m_offers.find (m_name);
        bool                         offered = found != m_owner.m_offers.end() && _stricmp (found->second.fileName.c_str(), fileName.c_str()) == 0;

        if (offered)
        {
            found->second.blocksSent  = blocksSent;
            found->second.totalBlocks = totalBlocks;
            found->second.isDone      = isComplete;
        }
    }

    m_owner.Notify();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::Sink::OnReceived
//
//  Counted only while a disk is offered on the connection, from the offer
//  on.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::Sink::OnReceived (size_t bytes, size_t requests)
{
    std::lock_guard<std::mutex>  lock (m_owner.m_lock);
    auto                         found = m_owner.m_offers.find (m_name);



    if (found != m_owner.m_offers.end())
    {
        found->second.bytesReceived    += bytes;
        found->second.requestsReceived += requests;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::Sink::Log
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::Sink::Log (Activity entry, const std::string & text)
{
    GetLocalTime (&entry.time);
    entry.connection = TextEncoding::NarrowToWide (m_name);
    entry.text       = TextEncoding::NarrowToWide (text);

    m_owner.m_logFile.Append (m_name, CassoLinkLogFile::kActivity, text);

    {
        std::lock_guard<std::mutex>  lock (m_owner.m_lock);

        m_owner.m_activity.push_back (std::move (entry));

        while (m_owner.m_activity.size() > kLogLength)
        {
            m_owner.m_activity.pop_front();
        }
    }

    m_owner.Notify();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::GetActivity
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CassoLinkConnections::Activity> CassoLinkConnections::GetActivity() const
{
    std::lock_guard<std::mutex>  lock (m_lock);



    return std::vector<Activity> (m_activity.begin(), m_activity.end());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::MakeKey
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkConnections::MakeKey (int drive, const std::string & path, bool file)
{
    return std::format ("{}|{}|{}", drive, file ? "file" : "dir", path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::FindLink
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkConnections::Link * CassoLinkConnections::FindLink (const std::string & name)
{
    std::lock_guard<std::mutex>  lock (m_lock);
    auto                         found = std::find_if (m_started.begin(), m_started.end(), [&name] (const std::unique_ptr<Link> & link) { return link->settings.name == name; });



    return found != m_started.end() ? found->get() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::FindLink
//
////////////////////////////////////////////////////////////////////////////////

const CassoLinkConnections::Link * CassoLinkConnections::FindLink (const std::string & name) const
{
    std::lock_guard<std::mutex>  lock (m_lock);
    auto                         found = std::find_if (m_started.begin(), m_started.end(), [&name] (const std::unique_ptr<Link> & link) { return link->settings.name == name; });



    return found != m_started.end() ? found->get() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::TryGetResult
//
//  The operation under the key once it is done; false while it is queued or
//  running, and on the first request for it, when it is queued, the link
//  started first if it was not.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::TryGetResult (const std::string & name, int drive, const std::string & key, LinkOperationKind kind,
                                         const std::string & path, std::shared_ptr<LinkOperation> & outOperation)
{
    HRESULT   hr      = S_OK;
    Link    * link    = nullptr;
    FilePath  target  = path.empty() ? FilePath() : FilePath::Parse (path);
    bool      arrived = false;



    if (IsHeld (name))
    {
        outOperation          = std::make_shared<LinkOperation>();
        outOperation->result  = HRESULT_FROM_WIN32 (ERROR_NOT_CONNECTED);
        outOperation->message = "The connection is disconnected.";
        return true;
    }

    if (!IsStarted (name))
    {
        hr = StartIfFree (name);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    link = FindLink (name);

    if (link == nullptr)
    {
        outOperation          = std::make_shared<LinkOperation>();
        outOperation->result  = HRESULT_FROM_WIN32 (ERROR_NOT_FOUND);
        outOperation->message = "CassoLink could not be started.";
        return true;
    }

    std::lock_guard<std::mutex>  lock (m_lock);
    auto                         found = link->requests.find (key);

    if (found != link->requests.end())
    {
        LinkOperationState  state = found->second->state;

        arrived      = state != LinkOperationState::Queued && state != LinkOperationState::Running;
        outOperation = found->second;
    }
    else
    {
        link->requests[key] = (kind == LinkOperationKind::Enumerate) ? link->session->Enumerate (drive, target)
                                                                     : link->session->ReadFile (drive, target);
    }

    return arrived;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::Notify
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::Notify()
{
    m_changed = true;

    if (m_hwnd != nullptr)
    {
        PostMessageW (m_hwnd, m_message, 0, 0);
    }
}
