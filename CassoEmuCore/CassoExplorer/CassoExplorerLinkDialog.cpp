#include "Pch.h"

#include "CassoExplorer/CassoExplorerLinkDialog.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/CassoLinkConnectionText.h"
#include "CassoExplorer/Model/CassoLinkShimBuilder.h"
#include "Core/TextEncoding.h"
#include "Seams/Win32NetworkAdapters.h"
#include "Ui/Settings/SettingsInfoTip.h"
#include "CassoExplorer/Window/ExplorerMetrics.h"
#include "CassoExplorer/Window/ExplorerTextStyles.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::GetTransportLabels
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> CassoExplorerLinkChoices::GetTransportLabels()
{
    std::vector<std::wstring>  labels;



    for (const TransportChoice & choice : kTransports)
    {
        labels.push_back (choice.label);
    }

    return labels;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::GetSpeedLabels
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> CassoExplorerLinkChoices::GetSpeedLabels()
{
    std::vector<std::wstring>  labels;



    for (DWORD speed : kSpeeds)
    {
        labels.push_back (std::format (L"{} baud", CassoLinkConnectionText::FormatBaud (speed)));
    }

    return labels;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::GetTransportIndex
//
////////////////////////////////////////////////////////////////////////////////

int CassoExplorerLinkChoices::GetTransportIndex (LinkTransport transport)
{
    int  index = 0;



    for (int i = 0; i < (int) ARRAYSIZE (kTransports); i++)
    {
        if (kTransports[i].transport == GetChoiceTransport (transport))
        {
            index = i;
        }
    }

    return index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::GetSpeedIndex
//
////////////////////////////////////////////////////////////////////////////////

int CassoExplorerLinkChoices::GetSpeedIndex (DWORD baud)
{
    int  index = 0;



    for (int i = 0; i < (int) ARRAYSIZE (kSpeeds); i++)
    {
        if (kSpeeds[i] == baud)
        {
            index = i;
        }
    }

    return index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::GetTransport
//
////////////////////////////////////////////////////////////////////////////////

LinkTransport CassoExplorerLinkChoices::GetTransport (int transportIndex)
{
    bool  known = transportIndex >= 0 && transportIndex < (int) ARRAYSIZE (kTransports);



    return kTransports[known ? transportIndex : 0].transport;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::GetPortLabels
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> CassoExplorerLinkChoices::GetPortLabels (LinkTransport transport, const std::vector<std::wstring> & comPorts)
{
    bool                       server = GetChoiceTransport (transport) == LinkTransport::AdtProServer;
    std::vector<std::wstring>  labels = { server ? L"TCP address" : L"Any" };



    if (server)
    {
        labels.push_back (kEthernetLabel);
    }

    labels.insert (labels.end(), comPorts.begin(), comPorts.end());

    return labels;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::GetPortIndex
//
//  A port saved but not found now, as an adapter unplugged, is the first
//  choice; the connection is then saved with that choice unless the user
//  picks the port again.
//
////////////////////////////////////////////////////////////////////////////////

int CassoExplorerLinkChoices::GetPortIndex (const CassoLinkSettings & settings, const std::vector<std::wstring> & comPorts)
{
    std::wstring  port  = TextEncoding::NarrowToWide (settings.port);
    int           first = GetFirstComPortIndex (settings.transport);
    int           index = (settings.transport == LinkTransport::AdtProUdp) ? kEthernetLine : 0;



    for (int i = 0; i < (int) comPorts.size() && !port.empty(); i++)
    {
        if (_wcsicmp (comPorts[(size_t) i].c_str(), port.c_str()) == 0)
        {
            index = i + first;
        }
    }

    return index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::MovePortIndex
//
////////////////////////////////////////////////////////////////////////////////

int CassoExplorerLinkChoices::MovePortIndex (LinkTransport from, LinkTransport to, int portIndex)
{
    int  fromFirst = GetFirstComPortIndex (from);
    int  toFirst   = GetFirstComPortIndex (to);



    return (portIndex >= fromFirst) ? portIndex - fromFirst + toFirst : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::UsesAddress
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerLinkChoices::UsesAddress (LinkTransport transport, int portIndex)
{
    return transport == LinkTransport::Tcp
        || transport == LinkTransport::Uthernet
        || transport == LinkTransport::Udp
        || (GetChoiceTransport (transport) == LinkTransport::AdtProServer && portIndex <= 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::UsesSpeed
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerLinkChoices::UsesSpeed (LinkTransport transport, int portIndex)
{
    return transport == LinkTransport::Serial
        || transport == LinkTransport::WifiModem
        || (GetChoiceTransport (transport) == LinkTransport::AdtProServer && portIndex >= GetFirstComPortIndex (transport));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::GetNote
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * CassoExplorerLinkChoices::GetNote (LinkTransport transport)
{
    const wchar_t  * note = L"";



    switch (transport)
    {
        case LinkTransport::Serial:
            note = L"A null-modem cable from a //c's serial port, or a Super Serial Card, to a COM port or a USB "
                   L"serial adapter on this PC.";
            break;

        case LinkTransport::Tcp:
            note = L"An Apple's serial port over the network, at an address and port: Casso on another PC with a "
                   L"serial card set to a TCP port, or a network serial adapter on a real Apple. Casso Explorer lists "
                   L"Casso running on this PC automatically.";
            break;

        case LinkTransport::WifiModem:
            note = L"A serial Wi-Fi modem on a //c's port 2 or a Super Serial Card. A CassoLink boot disk made for this "
                   L"connection dials this PC on TCP port 6400; the address is listed under the connection.";
            break;

        case LinkTransport::Uthernet:
            note = L"An Uthernet II card on this PC's network. With the address empty, Casso Explorer lists each Apple "
                   L"that boots a CassoLink disk and broadcasts its address. With the card's static address, it "
                   L"connects to that Apple alone.";
            break;

        case LinkTransport::Udp:
            note = L"An original Uthernet or a LANceGS card on this PC's network. With the address empty, Casso Explorer "
                   L"lists each Apple that boots a CassoLink disk and broadcasts its address. With the card's static "
                   L"address, it connects to that Apple alone.";
            break;

        case LinkTransport::AdtProServer:
            note = L"This connection allows a standard ADTPro client on the Apple to transfer disk images to and from "
                   L"this PC.";
            break;

        case LinkTransport::Cassette:
            note = L"Two audio cables to a ][+ or //e with no serial card, and no cassette tape: this PC's sound "
                   L"output to the Apple's cassette input, and the Apple's cassette output to this PC's sound input. "
                   L"A 140K disk takes about 15 minutes each way.";
            break;

        default:
            break;
    }

    return note;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::GetSoundLabels
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> CassoExplorerLinkChoices::GetSoundLabels (const std::vector<AudioDeviceChoice> & devices)
{
    std::vector<std::wstring>  labels = { L"Default device" };



    for (const AudioDeviceChoice & device : devices)
    {
        labels.push_back (device.name);
    }

    return labels;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::GetSoundId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerLinkChoices::GetSoundId (const std::vector<AudioDeviceChoice> & devices, int index)
{
    return (index >= 1 && index <= (int) devices.size()) ? devices[(size_t) index - 1].id : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::GetSoundIndex
//
////////////////////////////////////////////////////////////////////////////////

int CassoExplorerLinkChoices::GetSoundIndex (const std::vector<AudioDeviceChoice> & devices, const std::wstring & id)
{
    int  index = 0;



    for (size_t at = 0; at < devices.size() && !id.empty(); at++)
    {
        index = (devices[at].id == id) ? (int) at + 1 : index;
    }

    return index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::GetAddressPlaceholder
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * CassoExplorerLinkChoices::GetAddressPlaceholder (LinkTransport transport)
{
    return (transport == LinkTransport::Uthernet || transport == LinkTransport::Udp) ? L"Any, or 192.168.1.50" : L"192.168.1.5";
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::SplitAddress
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerLinkChoices::SplitAddress (const std::wstring & address, std::wstring & outHost, std::wstring & outPort)
{
    size_t  colon = address.rfind (L':');



    outHost = (colon == std::wstring::npos) ? address : address.substr (0, colon);
    outPort = (colon == std::wstring::npos) ? std::wstring() : address.substr (colon + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::JoinAddress
//
//  A host with no port is joined with kDefaultNetPort, the CassoLink
//  network driver's default port.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerLinkChoices::JoinAddress (const std::wstring & host, const std::wstring & port)
{
    if (host.empty() && port.empty())
    {
        return std::wstring();
    }

    return host + L":" + (port.empty() ? std::wstring (kDefaultNetPort) : port);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::ValidateAddress
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerLinkChoices::ValidateAddress (const std::wstring & address)
{
    std::wstring  error;
    size_t        colon = address.rfind (L':');
    int           port  = 0;
    bool          valid = colon != std::wstring::npos
                       && colon > 0
                       && colon + 1 < address.size()
                       && address.find_first_not_of (L"0123456789", colon + 1) == std::wstring::npos
                       && (port = _wtoi (address.c_str() + colon + 1)) >= 1 && port <= 65535;



    if (!address.empty() && !valid)
    {
        error = L"Enter a host and a port, such as 192.168.1.5:6502.";
    }

    return error;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::ValidateAddressFor
//
//  A network card's address is set into its chip, so it is an IPv4 address,
//  not a host name. Its port is optional, with kDefaultNetPort for none.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerLinkChoices::ValidateAddressFor (LinkTransport transport, const std::wstring & text)
{
    bool               card  = transport == LinkTransport::Uthernet || transport == LinkTransport::Udp;
    std::wstring       error = card ? std::wstring() : ValidateAddress (text);
    std::wstring       host;
    std::wstring       port;
    CassoLinkSettings  settings;
    LinkNetworkConfig  network;
    HRESULT            hr    = S_OK;



    if (card && !text.empty())
    {
        SplitAddress (text, host, port);

        settings.transport = transport;
        settings.address   = TextEncoding::WideToNarrow (JoinAddress (host, port));

        hr    = CassoLinkShimBuilder::MakeNetworkConfig (settings, {}, network);
        error = FAILED (hr) ? std::wstring (L"Enter the card's IPv4 address, such as 192.168.1.50.") : std::wstring();
    }

    return error;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::IsPartialIpv4
//
//  Up to four numbers from 0 to 255, with a period between them. Only the
//  last one can be empty.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerLinkChoices::IsPartialIpv4 (const std::wstring & text)
{
    constexpr int  kMaxOctets = 4;
    constexpr int  kMaxDigits = 3;
    constexpr int  kMaxOctet  = 255;
    int            octets     = 1;
    int            digits     = 0;
    int            value      = 0;
    bool           isPartial  = true;



    for (wchar_t ch : text)
    {
        if (ch == L'.')
        {
            isPartial = isPartial && digits > 0 && octets < kMaxOctets;
            octets++;
            digits = 0;
            value  = 0;
        }
        else if (ch >= L'0' && ch <= L'9' && digits < kMaxDigits)
        {
            digits++;
            value     = value * 10 + (ch - L'0');
            isPartial = isPartial && value <= kMaxOctet;
        }
        else
        {
            isPartial = false;
        }
    }

    return isPartial;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::ValidateHostAndPort
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerLinkChoices::ValidateHostAndPort (LinkTransport transport, const std::wstring & host, const std::wstring & port)
{
    bool               card    = transport == LinkTransport::Uthernet || transport == LinkTransport::Udp;
    bool               digits  = !port.empty() && port.size() <= 5 && port.find_first_not_of (L"0123456789") == std::wstring::npos;
    int                number  = digits ? _wtoi (port.c_str()) : 0;
    std::wstring       error;
    CassoLinkSettings  settings;
    LinkNetworkConfig  network;
    HRESULT            hr      = S_OK;



    if (host.find (L':') != std::wstring::npos)
    {
        error = L"Enter the port in the Port box.";
    }
    else if (!port.empty() && (number < 1 || number > 65535))
    {
        error = L"Enter a port from 1 to 65535.";
    }
    else if (host.empty() && !port.empty())
    {
        error = card ? L"Enter the card's address, or clear the port for any card." : L"Enter a host, such as 192.168.1.5.";
    }
    else if (card && !host.empty() && !port.empty())
    {
        settings.transport = transport;
        settings.address   = TextEncoding::WideToNarrow (JoinAddress (host, port));

        hr    = CassoLinkShimBuilder::MakeNetworkConfig (settings, {}, network);
        error = FAILED (hr) ? std::wstring (L"Enter the card's IPv4 address, such as 192.168.1.50.") : std::wstring();
    }

    return error;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::IsComplete
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerLinkChoices::IsComplete (const CassoLinkSettings & settings)
{
    bool  addressed = settings.transport == LinkTransport::Tcp
                   || (settings.transport == LinkTransport::AdtProServer && settings.port.empty());
    bool  foldered  = settings.IsAdtProServer();
    bool  ported    = settings.address.empty() || settings.address.find (':') != std::string::npos;



    return (!addressed || !settings.address.empty()) && (!foldered || !settings.folder.empty()) && ported;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::ValidateDuplicate
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerLinkChoices::ValidateDuplicate (const CassoLinkSettings & settings, const std::vector<std::wstring> & otherNames)
{
    std::wstring  name  = TextEncoding::NarrowToWide (settings.name);
    bool          taken = std::any_of (otherNames.begin(), otherNames.end(), [&name] (const std::wstring & other) { return _wcsicmp (other.c_str(), name.c_str()) == 0; });
    std::wstring  error;



    if (taken)
    {
        error = std::format (L"{} is listed already, with these settings.", name);
    }

    return error;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkChoices::MakeSettings
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkSettings CassoExplorerLinkChoices::MakeSettings (int transportIndex, const std::vector<std::wstring> & comPorts, int portIndex, const std::wstring & address,
                                                          int speedIndex, int bootstrapIndex, bool hardwareHandshake, const std::wstring & folder)
{
    CassoLinkSettings  settings;
    int                speeds   = (int) ARRAYSIZE (kSpeeds);
    LinkTransport      chosen   = GetTransport (transportIndex);
    int                first    = GetFirstComPortIndex (chosen);
    bool               onPort   = portIndex >= first && portIndex < first + (int) comPorts.size();
    bool               ethernet = IsEthernetLine (chosen, portIndex);



    settings.transport = ethernet ? LinkTransport::AdtProUdp : chosen;
    settings.port      = (UsesPort (settings.transport) && onPort) ? TextEncoding::WideToNarrow (comPorts[(size_t) (portIndex - first)]) : std::string();
    settings.address   = (!ethernet && UsesAddress (settings.transport, onPort ? portIndex : 0)) ? TextEncoding::WideToNarrow (address) : std::string();
    settings.folder    = UsesFolder (settings.transport) ? folder : std::wstring();

    //  A Wi-Fi modem connects from the network, to any of this PC's
    //  addresses, on the port its boot disk dials.
    if (settings.transport == LinkTransport::WifiModem)
    {
        settings.address = std::format ("{}:{}", ByteStreamSettings::kAnyAddress, CassoLinkSettings::kModemPort);
    }

    if (UsesSpeed (settings.transport, onPort ? portIndex : 0))
    {
        settings.baud = kSpeeds[(speedIndex >= 0 && speedIndex < speeds) ? speedIndex : 0];
    }

    if (UsesBootstrap (settings.transport))
    {
        settings.bootstrapBaud = kSpeeds[(bootstrapIndex >= 0 && bootstrapIndex < speeds) ? bootstrapIndex : 0];
    }

    settings.hardwareHandshake = UsesHandshake (settings.transport, onPort ? portIndex : 0) && hardwareHandshake;
    settings.name              = CassoLinkSettings::MakeName (settings);

    return settings;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkPanel::Init
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerLinkPanel::Init (const Children & children)
{
    m_kids = children;

    for (IDxuiControl * control : std::initializer_list<IDxuiControl *> {
             children.transportLabel, children.transport, children.note,
             children.portLabel, children.port, children.portNote,
             children.addressLabel, children.address, children.netPortLabel, children.netPort, children.addressError,
             children.bootstrapNote, children.bootstrapLabel, children.bootstrap,
             children.speedLabel, children.speed,
             children.handshakeLabel, children.handshakeTip, children.handshake, children.columnsLabel, children.columns, children.verifyLabel, children.verify,
             children.folderNote, children.folderLabel, children.folder, children.browse,
             children.outputLabel, children.output, children.inputLabel, children.input, children.levelLabel, children.level, children.soundNote,
             children.drivesNote, children.drive1Label, children.drive1, children.browse1,
             children.drive2Label, children.drive2, children.browse2,
             children.duplicate })
    {
        Adopt (*control);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkPanel::Layout
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerLinkPanel::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    int  used = 0;



    SetBounds (boundsDip);
    m_scaler = scaler;

    used = ArrangeRows (boundsDip, scaler, true);
    IGNORE_RETURN_VALUE (used, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkPanel::TryMeasureHeightPx
//
//  The rows' height at the width, with the window's renderer and theme, so
//  DxuiDialogWindow grows the window wherever a note or an error would
//  otherwise run into the buttons.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerLinkPanel::TryMeasureHeightPx (IDxuiTextRenderer & text, const IDxuiTheme & theme, int widthPx, int & heightPx)
{
    RECT  bounds = { m_boundsDip.left, m_boundsDip.top, m_boundsDip.left + widthPx, m_boundsDip.bottom };



    m_text  = &text;
    m_theme = &theme;

    heightPx = ArrangeRows (bounds, m_scaler, false);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkPanel::ArrangeRows
//
//  The transport's row, its note under it across the field's column, the
//  rows the transport uses with their notes, a cassette link's sound devices
//  first, then the error for a connection listed already.
//
////////////////////////////////////////////////////////////////////////////////

int CassoExplorerLinkPanel::ArrangeRows (const RECT & bounds, const DxuiDpiScaler & scaler, bool place) const
{
    int  y      = bounds.top;
    int  fieldX = bounds.left + scaler.ToPx (kLabelWidthDip);
    int  fieldW = (std::max) ((int) bounds.right - fieldX, 1);
    int  err    = 0;



    y = PlaceRow  (bounds, y, m_kids.transportLabel, m_kids.transport, nullptr,             scaler, place);
    y = PlaceNote (bounds, y, m_kids.note,                                                  scaler, place);
    y = PlaceRow  (bounds, y, m_kids.outputLabel,    m_kids.output,    nullptr,             scaler, place);
    y = PlaceRow  (bounds, y, m_kids.inputLabel,     m_kids.input,     nullptr,             scaler, place);
    y = PlaceRow  (bounds, y, m_kids.levelLabel,     m_kids.level,     nullptr,             scaler, place);
    y = PlaceNote (bounds, y, m_kids.soundNote,                                             scaler, place);
    y = PlaceRow  (bounds, y, m_kids.portLabel,      m_kids.port,      nullptr,             scaler, place);
    y = PlaceNote (bounds, y, m_kids.portNote,                                              scaler, place);
    y = PlaceRow  (bounds, y, m_kids.addressLabel,   m_kids.address,   m_kids.addressError, scaler, place, nullptr, m_kids.netPort, m_kids.netPortLabel);
    y = PlaceNote (bounds, y, m_kids.bootstrapNote,                                         scaler, place);
    y = PlaceRow  (bounds, y, m_kids.bootstrapLabel, m_kids.bootstrap, nullptr,             scaler, place);
    y = PlaceRow  (bounds, y, m_kids.speedLabel,     m_kids.speed,     nullptr,             scaler, place);
    y = PlaceRow  (bounds, y, m_kids.handshakeLabel, m_kids.handshake, nullptr,             scaler, place, m_kids.handshakeTip);
    y = PlaceRow  (bounds, y, m_kids.columnsLabel,   m_kids.columns,   nullptr,             scaler, place);
    y = PlaceRow  (bounds, y, m_kids.verifyLabel,    m_kids.verify,    nullptr,             scaler, place);
    y = PlaceNote (bounds, y, m_kids.folderNote,                                            scaler, place);
    y = PlaceRow  (bounds, y, m_kids.folderLabel,    m_kids.folder,    nullptr,             scaler, place, nullptr, m_kids.browse);
    y = PlaceNote (bounds, y, m_kids.drivesNote,                                            scaler, place);
    y = PlaceRow  (bounds, y, m_kids.drive1Label,    m_kids.drive1,    nullptr,             scaler, place, nullptr, m_kids.browse1);
    y = PlaceRow  (bounds, y, m_kids.drive2Label,    m_kids.drive2,    nullptr,             scaler, place, nullptr, m_kids.browse2);

    err = GetErrorHeightPx (*m_kids.duplicate, fieldW, scaler);

    if (place)
    {
        m_kids.duplicate->Layout (RECT { fieldX, y, bounds.right, y + err }, scaler);
    }

    y += err;

    return y - bounds.top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkPanel::PlaceRow
//
//  A label and its field, an info tip after the label's text when the row
//  has one, a button or a labeled box at the field's end when the row has
//  one, then the field's error under it; returns where the next row starts.
//
////////////////////////////////////////////////////////////////////////////////

int CassoExplorerLinkPanel::PlaceRow (const RECT & bounds, int y, DxuiLabel * label, IDxuiControl * field, DxuiFieldError * error,
                                      const DxuiDpiScaler & scaler, bool place, DxuiInfoTip * tip, IDxuiControl * trailing, DxuiLabel * trailingLabel) const
{
    int  row     = scaler.ToPx (ExplorerMetrics::kFormRowHeightDip);
    int  gap     = scaler.ToPx (ExplorerMetrics::kFormRowGapDip);
    int  fieldX  = bounds.left + scaler.ToPx (kLabelWidthDip);
    int  labelW  = (trailingLabel != nullptr) ? scaler.ToPx (kNetPortLabelDip) : 0;
    int  trailW  = (trailingLabel != nullptr) ? labelW + scaler.ToPx (kNetPortWidthDip) : scaler.ToPx (kBrowseWidthDip);
    int  fieldR  = (trailing != nullptr) ? (int) bounds.right - trailW - gap : (int) bounds.right;
    int  fieldW  = (std::max) (fieldR - fieldX, 1);
    int  err     = 0;



    if (!field->IsVisible())
    {
        return y;
    }

    if (place)
    {
        label->Layout (RECT { bounds.left, y, fieldX, y + row }, scaler);
        field->Layout (RECT { fieldX, y, fieldR, y + row }, scaler);

        if (tip != nullptr)
        {
            tip->SetRect (SettingsInfoTip::GetRect (*label, scaler, m_text));
            tip->Layout (tip->GetBounds(), scaler);
        }

        if (trailingLabel != nullptr)
        {
            trailingLabel->Layout (RECT { fieldR + gap, y, fieldR + gap + labelW, y + row }, scaler);
        }

        if (trailing != nullptr)
        {
            trailing->Layout (RECT { fieldR + gap + labelW, y, bounds.right, y + row }, scaler);
        }
    }

    y += row;

    if (error != nullptr)
    {
        err = GetErrorHeightPx (*error, fieldW, scaler);
        y  += (err > 0) ? scaler.ToPx (ExplorerMetrics::kFormErrorTopDip) : 0;

        if (place)
        {
            error->Layout (RECT { fieldX, y, fieldR, y + err }, scaler);
        }

        y += err;
    }

    return y + gap;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkPanel::PlaceNote
//
//  A note across the field's column at its wrapped height; returns where
//  the next row starts. A hidden or empty note takes no room.
//
////////////////////////////////////////////////////////////////////////////////

int CassoExplorerLinkPanel::PlaceNote (const RECT & bounds, int y, DxuiLabel * note, const DxuiDpiScaler & scaler, bool place) const
{
    int  gap    = scaler.ToPx (ExplorerMetrics::kFormRowGapDip);
    int  fieldX = bounds.left + scaler.ToPx (kLabelWidthDip);
    int  fieldW = (std::max) ((int) bounds.right - fieldX, 1);
    int  height = 0;



    if (!note->IsVisible() || note->GetText().empty())
    {
        return y;
    }

    height = GetNoteHeightPx (*note, fieldW, scaler);

    if (place)
    {
        note->Layout (RECT { fieldX, y, bounds.right, y + height }, scaler);
    }

    return y + height + gap;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkPanel::GetErrorHeightPx
//
////////////////////////////////////////////////////////////////////////////////

int CassoExplorerLinkPanel::GetErrorHeightPx (const DxuiFieldError & error, int widthPx, const DxuiDpiScaler & scaler) const
{
    if (!error.HasError())
    {
        return 0;
    }

    if (m_text == nullptr || m_theme == nullptr)
    {
        return scaler.ToPx (ExplorerMetrics::kFormErrorHeightDip);
    }

    return error.GetHeightPx (*m_text, *m_theme, scaler, widthPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkPanel::GetNoteHeightPx
//
//  The note's text wrapped at the width in the body font, as DxuiLabel
//  draws it.
//
////////////////////////////////////////////////////////////////////////////////

int CassoExplorerLinkPanel::GetNoteHeightPx (const DxuiLabel & note, int widthPx, const DxuiDpiScaler & scaler) const
{
    HRESULT  hr    = S_OK;
    float    textW = 0.0f;
    float    textH = 0.0f;



    if (m_text == nullptr || m_theme == nullptr)
    {
        return scaler.ToPx (kFallbackNoteDip);
    }

    hr = m_text->MeasureStringWrapped (note.GetText().c_str(), scaler.ToPxf (m_theme->BodyFont().sizeDip), DxuiTheme::GetUiFace(),
                                       (float) widthPx, textW, textH);

    if (FAILED (hr))
    {
        return scaler.ToPx (kFallbackNoteDip);
    }

    return (int) std::ceil (textH);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkPanel::OnMouse
//
//  The open dropdowns first, since their lists extend over the rows below.
//  The info tip sees every move before them: it consumes none, and closes
//  only when it sees the pointer leave it, which a field that takes the move
//  would otherwise keep from it. A press still goes in order.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerLinkPanel::OnMouse (const DxuiMouseEvent & ev)
{
    IDxuiControl *  fields[] = { m_kids.transport, m_kids.port, m_kids.speed, m_kids.bootstrap, m_kids.address, m_kids.netPort, m_kids.handshake, m_kids.columns, m_kids.verify,
                                 m_kids.folder, m_kids.browse, m_kids.output, m_kids.input, m_kids.drive1, m_kids.browse1, m_kids.drive2, m_kids.browse2,
                                 m_kids.handshakeTip };
    bool            press    = ev.kind == DxuiMouseEventKind::Down;
    bool            handled  = false;



    if (!press && m_kids.handshakeTip->IsVisible() && m_kids.handshakeTip->IsEnabled())
    {
        m_kids.handshakeTip->OnMouse (ev);
    }

    for (IDxuiControl * field : fields)
    {
        if (!field->IsVisible() || !field->IsEnabled() || (field == m_kids.handshakeTip && !press))
        {
            continue;
        }

        handled = field->OnMouse (ev);

        if (handled)
        {
            if (ev.kind == DxuiMouseEventKind::Down && m_onPressed)
            {
                m_onPressed (field);
            }

            break;
        }
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkDialog::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerLinkDialog::OnCreate()
{
    using Choices = CassoExplorerLinkChoices;

    CassoExplorerLinkPanel::Children  kids;
    HRESULT                           listed = S_OK;
    std::wstring                      host;
    std::wstring                      port;



    for (DxuiLabel * label : { &m_transportLabel, &m_portLabel, &m_addressLabel, &m_netPortLabel, &m_bootstrapLabel, &m_speedLabel, &m_handshakeLabel, &m_columnsLabel, &m_verifyLabel, &m_folderLabel,
                              &m_drive1Label, &m_drive2Label, &m_outputLabel, &m_inputLabel, &m_levelLabel })
    {
        ExplorerTextStyles::Apply (*label, ExplorerTextStyles::kFormLabel);
        label->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    }

    m_transportLabel.SetText (L"Connection:");
    m_portLabel.SetText      (L"COM port:");
    m_addressLabel.SetText   (L"Address:");
    m_netPortLabel.SetText   (L"Port:");
    m_bootstrapLabel.SetText (L"Bootstrap speed:");
    m_speedLabel.SetText     (L"Transfer speed:");
    m_handshakeLabel.SetText (L"Handshake:");
    m_columnsLabel.SetText   (L"Apple screen:");
    m_verifyLabel.SetText    (L"Verified transfers:");
    m_folderLabel.SetText    (L"Folder:");
    m_drive1Label.SetText    (L"Virtual drive 1:");
    m_drive2Label.SetText    (L"Virtual drive 2:");
    m_outputLabel.SetText    (L"Sound output:");
    m_inputLabel.SetText     (L"Sound input:");
    m_levelLabel.SetText     (L"Input level:");

    for (DxuiLabel * note : { &m_note, &m_portNote, &m_bootstrapNote, &m_folderNote, &m_drivesNote, &m_soundNote })
    {
        ExplorerTextStyles::Apply (*note, ExplorerTextStyles::kFormNote);
        note->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    }

    m_portNote.SetText      (Choices::kPortNote);
    m_bootstrapNote.SetText (Choices::kBootstrapNote);
    m_folderNote.SetText    (Choices::kFolderNote);
    m_drivesNote.SetText    (Choices::kDrivesNote);
    m_soundNote.SetText     (Choices::kSoundNote);

    m_handshakeTip.SetText      (Choices::kHandshakeTip);
    m_handshakeTip.SetPopupHost (GetPopupHost());

    for (DxuiTextInput * input : { &m_address, &m_netPort, &m_folder, &m_drive1, &m_drive2 })
    {
        input->SetTheme        (m_theme);
        input->SetHwnd         (GetHwnd());
        input->SetTextRenderer (GetTextRenderer());
        input->SetOnChange     ([this] (const std::wstring &) { Revalidate(); });
    }

    if (m_initial.transport != LinkTransport::WifiModem)
    {
        Choices::SplitAddress (TextEncoding::NarrowToWide (m_initial.address), host, port);
    }

    m_address.SetPlaceholderItalic (true);
    m_netPort.SetPlaceholderItalic (true);

    m_address.SetText        (host);
    m_netPort.SetText        (port);
    m_netPort.SetMaxLength   (5);
    m_netPort.SetPlaceholder (Choices::kDefaultNetPort);
    m_folder.SetText  (m_initial.folder);
    m_drive1.SetText  (m_initial.virtualDrives.drive1);
    m_drive2.SetText  (m_initial.virtualDrives.drive2);
    m_shownTransport = Choices::GetChoiceTransport (m_initial.transport);

    for (DxuiComboBox * combo : { &m_transport, &m_port, &m_speed, &m_bootstrap, &m_verify, &m_output, &m_input })
    {
        combo->SetPopupHost (GetPopupHost());
        combo->SetSelect    ([this] (int) { Revalidate(); });
    }

    m_transport.SetItems    (Choices::GetTransportLabels());
    m_transport.SetSelected (Choices::GetTransportIndex (m_initial.transport));
    m_port.SetItems         (Choices::GetPortLabels (m_initial.transport, m_comPorts));
    m_port.SetSelected      (Choices::GetPortIndex (m_initial, m_comPorts));
    m_speed.SetItems        (Choices::GetSpeedLabels());
    m_speed.SetSelected     (Choices::GetSpeedIndex (m_initial.baud));
    m_bootstrap.SetItems    (Choices::GetSpeedLabels());
    m_bootstrap.SetSelected (Choices::GetSpeedIndex (m_initial.bootstrapBaud));
    m_verify.SetItems       ({ L"Use Casso Explorer's global setting in Options", L"Verify reads and writes", L"Never verify" });
    m_verify.SetSelected    (m_initial.verify);

    //  With no sound devices listed, each drop-down has the default alone.
    listed = WasapiCassetteAudio::ListDevices (false, m_outputs);
    IGNORE_RETURN_VALUE (listed, S_OK);
    listed = WasapiCassetteAudio::ListDevices (true, m_inputs);
    IGNORE_RETURN_VALUE (listed, S_OK);

    m_output.SetItems    (Choices::GetSoundLabels (m_outputs));
    m_output.SetSelected (Choices::GetSoundIndex (m_outputs, m_initial.cassetteAudio.output));
    m_input.SetItems     (Choices::GetSoundLabels (m_inputs));
    m_input.SetSelected  (Choices::GetSoundIndex (m_inputs, m_initial.cassetteAudio.input));

    m_handshake.SetSingleLineLabel (true);
    m_handshake.SetChecked         (m_initial.hardwareHandshake);

    m_columns.SetSingleLineLabel (true);
    m_columns.SetChecked         (m_initial.use40);

    m_browse.SetOnClick ([this]()
    {
        std::wstring  folder = m_folder.GetText();

        if (m_browseFolder && m_browseFolder (GetHwnd(), folder))
        {
            m_folder.SetText (folder);
            Revalidate();
        }
    });

    m_browse1.SetOnClick ([this]() { BrowseImage (1, m_drive1); });
    m_browse2.SetOnClick ([this]() { BrowseImage (2, m_drive2); });

    kids.transportLabel = &m_transportLabel;
    kids.transport      = &m_transport;
    kids.note           = &m_note;
    kids.portLabel      = &m_portLabel;
    kids.port           = &m_port;
    kids.portNote       = &m_portNote;
    kids.addressLabel   = &m_addressLabel;
    kids.address        = &m_address;
    kids.netPortLabel   = &m_netPortLabel;
    kids.netPort        = &m_netPort;
    kids.addressError   = &m_addressError;
    kids.bootstrapNote  = &m_bootstrapNote;
    kids.bootstrapLabel = &m_bootstrapLabel;
    kids.bootstrap      = &m_bootstrap;
    kids.speedLabel     = &m_speedLabel;
    kids.speed          = &m_speed;
    kids.handshakeLabel = &m_handshakeLabel;
    kids.handshakeTip   = &m_handshakeTip;
    kids.handshake      = &m_handshake;
    kids.columnsLabel   = &m_columnsLabel;
    kids.columns        = &m_columns;
    kids.verifyLabel    = &m_verifyLabel;
    kids.verify         = &m_verify;
    kids.folderNote     = &m_folderNote;
    kids.folderLabel    = &m_folderLabel;
    kids.folder         = &m_folder;
    kids.browse         = &m_browse;
    kids.outputLabel    = &m_outputLabel;
    kids.output         = &m_output;
    kids.inputLabel     = &m_inputLabel;
    kids.input          = &m_input;
    kids.levelLabel     = &m_levelLabel;
    kids.level          = &m_level;
    kids.soundNote      = &m_soundNote;
    kids.drivesNote     = &m_drivesNote;
    kids.drive1Label    = &m_drive1Label;
    kids.drive1         = &m_drive1;
    kids.browse1        = &m_browse1;
    kids.drive2Label    = &m_drive2Label;
    kids.drive2         = &m_drive2;
    kids.browse2        = &m_browse2;
    kids.duplicate      = &m_duplicate;

    m_body = CreateDialogContent<CassoExplorerLinkPanel>();
    m_body->Init (kids);
    m_body->SetMeasure (GetTextRenderer(), m_theme);
    m_body->SetOnChildPressed ([this] (IDxuiControl * child) { FocusControl (child); });

    m_ok = AddDialogButton (m_adding ? L"Add" : L"OK", IDOK);
    AddDialogButton (L"Cancel", IDCANCEL);

    m_ok->SetOnClick ([this]()
    {
        m_outcome.confirmed = true;
        m_outcome.settings  = MakeChosen();
        EndDialog (IDOK);
    });

    m_validator.AddField ([this]()
    {
        return Choices::ValidateHostAndPort (Choices::GetTransport (m_transport.GetSelectedIndex()), m_address.GetText(), m_netPort.GetText());
    }, &m_addressError);

    //  A required row left empty disables Add with no error displayed,
    //  so a form just opened has none.
    m_validator.AddField ([this]()
    {
        return Choices::IsComplete (MakeChosen()) ? std::wstring() : std::wstring (L"incomplete");
    }, nullptr);

    m_validator.AddField ([this]()
    {
        return Choices::ValidateDuplicate (MakeChosen(), m_otherNames);
    }, &m_duplicate);

    m_validator.SetConfirmButton (m_ok);

    SetDialogTickIntervalMs (50);

    Revalidate();

    SetInitialFocus (&m_transport);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkDialog::Ask
//
////////////////////////////////////////////////////////////////////////////////

CassoExplorerLinkDialog::Outcome CassoExplorerLinkDialog::Ask (HWND owner, const IDxuiTheme * theme, const CassoLinkSettings & initial,
                                                               const std::vector<std::wstring> & otherNames, const std::vector<std::wstring> & comPorts,
                                                               bool adding, BrowseFn browse, BrowseImageFn browseImage)
{
    HRESULT                   hr     = S_OK;
    CassoExplorerLinkDialog   dialog;
    DxuiWindow::CreateParams  params;



    dialog.m_theme        = theme;
    dialog.m_initial      = initial;
    dialog.m_otherNames   = otherNames;
    dialog.m_comPorts     = comPorts;
    dialog.m_adding       = adding;
    dialog.m_browseFolder = std::move (browse);
    dialog.m_browseImage  = std::move (browseImage);

    params.title                    = adding ? L"Add a CassoLink connection" : L"Edit the CassoLink connection";
    params.hInstance                = GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { 560, 190 + CassoExplorerLinkPanel::kRowCount * (ExplorerMetrics::kFormRowHeightDip + ExplorerMetrics::kFormRowGapDip) };
    params.resizable                = false;
    params.insetContentBelowCaption = true;
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    hr = dialog.Create (params);

    if (FAILED (hr))
    {
        return Outcome();
    }

    dialog.SetTheme (theme);
    dialog.ShowModalDialog (IDOK);

    return dialog.m_outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkDialog::MakeChosen
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkSettings CassoExplorerLinkDialog::MakeChosen() const
{
    CassoLinkSettings  settings = CassoExplorerLinkChoices::MakeSettings (m_transport.GetSelectedIndex(), m_comPorts, m_port.GetSelectedIndex(),
                                                   CassoExplorerLinkChoices::JoinAddress (m_address.GetText(), m_netPort.GetText()),
                                                   m_speed.GetSelectedIndex(), m_bootstrap.GetSelectedIndex(), m_handshake.IsChecked(),
                                                   m_folder.GetText());



    settings.use40  = !settings.IsAdtProServer() && m_columns.IsChecked();
    settings.verify = !settings.IsAdtProServer() ? m_verify.GetSelectedIndex() : CassoLinkSettings::kVerifyDefault;

    if (CassoExplorerLinkChoices::UsesDrives (settings.transport))
    {
        settings.virtualDrives = { m_drive1.GetText(), m_drive2.GetText() };
    }

    if (CassoExplorerLinkChoices::UsesSound (settings.transport))
    {
        settings.cassetteAudio = { CassoExplorerLinkChoices::GetSoundId (m_outputs, m_output.GetSelectedIndex()),
                                   CassoExplorerLinkChoices::GetSoundId (m_inputs,  m_input.GetSelectedIndex()) };
    }

    return settings;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkDialog::Revalidate
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerLinkDialog::Revalidate()
{
    bool  valid = false;



    ShowTransportRows();

    valid = m_validator.Revalidate();
    IGNORE_RETURN_VALUE (valid, true);

    FitToContent();

    //  The Tab order is sorted by position, so the rows are placed before
    //  it is rebuilt to include the rows visible now.
    if (m_body != nullptr)
    {
        m_body->Relayout();

        if (GetHwnd() != nullptr)
        {
            RefreshFocusOrder (&m_transport);
        }
    }

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkDialog::ShowTransportRows
//
//  Only the chosen transport's rows are visible. A change of
//  transport lists the port drop-down's choices for the new one, keeping
//  the port chosen.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerLinkDialog::ShowTransportRows()
{
    using Choices = CassoExplorerLinkChoices;

    LinkTransport  transport = Choices::GetTransport (m_transport.GetSelectedIndex());
    int            port      = m_port.GetSelectedIndex();



    if (transport != m_shownTransport)
    {
        m_port.SetItems    (Choices::GetPortLabels (transport, m_comPorts));
        m_port.SetSelected (Choices::MovePortIndex (m_shownTransport, transport, port));
    }

    m_shownTransport = transport;
    port             = m_port.GetSelectedIndex();

    m_note.SetText              (Choices::GetNote (transport));
    m_portLabel.SetText         (transport == LinkTransport::AdtProServer ? L"Line:" : L"COM port:");
    m_address.SetPlaceholder    (Choices::GetAddressPlaceholder (transport));

    m_portLabel.SetVisible      (Choices::UsesPort (transport));
    m_port.SetVisible           (Choices::UsesPort (transport));
    m_portNote.SetVisible       (transport == LinkTransport::Serial);
    m_addressLabel.SetVisible   (Choices::UsesAddress (transport, port));
    m_address.SetVisible        (Choices::UsesAddress (transport, port));
    m_netPortLabel.SetVisible   (Choices::UsesAddress (transport, port));
    m_netPort.SetVisible        (Choices::UsesAddress (transport, port));
    m_addressError.SetVisible   (Choices::UsesAddress (transport, port));
    m_bootstrapNote.SetVisible  (Choices::UsesBootstrap (transport));
    m_bootstrapLabel.SetVisible (Choices::UsesBootstrap (transport));
    m_bootstrap.SetVisible      (Choices::UsesBootstrap (transport));
    m_speedLabel.SetVisible     (Choices::UsesSpeed (transport, port));
    m_speed.SetVisible          (Choices::UsesSpeed (transport, port));
    m_handshakeLabel.SetVisible (Choices::UsesHandshake (transport, port));
    m_handshakeTip.SetVisible   (Choices::UsesHandshake (transport, port));
    m_handshake.SetVisible      (Choices::UsesHandshake (transport, port));
    m_columnsLabel.SetVisible   (transport != LinkTransport::AdtProServer);
    m_columns.SetVisible        (transport != LinkTransport::AdtProServer);
    m_verifyLabel.SetVisible    (transport != LinkTransport::AdtProServer);
    m_verify.SetVisible         (transport != LinkTransport::AdtProServer);
    m_folderNote.SetVisible     (Choices::UsesFolder (transport));
    m_folderLabel.SetVisible    (Choices::UsesFolder (transport));
    m_folder.SetVisible         (Choices::UsesFolder (transport));
    m_browse.SetVisible         (Choices::UsesFolder (transport));

    for (IDxuiControl * control : std::initializer_list<IDxuiControl *> { &m_drivesNote, &m_drive1Label, &m_drive1, &m_browse1, &m_drive2Label, &m_drive2, &m_browse2 })
    {
        control->SetVisible (Choices::UsesDrives (transport));
    }

    for (IDxuiControl * control : std::initializer_list<IDxuiControl *> { &m_outputLabel, &m_output, &m_inputLabel, &m_input, &m_levelLabel, &m_level, &m_soundNote })
    {
        control->SetVisible (Choices::UsesSound (transport));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkDialog::BrowseImage
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerLinkDialog::BrowseImage (int drive, DxuiTextInput & field)
{
    std::wstring  image = field.GetText();



    if (m_browseImage && m_browseImage (GetHwnd(), drive, image))
    {
        field.SetText (image);
        Revalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkDialog::FitToContent
//
//  The window grows or shrinks so the buttons, anchored to its bottom, sit
//  just under the rows.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerLinkDialog::FitToContent()
{
    RECT  content = {};
    RECT  window  = {};
    int   delta   = 0;



    if (m_body == nullptr || GetHwnd() == nullptr)
    {
        return;
    }

    content = m_body->GetBounds();

    if (content.bottom <= content.top || content.right <= content.left)
    {
        return;
    }

    delta = m_body->GetRequiredHeightPx() - (int) (content.bottom - content.top);

    if (delta != 0 && GetWindowRect (GetHwnd(), &window))
    {
        SetWindowPos (GetHwnd(), nullptr, 0, 0, window.right - window.left, window.bottom - window.top + delta,
                      SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkDialog::OnDialogTick
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerLinkDialog::OnDialogTick()
{
    if (!m_fitted && m_body != nullptr && m_body->GetBounds().bottom > m_body->GetBounds().top)
    {
        m_fitted = true;
        FitToContent();
    }

    UpdateLevel();

    //  The Handshake info tip gets the tick, as the Settings sheet's do.
    //  Nothing else ticks it, and it opens only once its dwell has passed,
    //  so a hover never opened it.
    m_handshakeTip.Tick ((int64_t) GetTickCount64());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLinkDialog::UpdateLevel
//
//  While the cassette ports are chosen, the chosen input is opened and its
//  peak drawn on the meter, falling back slowly. A device that doesn't open
//  isn't opened again until another input is chosen, and the meter stays empty.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerLinkDialog::UpdateLevel()
{
    constexpr float     kFall = 0.85f;
    HRESULT             hr    = S_OK;
    std::wstring        input = CassoExplorerLinkChoices::GetSoundId (m_inputs, m_input.GetSelectedIndex());
    bool                shown = CassoExplorerLinkChoices::UsesSound (CassoExplorerLinkChoices::GetTransport (m_transport.GetSelectedIndex()));
    std::vector<float>  samples;
    float               peak  = 0.0f;



    if (!shown || input != m_meterInput)
    {
        m_meterAudio.reset();
        m_meterInput  = input;
        m_meterFailed = false;
    }

    BAIL_OUT_IF (!shown || m_meterFailed, S_OK);

    if (!m_meterAudio)
    {
        m_meterAudio = std::make_unique<WasapiCassetteAudio>();

        hr = m_meterAudio->Open (CassoExplorerLinkChoices::GetSoundId (m_outputs, m_output.GetSelectedIndex()), input);

        if (FAILED (hr))
        {
            m_meterAudio.reset();
            m_meterFailed = true;
        }

        CHR (hr);
    }

    hr = m_meterAudio->Capture (0, samples);
    CHR (hr);

    for (float sample : samples)
    {
        peak = std::max (peak, fabsf (sample));
    }

    m_peak = std::max (peak, m_peak * kFall);
    m_level.SetLevel (m_peak);
    Invalidate();

Error:
    IGNORE_RETURN_VALUE (hr, S_OK);
}
