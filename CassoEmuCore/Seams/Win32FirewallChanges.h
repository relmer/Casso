#pragma once

#include "Pch.h"

#include "Seams/INetworkChanges.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Win32FirewallChanges
//
//  INetworkChanges for the firewall's verdicts: a count that changes with
//  the PC's addresses and interfaces, a network's category or connectivity,
//  and any change to Windows Firewall's settings or rules. A worker thread
//  waits on the firewall's registry key, where every rule and setting is
//  stored however it was changed, and receives the network list's events in
//  a multithreaded apartment. A notification that can't be set up never
//  changes the count.
//
////////////////////////////////////////////////////////////////////////////////

class Win32FirewallChanges : public INetworkChanges
{
public:
    explicit Win32FirewallChanges (const INetworkChanges & network);
    ~Win32FirewallChanges () override;

    uint32_t  GetChangeCount () const override { return m_network.GetChangeCount() + m_changes; }

private:
    class NetworkEvents;

    void  Watch ();

    static constexpr const wchar_t  * s_kFirewallKey = L"SYSTEM\\CurrentControlSet\\Services\\SharedAccess\\Parameters\\FirewallPolicy";

    const INetworkChanges  & m_network;
    HANDLE                   m_stop    = nullptr;
    std::thread              m_thread;
    std::atomic<uint32_t>    m_changes { 0 };
};
