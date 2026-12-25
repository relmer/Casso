#include "Pch.h"

#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "Seams/IByteStreamFactory.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::MoveDrives
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::MoveDrives()
{
    if (TryPassDrives())
    {
        Merge();
        StartAnnounced();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::StartAnnounced
//
//  The Apples in announcements, and a wizard's search once it has an address,
//  connected to unless the user disconnected them.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::StartAnnounced()
{
    std::vector<std::string>  discovered;



    for (const CassoLinkSettings & settings : m_links)
    {
        bool  apple = (settings.transport == LinkTransport::Uthernet || settings.transport == LinkTransport::Udp) && !settings.IsSearch()
                   && (IsDiscovered (settings.name) || IsWizardLink (settings.name));

        if (apple && !IsStarted (settings.name) && !IsHeld (settings.name))
        {
            discovered.push_back (settings.name);
        }
    }

    for (const std::string & name : discovered)
    {
        HRESULT  hr = StartIfFree (name);

        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::IsSavedAddress
//
//  Whether a saved connection has the address in the announcement.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::IsSavedAddress (const LinkAnnouncement & apple) const
{
    LinkTransport  transport = apple.udp ? LinkTransport::Udp : LinkTransport::Uthernet;
    std::string    address   = apple.GetAddressText();



    return std::any_of (m_saved.begin(), m_saved.end(), [&] (const CassoLinkSettings & link)
    {
        return link.transport == transport && link.address == address;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::CanUseDrives
//
//  The virtual drives' driver runs on an Uthernet II and not on the UDP cards.
//  An Apple at a saved connection's address uses that connection's images.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::CanUseDrives (const LinkAnnouncement & apple) const
{
    return !apple.udp && !IsSavedAddress (apple);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::HasOpenLine
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::HasOpenLine (const LinkAnnouncement & apple) const
{
    LinkTransport  transport = apple.udp ? LinkTransport::Udp : LinkTransport::Uthernet;
    std::string    address   = apple.GetAddressText();



    return std::any_of (m_started.begin(), m_started.end(), [&] (const std::unique_ptr<Link> & link)
    {
        return link->settings.transport == transport && link->settings.address == address && link->session->IsLineOpen();
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::FindDriveSearch
//
//  The saved Uthernet II with no address whose drive images are served to an
//  Apple found by its announcement, or null when none has an image.
//
////////////////////////////////////////////////////////////////////////////////

const CassoLinkSettings * CassoLinkConnections::FindDriveSearch() const
{
    auto  found = std::find_if (m_saved.begin(), m_saved.end(), [] (const CassoLinkSettings & settings)
    {
        return settings.transport == LinkTransport::Uthernet && settings.IsSearch() && settings.virtualDrives != VirtualDriveSettings();
    });



    return (found != m_saved.end()) ? &*found : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::ChooseDriveApple
//
//  The first Apple found gets the drive images. When images are added to a
//  search whose Apples are listed already, that is the first one with an open
//  connection, as the list includes Apples turned off since.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::ChooseDriveApple()
{
    auto  found = m_announced.end();



    if (FindDriveSearch() == nullptr)
    {
        m_driveApple.reset();
        m_nextApple.reset();
    }
    else if (!m_driveApple.has_value())
    {
        found = std::find_if (m_announced.begin(), m_announced.end(), [this] (const LinkAnnouncement & apple) { return CanUseDrives (apple) && HasOpenLine (apple); });

        if (found == m_announced.end())
        {
            found = std::find_if (m_announced.begin(), m_announced.end(), [this] (const LinkAnnouncement & apple) { return CanUseDrives (apple); });
        }

        if (found != m_announced.end())
        {
            m_driveApple = found->mac;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::GetDriveAddress
//
//  The address of the Apple with the drive images, or empty for none. An
//  emulated Apple that reboots has a new MAC address and the same address, so
//  one address can be in the list twice, and its connection is found by the
//  address.
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkConnections::GetDriveAddress() const
{
    auto  found = std::find_if (m_announced.begin(), m_announced.end(), [this] (const LinkAnnouncement & apple) { return m_driveApple == apple.mac; });



    return (found != m_announced.end()) ? found->GetAddressText() : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::NoteNewApples
//
//  An Apple in the list now and not in `before`, or at a new address, was just
//  found. When it is the one with the drive images, no other is next.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::NoteNewApples (const std::vector<LinkAnnouncement> & before)
{
    bool  isBack = false;



    for (const LinkAnnouncement & apple : m_announced)
    {
        bool  isNew = std::find (before.begin(), before.end(), apple) == before.end();

        if (isNew && m_driveApple == apple.mac)
        {
            isBack = true;
        }
        else if (isNew && m_driveApple.has_value() && CanUseDrives (apple))
        {
            m_nextApple   = apple.mac;
            m_nextAppleMs = m_factory.GetTickMs();
        }
    }

    if (isBack)
    {
        m_nextApple.reset();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::TryPassDrives
//
//  True when the drive images are now another Apple's. They move only when the
//  connection to the Apple that has them is closed and another Apple is found,
//  so the same Apple is served again after a dropped connection.
//
//  An Apple that reboots has a new MAC address, and is usually found before the
//  connection to its old address closes, as TCP sends to an address with no
//  reply for some time. An Apple found within kNextAppleMs before that close
//  gets the images too. One found earlier than that is connected and idle, and
//  doesn't get them each time the other's connection drops.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::TryPassDrives()
{
    static constexpr uint64_t  kNextAppleMs = 60'000;



    auto  current = std::find_if (m_announced.begin(), m_announced.end(), [this] (const LinkAnnouncement & apple) { return m_driveApple == apple.mac; });
    bool  isOpen  = current != m_announced.end() && HasOpenLine (*current);
    bool  isDue   = m_nextApple.has_value() && !isOpen && m_factory.GetTickMs() - m_nextAppleMs <= kNextAppleMs;



    if (isDue)
    {
        m_driveApple = m_nextApple;
        m_nextApple.reset();
    }

    return isDue;
}
