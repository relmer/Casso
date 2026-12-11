#include "Pch.h"

#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/CassoLinkConnectionText.h"
#include "Net/FirewallMonitor.h"
#include "Net/FirewallText.h"
#include "Seams/ILinkAnnouncements.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::ApplyFirewall
//
//  A Wi-Fi modem whose port the gate did not admit opens on its session's next attempt.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::ApplyFirewall()
{
    if (m_firewall != nullptr)
    {
        m_gate.Set (m_firewall->GetSnapshot(), m_firewall->GetProgram());
    }

    ApplyListening();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::ApplyListening
//
//  With the port bound by another program without reuse, no Apple is listed
//  from an announcement; nothing else depends on them.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::ApplyListening()
{
    HRESULT  hr = S_OK;



    if (m_announcements != nullptr)
    {
        hr = m_announcements->SetListening (IsSearching() && IsAnnounceAdmitted());
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::IsAnnounceAdmitted
//
//  Until the firewall is read, nothing is known to admit the port.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::IsAnnounceAdmitted() const
{
    return m_firewall == nullptr || (m_firewall->GetVersion() != 0 && m_firewall->Check (HostSocketKind::Udp, LinkProgram::kAnnouncePort).IsAdmitted());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::IsSearching
//
//  A saved search, or the wizard's connection set as a search.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::IsSearching() const
{
    bool  saved  = std::any_of (m_saved.begin(), m_saved.end(), [] (const CassoLinkSettings & settings) { return settings.IsSearch(); });
    bool  wizard = m_wizard.has_value() && m_wizard->IsSearch();



    return saved || wizard;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::GetInboundPort
//
//  A search listens for announcements on UDP, a Wi-Fi modem connects in on
//  TCP, and ADTPro's Ethernet client sends to its server's UDP port.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnections::GetInboundPort (const CassoLinkSettings & settings, FirewallPort & outPort)
{
    bool  inbound = true;



    if (settings.IsSearch())
    {
        outPort = { HostSocketKind::Udp, LinkProgram::kAnnouncePort };
    }
    else if (settings.transport == LinkTransport::WifiModem)
    {
        outPort = { HostSocketKind::Tcp, CassoLinkSettings::kModemPort };
    }
    else if (settings.transport == LinkTransport::AdtProUdp)
    {
        outPort = { HostSocketKind::Udp, CassoLinkSettings::kAdtProUdpPort };
    }
    else
    {
        inbound = false;
    }

    return inbound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::AddFirewall
//
//  The cause replaces the connection's state in the list, since none of the
//  state's instructions can work until the port is allowed.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::AddFirewall (const CassoLinkSettings & settings, LinkTreeEntry & entry) const
{
    FirewallPort     port;
    FirewallVerdict  verdict;



    if (m_firewall == nullptr || !GetInboundPort (settings, port))
    {
        return;
    }

    verdict = m_firewall->Check (port.protocol, port.port);

    if (verdict.IsAdmitted())
    {
        return;
    }

    entry.firewall       = FirewallText::DescribeBlocked (kFirewallTitle, { port });
    entry.firewallPublic = verdict.IsOnPublic();
    entry.status         = std::format (L"{}{}{}", entry.firewall, entry.firewallPublic ? L" " : L"",
                                        entry.firewallPublic ? FirewallText::kPublicChoice : L"");
}
