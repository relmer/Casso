#include "Pch.h"

#include "Seams/Win32FirewallChanges.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Win32FirewallChanges::NetworkEvents
//
//  The network list's events, each counted as a change. They arrive on
//  threads from the apartment's RPC pool.
//
////////////////////////////////////////////////////////////////////////////////

class Win32FirewallChanges::NetworkEvents : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, INetworkEvents>
{
public:
    explicit NetworkEvents (std::atomic<uint32_t> & changes) : m_changes (changes) {}

    IFACEMETHODIMP  NetworkAdded               (GUID network) override                                         { (void) network; m_changes++; return S_OK; }
    IFACEMETHODIMP  NetworkDeleted             (GUID network) override                                         { (void) network; m_changes++; return S_OK; }
    IFACEMETHODIMP  NetworkConnectivityChanged (GUID network, NLM_CONNECTIVITY connectivity) override          { (void) network; (void) connectivity; m_changes++; return S_OK; }
    IFACEMETHODIMP  NetworkPropertyChanged     (GUID network, NLM_NETWORK_PROPERTY_CHANGE change) override     { (void) network; (void) change; m_changes++; return S_OK; }

private:
    std::atomic<uint32_t>  & m_changes;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Win32FirewallChanges::Win32FirewallChanges
//
////////////////////////////////////////////////////////////////////////////////

Win32FirewallChanges::Win32FirewallChanges (const INetworkChanges & network) :
    m_network (network)
{
    m_stop = CreateEventW (nullptr, TRUE, FALSE, nullptr);

    if (m_stop != nullptr)
    {
        m_thread = std::thread ([this] { Watch(); });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32FirewallChanges::~Win32FirewallChanges
//
////////////////////////////////////////////////////////////////////////////////

Win32FirewallChanges::~Win32FirewallChanges()
{
    if (m_thread.joinable())
    {
        SetEvent (m_stop);
        m_thread.join();
    }

    if (m_stop != nullptr)
    {
        CloseHandle (m_stop);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32FirewallChanges::Watch
//
//  The worker thread: the network list's events advised, then the registry
//  key's notification armed again after each change until the stop event
//  is set.
//
////////////////////////////////////////////////////////////////////////////////

void Win32FirewallChanges::Watch()
{
    HRESULT                                            hrCom     = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
    HRESULT                                            hr        = S_OK;
    Microsoft::WRL::ComPtr<INetworkListManager>        manager;
    Microsoft::WRL::ComPtr<IConnectionPointContainer>  container;
    Microsoft::WRL::ComPtr<IConnectionPoint>           point;
    Microsoft::WRL::ComPtr<NetworkEvents>              sink;
    DWORD                                              cookie    = 0;
    HKEY                                               key       = nullptr;
    HANDLE                                             changed   = CreateEventW (nullptr, FALSE, FALSE, nullptr);
    HANDLE                                             waits[2]  = { m_stop, changed };
    bool                                               isArmed   = false;



    if (SUCCEEDED (hrCom))
    {
        sink = Microsoft::WRL::Make<NetworkEvents> (m_changes);
        hr   = (sink != nullptr) ? CoCreateInstance (CLSID_NetworkListManager, nullptr, CLSCTX_ALL, IID_PPV_ARGS (&manager)) : E_OUTOFMEMORY;
        hr   = SUCCEEDED (hr) ? manager.As (&container) : hr;
        hr   = SUCCEEDED (hr) ? container->FindConnectionPoint (IID_INetworkEvents, &point) : hr;
        hr   = SUCCEEDED (hr) ? point->Advise (sink.Get(), &cookie) : hr;

        if (FAILED (hr))
        {
            point.Reset();
        }
    }

    if (changed != nullptr && RegOpenKeyExW (HKEY_LOCAL_MACHINE, s_kFirewallKey, 0, KEY_NOTIFY, &key) != ERROR_SUCCESS)
    {
        key = nullptr;
    }

    for (;;)
    {
        isArmed = key != nullptr && RegNotifyChangeKeyValue (key, TRUE, REG_NOTIFY_CHANGE_NAME | REG_NOTIFY_CHANGE_LAST_SET, changed, TRUE) == ERROR_SUCCESS;

        if (WaitForMultipleObjects (isArmed ? 2 : 1, waits, FALSE, INFINITE) != WAIT_OBJECT_0 + 1)
        {
            break;
        }

        m_changes++;
    }

    if (point != nullptr)
    {
        point->Unadvise (cookie);
    }

    if (key != nullptr)
    {
        RegCloseKey (key);
    }

    if (changed != nullptr)
    {
        CloseHandle (changed);
    }

    point.Reset();
    container.Reset();
    manager.Reset();
    sink.Reset();

    if (SUCCEEDED (hrCom))
    {
        CoUninitialize();
    }
}
