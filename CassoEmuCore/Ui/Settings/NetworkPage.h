#pragma once

#include "Pch.h"

#include "Config/NetworkCardSettings.h"
#include "Net/FirewallMonitor.h"

class SettingsPanelState;





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage
//
//  The Uthernet II Ethernet card's settings, shown on the Slots page for the
//  card's slot. Every edit
//  goes into the sheet's SettingsPanelState, so OK saves it with the machine
//  and applies it to the running card, and Cancel discards it.
//
//      * MAC address           (DxuiTextInput, applied once it parses)
//      * LAN access            (DxuiToggle, with a note on each setting)
//      * Port forwarding       (DxuiListView with a remove button on each row, then protocol, ports and Add
//                               under the list's columns)
//
//  The last error is in red text under the MAC address or under the new
//  port forward's fields, and clears on the next valid edit.
//
//  While LAN access is on, a second warning banner above it reports a port
//  forward or a guest's port that Windows Firewall blocks, with Allow, and
//  Make private on a public network, which run the elevated helper.
//
//  A warning banner under the card's description reports a port the running
//  guest cannot listen on, as the infobar over the machine does.
//
////////////////////////////////////////////////////////////////////////////////

class NetworkPage : public DxuiPropertyPage
{
public:

    using GuestPortsFn    = std::function<std::vector<FirewallPort> ()>;
    using ListenProblemFn = std::function<std::wstring ()>;

    explicit NetworkPage (std::wstring title = L"Network");
    ~NetworkPage () override;

    void  SetState     (SettingsPanelState * state);
    void  SetPopupHost (DxuiHwndSource * host);

    //  The firewall's verdicts, and the ports the running guest has open.
    //  Without them, no port is reported blocked.
    void  SetFirewall  (FirewallMonitor * firewall, GuestPortsFn guestPorts);

    //  The sentence for the ports the running guest cannot listen on, empty
    //  when it has none. Without it, none is reported.
    void  SetListenProblem (ListenProblemFn listenProblem);

    //  The ports other computers send to: each port forward's host port, and
    //  each of the guest's, once; none while LAN access is off, since every
    //  one of them is then on the loopback address or drops what arrives
    //  from other computers.
    static std::vector<FirewallPort>  CollectInboundPorts (const NetworkCardSettings & network, const std::vector<FirewallPort> & guestPorts);

    const std::wstring & GetFirewallText () const { return m_firewallBanner.GetText(); }
    bool                 IsFirewallShown () const { return m_firewallBanner.IsVisible(); }
    const std::wstring & GetListenText   () const { return m_listenBanner.GetText(); }
    bool                 IsListenShown   () const { return m_listenBanner.IsVisible(); }

    void  Layout          (const RECT & rect, const DxuiDpiScaler & scaler) override;
    void  Paint           (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse         (const DxuiMouseEvent & ev) override;
    bool  OnDescendantKey (const DxuiKeyEvent & ev) override;
    void  Rebuild         ();

    // The column of each port forward's remove button, at the list's right
    // edge after an empty column that takes the remaining width.
    static constexpr size_t  kFillColumn   = 3;
    static constexpr size_t  kRemoveColumn = 4;

    // The host's label column and control width, so the card's options line
    // up with the other cards'.
    void  SetColumnsPx (int labelPx, int controlPx) { m_labelPx = labelPx; m_controlPx = controlPx; }

    // The label column: the widest one-line label, then the gap before the
    // controls.
    int   GetLabelColumnPx (const DxuiDpiScaler & scaler) const;

    // The narrowest the page's rows can be laid out in with nothing clipped:
    // the MAC row, and the new forward's fields with Add.
    int   GetMinWidthPx    (const DxuiDpiScaler & scaler) const;

    // Called after a banner shows or hides, which changes what Tab reaches.
    void  SetOnLayoutChanged (std::function<void()> fn) { m_onLayoutChanged = std::move (fn); }
    void  SetOnFocusRequest  (std::function<void (IDxuiControl *)> fn) { m_onFocusRequest = std::move (fn); }

    // Called each dialog tick: rebuilds when the staged card changed outside
    // this page (the Machine tab's tree, a machine switch, Cancel).
    void  Sync         ();

    // Rechecks the new forward's port fields, for a test that sets their
    // text directly.
    void  OnPortChanged    ();
    void  UpdateAddEnabled ();

    // Accessors for tests and wiring.
    DxuiTextInput       & GetMacInput       () { return m_mac;     }
    DxuiButton          & GetNewMacButton   () { return m_newMac;  }
    DxuiToggle          & GetLanToggle      () { return m_lan;     }
    DxuiListView        & GetForwardList    () { return m_forwards; }
    DxuiButton          & GetAddButton      () { return m_add;     }
    DxuiTextInput       & GetHostPortInput  () { return m_hostPort;  }
    DxuiTextInput       & GetGuestPortInput () { return m_guestPort; }
    DxuiComboBox        & GetProtocolCombo  () { return m_protocol;  }
    const std::wstring  & GetErrorText      () const { return m_errorText; }

private:

    struct CardView
    {
        int                  slot    = 0;
        NetworkCardSettings  network;

        bool operator== (const CardView & other) const = default;
    };

    static RECT  MakeRect     (int l, int t, int w, int h);
    static bool  TryParsePort (const std::wstring & text, uint16_t & outPort);
    static bool  IsPortPrefix (const std::wstring & text);

    static std::wstring  FormatIp        (uint32_t ip);
    int                  LayoutWrapped   (DxuiLabel & label, int x, int y, int width, const DxuiDpiScaler & scaler);
    int                  LayoutIntro     (int x, int y, int width, const DxuiDpiScaler & scaler);
    int                  LayoutPage      (const RECT & rect, const DxuiDpiScaler & scaler);
    std::wstring         GetMachineTitle () const;
    static int           MeasureTextPx   (const wchar_t * text, const DxuiDpiScaler & scaler);

    int       LayoutCardRows      (int x, int y, int width, const DxuiDpiScaler & scaler);
    int       LayoutForwardRows   (int x, int y, int width, const DxuiDpiScaler & scaler);
    void      ApplyScaler         (const DxuiDpiScaler & scaler);
    CardView  ReadCard            () const;
    void      SyncWidgets         ();
    void      SyncForwardList     ();
    void      ShowError           (const std::string & error, bool isMac = false);
    void      PaintRemoveButtons  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme);
    int       HitTestRemove       (POINT pt) const;
    void      Relayout            ();
    void      WireCallbacks       ();

    void      OnMacChanged        (const std::wstring & text);
    void      OnLanChanged        (bool lanAccess);
    void      OnNewMac            ();
    void      OnAddForward        ();
    bool      IsNewForwardValid   () const;
    void      OnRemoveForward     (int row);
    void      SyncFirewall        ();
    void      SyncListenProblem   ();
    void      OnFirewallAction    (size_t index);

    SettingsPanelState  * m_state       = nullptr;
    DxuiHwndSource      * m_popupHost   = nullptr;
    CardView              m_view;
    RECT                  m_lastRect    = {};
    DxuiDpiScaler         m_lastScaler;
    bool                  m_hasLayout   = false;
    int                   m_labelPx     = 0;
    int                   m_controlPx   = 0;
    std::function<void()> m_onLayoutChanged;
    std::function<void (IDxuiControl *)>  m_onFocusRequest;
    int                   m_listTrimPx  = 0;            // the forward list height given up so the page fits

    FirewallMonitor            * m_firewall         = nullptr;
    GuestPortsFn                 m_guestPorts;
    uint32_t                     m_firewallVersion  = 0;
    std::vector<FirewallPort>    m_inbound;   // the ports the banner was drawn for
    std::vector<FirewallPort>    m_blocked;
    HANDLE                       m_firewallHelper   = nullptr;   // the elevated helper, until it exits
    bool                         m_firewallDrawn    = false;
    ListenProblemFn              m_listenProblem;
    std::wstring                 m_errorText;
    bool                         m_isMacError       = false;
    int                          m_hoverRemove      = -1;   // the row whose remove button is under the pointer
    bool                         m_isRemoveFocused  = false;   // Tab moved from the list to the selected row's remove button
    bool                         m_isRefocusPending = false;   // focus moves to the LAN toggle when the firewall banner closes

    DxuiLabel         m_intro;
    DxuiLabel         m_dhcpAddressLabel;
    DxuiLabel         m_dhcpAddress;
    DxuiLabel         m_dhcpGatewayLabel;
    DxuiLabel         m_dhcpGateway;
    DxuiInfoBar       m_listenBanner;
    DxuiLabel         m_macLabel;
    DxuiTextInput     m_mac;
    DxuiButton        m_newMac;
    DxuiLabel         m_lanLabel;
    DxuiToggle        m_lan;
    DxuiLabel         m_lanNote;
    DxuiLabel         m_forwardsLabel;
    DxuiListView      m_forwards;
    DxuiComboBox      m_protocol;
    DxuiLabel         m_newLabel;
    DxuiTextInput     m_hostPort;
    DxuiTextInput     m_guestPort;
    DxuiButton        m_add;
    DxuiInfoBar       m_firewallBanner;
    DxuiLabel         m_error;
};
