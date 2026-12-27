#include "Pch.h"

#include "Ui/Settings/SerialAttachmentView.h"
#include "Core/TextEncoding.h"
#include "Seams/IHostSerialPort.h"
#include "Ui/Settings/SettingsPanelState.h"





static constexpr float     s_kNoteFontDp      = 12.0f;
static constexpr int       s_kPortWidthDp     = 90;
static constexpr uint16_t  s_kDefaultTcpPort  = 1977;
static constexpr uint16_t  s_kDefaultModemPort = 6400;
static constexpr char      s_kLoopbackAddress[] = "127.0.0.1";
static constexpr DWORD     s_kBaudRates[]     = { 0, 300, 600, 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200 };

//  Wider than the gap after a plain label, since the checkbox's focus ring
//  extends 6 DIP past its text.
static constexpr int       s_kTelnetTipGapDp  = 8;





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::SerialAttachmentView
//
//  TCP listens on port 1977 until another port or a host is set. The modem
//  uses Telnet until it is turned off. Once incoming calls are allowed, they
//  arrive on port 6400 at every address.
//
////////////////////////////////////////////////////////////////////////////////

SerialAttachmentView::SerialAttachmentView (
    Kind          kind,
    std::wstring  label)
    : m_kind  (kind),
      m_label (std::move (label))
{
    m_tcp.kind       = SerialPortDevice::Kind::Tcp;
    m_tcp.tcpPort    = s_kDefaultTcpPort;
    m_modem.kind     = SerialPortDevice::Kind::Modem;
    m_modem.isTelnet = SerialPortDevice::IsTelnetDefault (SerialPortDevice::Kind::Modem);
    m_com.kind       = SerialPortDevice::Kind::Com;
    m_answerPort     = s_kDefaultModemPort;

    m_connect.SetItems ({ L"Connect to a host", L"Listen for a connection" });

    m_note.SetTextRole    (DxuiTextRole::Muted);
    m_note.SetFontSizeDip (s_kNoteFontDp);
    m_error.SetSeverity   (DxuiInfoBar::Severity::Warning);
    m_error.SetVisible    (false);
    m_answer.SetLabelVisible (true);
    m_telnetTip.SetText (L"Telnet is the protocol most internet BBSes use. With Telnet on, Casso replies to the other "
                         L"end's option requests and removes them from the data. It also converts the bytes Telnet "
                         L"treats specially, $FF and CR, in both directions.\n\n"
                         L"Turn it off when the other end is not a Telnet server, such as another emulator's serial "
                         L"port, so binary transfers arrive exactly as sent.");

    m_attach.SetSelect      ([this] (int picked) { OnAttachPicked (picked); });
    m_comPort.SetSelect     ([this] (int picked) { OnComPortPicked (picked); });
    m_comPort.SetOnOpen     ([this] () { RefreshComPorts(); });
    m_baud.SetSelect        ([this] (int picked) { OnBaudPicked (picked); });
    m_connect.SetSelect     ([this] (int picked) { OnConnectPicked (picked); });
    m_answer.SetOnChange    ([this] (bool isOn) { OnAnswerChanged (isOn); });
    m_address.SetSelect     ([this] (int picked) { OnAddressPicked (picked); });
    m_address.SetOnOpen     ([this] () { RefreshAddresses(); });
    m_host.SetOnChange      ([this] (const std::wstring & text) { OnHostChanged (text); });
    m_port.SetOnChange      ([this] (const std::wstring & text) { OnPortChanged (text); });
    m_listenPort.SetOnChange ([this] (const std::wstring & text) { OnListenChanged (text); });
    m_telnet.SetOnChange    ([this] (bool isOn) { OnTelnetChanged (isOn); });
    m_browse.SetOnClick     ([this] () { OnBrowse(); });

    BuildItems();
    SyncControls();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::AdoptInto
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::AdoptInto (DxuiPanel & panel)
{
    panel.Adopt (m_attachLabel);
    panel.Adopt (m_attach);
    panel.Adopt (m_note);
    panel.Adopt (m_pathLabel);
    panel.Adopt (m_pathValue);
    panel.Adopt (m_browse);
    panel.Adopt (m_comPortLabel);
    panel.Adopt (m_comPort);
    panel.Adopt (m_baudLabel);
    panel.Adopt (m_baud);
    panel.Adopt (m_connectLabel);
    panel.Adopt (m_connect);
    panel.Adopt (m_hostLabel);
    panel.Adopt (m_host);
    panel.Adopt (m_portLabel);
    panel.Adopt (m_port);
    panel.Adopt (m_answer);
    panel.Adopt (m_addressLabel);
    panel.Adopt (m_address);
    panel.Adopt (m_listenPortLabel);
    panel.Adopt (m_listenPort);
    panel.Adopt (m_telnet);
    panel.Adopt (m_telnetTip);
    panel.Adopt (m_error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::SetPopupHost
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::SetPopupHost (DxuiHwndSource * host)
{
    m_attach.SetPopupHost  (host);
    m_comPort.SetPopupHost (host);
    m_baud.SetPopupHost    (host);
    m_connect.SetPopupHost (host);
    m_address.SetPopupHost (host);
    m_telnetTip.SetPopupHost (host);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::SetTextRenderer
//
//  The text boxes measure their text and caret with the window's renderer.
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::SetTextRenderer (IDxuiTextRenderer * renderer)
{
    m_host.SetTextRenderer       (renderer);
    m_port.SetTextRenderer       (renderer);
    m_listenPort.SetTextRenderer (renderer);

    m_textRenderer = renderer;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::SetChoice
//
//  Sets the controls to a staged choice; nothing is reported. A TCP, modem
//  or COM port device sets the options of its attachment. Picking another
//  attachment doesn't change them.
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::SetChoice (const SerialAttachmentChoice & choice)
{
    m_choice = choice;

    ReadOptions (choice.device);
    BuildItems();
    SyncControls();
    ShowError (Error::None);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::SyncChoice
//
//  A page syncs its controls after an edit to another setting, such as a
//  switch on the card, which would otherwise discard the text being corrected.
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::SyncChoice (const SerialAttachmentChoice & choice)
{
    bool  isKept = IsErrorShown() && choice == m_choice;



    if (!isKept)
    {
        SetChoice (choice);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::SetCassoLinkPort
//
//  The TCP port on this PC offered for CassoLink, or 0 for none.
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::SetCassoLinkPort (uint16_t port)
{
    if (port == m_cassoLinkPort)
    {
        return;
    }

    m_cassoLinkPort = port;
    m_selected      = -1;

    BuildItems();
    SyncControls();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::ReadOptions
//
//  Sets the options of the attachment a TCP, modem or COM port device is.
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::ReadOptions (const std::string & device)
{
    SerialPortDevice  parsed;
    HRESULT           hr = SerialPortDevice::Parse (device, parsed);



    if (FAILED (hr))
    {
        return;
    }

    switch (parsed.kind)
    {
        case SerialPortDevice::Kind::Tcp:
            m_tcp          = parsed;
            m_isTcpConnect = !parsed.IsListening();

            if (m_isTcpConnect)
            {
                m_tcpHost = parsed.host;
            }
            else
            {
                m_tcpListenAddress = parsed.listenAddress;
            }

            break;

        case SerialPortDevice::Kind::Modem:
            m_modem       = parsed;
            m_isAnswering = parsed.tcpPort != 0;

            if (m_isAnswering)
            {
                m_answerPort    = parsed.tcpPort;
                m_answerAddress = parsed.listenAddress;
            }

            break;

        case SerialPortDevice::Kind::Com:
            m_com = parsed;
            break;

        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::BuildItems
//
//  None, an empty device, is first, then the ImageWriter II, the loopback
//  plug, the files, the COM port, the CassoLink port, TCP and the modem. A
//  device set outside this list is added at the end.
//
//  The item selected stays selected while it matches the device (see
//  FindItem), so TCP set to the CassoLink port stays TCP. A device set
//  outside the list is added at the end again, at the same index.
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::BuildItems()
{
    std::vector<std::wstring>  labels;
    SerialPortDevice           offer;



    m_items.clear();
    m_items.push_back ({ L"None",                 "" });
    m_items.push_back ({ L"ImageWriter II",       kpszImageWriterDevice });
    m_items.push_back ({ L"Loopback plug",        kpszSerialLoopback });
    m_items.push_back ({ L"Write output to file", kpszSerialFileOut });
    m_items.push_back ({ L"Read input from file", kpszSerialFileIn });
    m_items.push_back ({ L"COM port",             {}, SerialPortDevice::Kind::Com, false });

    if (m_cassoLinkPort != 0)
    {
        offer.kind    = SerialPortDevice::Kind::Tcp;
        offer.tcpPort = m_cassoLinkPort;
        m_items.push_back ({ std::format (L"TCP port {} on this PC", m_cassoLinkPort), SerialPortDevice::Format (offer) });
    }

    m_items.push_back ({ L"TCP connection", {}, SerialPortDevice::Kind::Tcp,   false });
    m_items.push_back ({ L"Modem",          {}, SerialPortDevice::Kind::Modem, false });

    m_selected = FindItem (m_choice.device);

    if (m_selected < 0)
    {
        m_items.push_back ({ DescribeDevice (m_choice.device), m_choice.device });
        m_selected = (int) m_items.size() - 1;
    }

    for (const Item & item : m_items)
    {
        labels.push_back (item.label);
    }

    m_attach.SetItems    (labels);
    m_attach.SetSelected (m_selected);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::FindItem
//
//  The item for a device: the one selected when it matches, else the item
//  with the exact device, else the attachment the device is; -1 for none.
//
////////////////////////////////////////////////////////////////////////////////

int SerialAttachmentView::FindItem (const std::string & device) const
{
    SerialPortDevice  parsed;
    HRESULT           hrParse  = SerialPortDevice::Parse (device, parsed);
    bool              isParsed = SUCCEEDED (hrParse);
    auto              matches  = [&] (const Item & item)
    {
        return item.isExact ? item.device == device : (isParsed && parsed.kind == item.kind);
    };
    int               found    = -1;
    int               i        = 0;



    if (m_selected >= 0 && m_selected < (int) m_items.size() && matches (m_items[(size_t) m_selected]))
    {
        return m_selected;
    }

    for (i = 0; i < (int) m_items.size() && found < 0; i++)
    {
        found = (m_items[(size_t) i].isExact && m_items[(size_t) i].device == device) ? i : -1;
    }

    for (i = 0; i < (int) m_items.size() && found < 0; i++)
    {
        found = (!m_items[(size_t) i].isExact && matches (m_items[(size_t) i])) ? i : -1;
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::IsSelected
//
////////////////////////////////////////////////////////////////////////////////

bool SerialAttachmentView::IsSelected (const char * device) const
{
    bool  isValid = m_selected >= 0 && m_selected < (int) m_items.size();



    return isValid && m_items[(size_t) m_selected].isExact && m_items[(size_t) m_selected].device == device;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::IsSelectedKind
//
//  Whether the item selected is TCP, the modem or the COM port.
//
////////////////////////////////////////////////////////////////////////////////

bool SerialAttachmentView::IsSelectedKind (SerialPortDevice::Kind kind) const
{
    bool  isValid = m_selected >= 0 && m_selected < (int) m_items.size();



    return isValid && !m_items[(size_t) m_selected].isExact && m_items[(size_t) m_selected].kind == kind;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::GetSummary
//
//  The selected item's label, then the option by which one such device
//  differs from another: a file's name without its folder, the COM port,
//  or the TCP host and port.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring SerialAttachmentView::GetSummary() const
{
    bool          isValid = m_selected >= 0 && m_selected < (int) m_items.size();
    bool          isFile  = IsSelected (kpszSerialFileOut) || IsSelected (kpszSerialFileIn);
    std::wstring  summary = isValid ? m_items[(size_t) m_selected].label : std::wstring (L"None");
    std::wstring  option;
    size_t        folder  = 0;



    if (isFile)
    {
        option = TextEncoding::NarrowToWide (m_choice.path);
        folder = option.find_last_of (L"\\/");
        option = (folder == std::wstring::npos) ? option : option.substr (folder + 1);
    }
    else if (IsSelectedKind (SerialPortDevice::Kind::Com))
    {
        option = m_com.comPort;
    }
    else if (IsSelectedKind (SerialPortDevice::Kind::Tcp) && m_isTcpConnect)
    {
        option = std::format (L"{}:{}", TextEncoding::NarrowToWide (m_tcpHost), m_tcp.tcpPort);
    }
    else if (IsSelectedKind (SerialPortDevice::Kind::Tcp))
    {
        option = std::format (L"port {}", m_tcp.tcpPort);
    }

    return option.empty() ? summary : summary + L" " + option;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::GetItemDevice
//
//  The device string an item stages.
//
////////////////////////////////////////////////////////////////////////////////

std::string SerialAttachmentView::GetItemDevice (int item) const
{
    SerialPortDevice  tcp    = m_tcp;
    SerialPortDevice  modem  = m_modem;
    std::string       device;



    if (item < 0 || item >= (int) m_items.size())
    {
        return device;
    }

    switch (m_items[(size_t) item].isExact ? SerialPortDevice::Kind::None : m_items[(size_t) item].kind)
    {
        case SerialPortDevice::Kind::Tcp:
            tcp.host          = m_isTcpConnect ? m_tcpHost : std::string();
            tcp.listenAddress = m_isTcpConnect ? std::string() : m_tcpListenAddress;
            device            = SerialPortDevice::Format (tcp);
            break;

        case SerialPortDevice::Kind::Modem:
            modem.tcpPort = m_isAnswering ? m_answerPort : 0;
            modem.listenAddress = m_isAnswering ? m_answerAddress : std::string();
            device              = SerialPortDevice::Format (modem);
            break;

        case SerialPortDevice::Kind::Com:
            device = SerialPortDevice::Format (m_com);
            break;

        default:
            device = m_items[(size_t) item].device;
            break;
    }

    return device;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::GetDevices
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> SerialAttachmentView::GetDevices() const
{
    std::vector<std::string>  devices;
    int                       i       = 0;



    for (i = 0; i < (int) m_items.size(); i++)
    {
        devices.push_back (GetItemDevice (i));
    }

    return devices;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::SyncControls
//
//  Every control to the item selected and the options.
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::SyncControls()
{
    std::vector<std::wstring>  rateLabels;
    int                        rateSelected = -1;
    size_t                     i            = 0;



    m_attach.SetSelected  (m_selected);
    m_connect.SetSelected (m_isTcpConnect ? kConnectChoice : kListenChoice);
    m_host.SetText        (TextEncoding::NarrowToWide (m_tcpHost));
    m_port.SetText        (std::format (L"{}", m_tcp.tcpPort));
    m_answer.SetChecked   (m_isAnswering);
    m_listenPort.SetText  (std::format (L"{}", m_answerPort));
    m_telnet.SetChecked   (IsSelectedKind (SerialPortDevice::Kind::Modem) ? m_modem.isTelnet : m_tcp.isTelnet);
    m_pathValue.SetText   (m_choice.path.empty() ? std::wstring (L"(none chosen)") : TextEncoding::NarrowToWide (m_choice.path));

    m_baudRates.assign (std::begin (s_kBaudRates), std::end (s_kBaudRates));

    if (std::find (m_baudRates.begin(), m_baudRates.end(), m_com.baud) == m_baudRates.end())
    {
        m_baudRates.push_back (m_com.baud);
    }

    for (i = 0; i < m_baudRates.size(); i++)
    {
        rateLabels.push_back ((m_baudRates[i] == 0) ? std::wstring (L"Set by the program") : std::format (L"{}", m_baudRates[i]));
        rateSelected = (m_baudRates[i] == m_com.baud) ? (int) i : rateSelected;
    }

    m_baud.SetItems    (rateLabels);
    m_baud.SetSelected (rateSelected);

    RefreshComPorts();
    RefreshAddresses();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::RefreshComPorts
//
//  The ports present now, with the staged one added when it is not, so a
//  choice made while an adapter was plugged in is listed.
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::RefreshComPorts()
{
    HRESULT                    hr       = S_OK;
    std::string                staged   = TextEncoding::WideToNarrow (m_com.comPort);
    std::vector<std::wstring>  items;
    int                        selected = -1;
    size_t                     i        = 0;
    bool                       isListed = false;



    m_comPortNames.clear();

    if (m_ports != nullptr)
    {
        hr = m_ports->EnumeratePorts (m_comPortNames);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    isListed = std::find (m_comPortNames.begin(), m_comPortNames.end(), staged) != m_comPortNames.end();

    if (!isListed && !staged.empty())
    {
        m_comPortNames.push_back (staged);
    }

    for (i = 0; i < m_comPortNames.size(); i++)
    {
        items.push_back (TextEncoding::NarrowToWide (m_comPortNames[i]) + ((!isListed && m_comPortNames[i] == staged) ? L" (not present)" : L""));
        selected = (m_comPortNames[i] == staged) ? (int) i : selected;
    }

    if (items.empty())
    {
        items.push_back (L"(no COM ports)");
    }

    m_comPort.SetItems    (items);
    m_comPort.SetSelected (selected);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::RefreshAddresses
//
//  Every address, then this PC's loopback address, then the address of each
//  network adapter that is up. The staged address is added when no adapter
//  has it, so a choice made on another network is listed.
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::RefreshAddresses()
{
    HRESULT                      hr       = S_OK;
    std::vector<NetworkAdapter>  adapters;
    std::vector<std::wstring>    items    = { L"All addresses (0.0.0.0)", L"Only programs on this PC (127.0.0.1)" };
    std::string                  address;
    int                          selected = -1;
    size_t                       i        = 0;
    bool                         isListed = false;
    const std::string          & shown    = GetShownAddress();



    m_addresses = { std::string(), s_kLoopbackAddress };

    if (m_listAdapters)
    {
        hr = m_listAdapters (adapters);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    for (const NetworkAdapter & adapter : adapters)
    {
        address = std::format ("{}.{}.{}.{}", adapter.address[0], adapter.address[1], adapter.address[2], adapter.address[3]);

        if (std::find (m_addresses.begin(), m_addresses.end(), address) == m_addresses.end())
        {
            m_addresses.push_back (address);
            items.push_back (TextEncoding::NarrowToWide (address));
        }
    }

    isListed = std::find (m_addresses.begin(), m_addresses.end(), shown) != m_addresses.end();

    if (!isListed)
    {
        m_addresses.push_back (shown);
        items.push_back (TextEncoding::NarrowToWide (shown) + L" (not present)");
    }

    for (i = 0; i < m_addresses.size(); i++)
    {
        selected = (m_addresses[i] == shown) ? (int) i : selected;
    }

    m_address.SetItems    (items);
    m_address.SetSelected (selected);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::GetShownAddress
//
//  The address in the IP address drop-down: TCP's listen address when TCP
//  is chosen, otherwise the modem's.
//
////////////////////////////////////////////////////////////////////////////////

std::string & SerialAttachmentView::GetShownAddress()
{
    return IsSelectedKind (SerialPortDevice::Kind::Tcp) ? m_tcpListenAddress : m_answerAddress;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::Layout
//
//  The attachment row and its note, then the rows of the chosen
//  attachment's options; the rows of the others are hidden.
//
////////////////////////////////////////////////////////////////////////////////

int SerialAttachmentView::Layout (
    int                     x,
    int                     y,
    int                     labelWidth,
    int                     controlsWidth,
    const Metrics         & metrics,
    const DxuiDpiScaler   & scaler)
{
    int   controlsX   = x + labelWidth;
    int   portWidth   = scaler.ToPx (s_kPortWidthDp);
    bool  isFile      = IsSelected (kpszSerialFileOut) || IsSelected (kpszSerialFileIn);
    bool  isComPort   = IsSelectedKind (SerialPortDevice::Kind::Com);
    bool  isTcp       = IsSelectedKind (SerialPortDevice::Kind::Tcp);
    bool  isModem     = IsSelectedKind (SerialPortDevice::Kind::Modem);
    bool  isConnect   = isTcp && m_isTcpConnect;
    bool  isListen    = isTcp && !m_isTcpConnect;
    int   errorWidth  = labelWidth + controlsWidth;
    int   noteWidth   = (metrics.noteWidth > 0) ? metrics.noteWidth : controlsWidth;
    int   telnetWidth = MeasureTelnetPx (scaler);
    int   glyphPx     = (int) std::ceil (scaler.ToPxf (DxuiInfoTip::kGlyphDip));
    int   tipLeft     = controlsX + telnetWidth + scaler.ToPx (s_kTelnetTipGapDp) - (metrics.rowHeight - glyphPx) / 2;
    auto  row        = [&] (DxuiLabel & label, const wchar_t * text, IDxuiControl * control, int width, bool isShown)
    {
        label.SetVisible (isShown);
        label.SetText    (text);
        label.Layout     ({ x, y, x + labelWidth, y + metrics.rowHeight }, scaler);

        if (control != nullptr)
        {
            control->SetVisible (isShown);
            control->Layout     ({ controlsX, y, controlsX + width, y + metrics.rowHeight }, scaler);
        }

        if (isShown)
        {
            y += metrics.rowHeight + metrics.rowGap;
        }
    };



    row (m_attachLabel, m_label.c_str(), &m_attach, controlsWidth, true);

    m_noteText = GetItemNote (m_selected);
    m_note.SetVisible (!m_noteText.empty());
    m_note.SetText    (m_noteText);
    m_note.Layout     ({ controlsX, y, controlsX + noteWidth, y + metrics.noteHeight }, scaler);

    if (!m_noteText.empty())
    {
        y += metrics.noteHeight + metrics.sectionGap;
    }

    row (m_pathLabel, L"File:", &m_pathValue, controlsWidth, isFile);

    m_browse.SetLabel   (L"Browse...");
    m_browse.SetVisible (isFile);
    m_browse.Layout     ({ controlsX, y, controlsX + scaler.ToPx (DxuiButtonRow::GetWidthForLabel (L"Browse...")), y + metrics.rowHeight }, scaler);

    if (isFile)
    {
        y += metrics.rowHeight + metrics.rowGap;
    }

    row (m_comPortLabel,    L"COM port:",    &m_comPort,    controlsWidth, isComPort);
    row (m_baudLabel,       L"Baud rate:",   &m_baud,       controlsWidth, isComPort);
    row (m_connectLabel,    L"Connection:",  &m_connect,    controlsWidth, isTcp);
    row (m_hostLabel,       L"Host:",        &m_host,       controlsWidth, isConnect);

    m_address.SetEnabled (isTcp || m_isAnswering);

    if (isTcp)
    {
        row (m_addressLabel, L"IP address:", &m_address, controlsWidth, isListen);
    }

    row (m_portLabel,       L"Port:",        &m_port,       portWidth,     isTcp);

    m_answer.SetVisible (isModem);
    m_answer.SetLabel   (L"Allow incoming calls");
    m_answer.Layout     ({ controlsX, y, controlsX + controlsWidth, y + metrics.rowHeight }, scaler);

    if (isModem)
    {
        y += metrics.rowHeight + metrics.rowGap;
    }

    m_listenPort.SetEnabled (m_isAnswering);

    if (!isTcp)
    {
        row (m_addressLabel, L"IP address:", &m_address, controlsWidth, isModem);
    }

    row (m_listenPortLabel, L"Port:",        &m_listenPort, portWidth,     isModem);

    m_telnet.SetVisible (isTcp || isModem);
    m_telnet.Layout     ({ controlsX, y, controlsX + telnetWidth, y + metrics.rowHeight }, scaler);

    m_telnetTip.SetVisible (isTcp || isModem);
    m_telnetTip.SetRect    ({ tipLeft, y, tipLeft + metrics.rowHeight, y + metrics.rowHeight });
    m_telnetTip.Layout     (m_telnetTip.GetBounds(), scaler);

    if (isTcp || isModem)
    {
        y += metrics.rowHeight + metrics.rowGap;
    }

    if (m_error.IsVisible())
    {
        int  errorHeight = (int) std::ceil (m_error.GetPreferredHeightPx ((float) errorWidth, scaler));

        m_error.Layout ({ x, y, x + errorWidth, y + errorHeight }, scaler);
        y += errorHeight + metrics.rowGap;
    }

    return y;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::MeasureTelnetPx
//
//  The Telnet checkbox's box, the gap after it, and its text, so the info
//  tip follows the text. Without a renderer, an average glyph width per
//  character is used.
//
////////////////////////////////////////////////////////////////////////////////

int SerialAttachmentView::MeasureTelnetPx (const DxuiDpiScaler & scaler) const
{
    constexpr float  kBoxAndGapDp  = 22.0f;     // DxuiCheckbox's 16-DIP box and 6-DIP gap
    constexpr float  kFontDp       = 13.0f;     // DxuiCheckbox's text size
    constexpr int    kGlyphWidthDp = 7;
    HRESULT          hr            = S_OK;
    float            widthPx       = 0.0f;
    float            heightPx      = 0.0f;



    if (m_textRenderer != nullptr)
    {
        hr = m_textRenderer->MeasureString (m_telnet.GetLabel().c_str(), scaler.ToPxf (kFontDp), DxuiTheme::GetUiFace(), widthPx, heightPx);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    if (widthPx <= 0.0f)
    {
        widthPx = (float) (m_telnet.GetLabel().size() * scaler.ToPx (kGlyphWidthDp));
    }

    return (int) std::ceil (scaler.ToPxf (kBoxAndGapDp) + widthPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::GetLargestHeightPx
//
//  The height Layout returns past `y` for the tallest attachment: its note
//  wrapped by `noteHeightPx`, then its options. TCP and the modem have the
//  most rows: connection, host or IP address, port and Telnet, and incoming
//  calls, IP address, port and Telnet.
//
////////////////////////////////////////////////////////////////////////////////

int SerialAttachmentView::GetLargestHeightPx (
    const Metrics                                    & metrics,
    const std::function<int (const std::wstring &)>  & noteHeightPx) const
{
    constexpr int  kMostRows       = 4;
    constexpr int  kTwoRows        = 2;
    int            row             = metrics.rowHeight + metrics.rowGap;
    int            largest         = 0;
    int            i               = 0;



    for (i = 0; i < (int) m_items.size(); i++)
    {
        const Item &  item   = m_items[(size_t) i];
        std::wstring  note   = GetItemNote (i);
        int           height = row;
        bool          isFile = item.isExact && (item.device == kpszSerialFileOut || item.device == kpszSerialFileIn);

        if (!note.empty())
        {
            height += noteHeightPx (note) + metrics.sectionGap;
        }

        if (!item.isExact && (item.kind == SerialPortDevice::Kind::Tcp || item.kind == SerialPortDevice::Kind::Modem))
        {
            height += kMostRows * row;
        }
        else if (isFile || !item.isExact)
        {
            height += kTwoRows * row;
        }

        largest = std::max (largest, height);
    }

    return largest;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::GetRowLabels
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> SerialAttachmentView::GetRowLabels() const
{
    return { m_label, L"File:", L"COM port:", L"Baud rate:", L"Connection:", L"Host:", L"Port:", L"IP address:" };
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::GetItemNote
//
//  What each attachment does with the connector's lines. None has the note
//  the page set for an empty connector, while it is selected.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring SerialAttachmentView::GetItemNote (int item) const
{
    const wchar_t  * owner = (m_kind == Kind::Card) ? L"card" : L"port";
    std::wstring     note;
    std::string      device;



    if (item < 0 || item >= (int) m_items.size())
    {
        return note;
    }

    device = m_items[(size_t) item].device;

    if (!m_items[(size_t) item].isExact)
    {
        switch (m_items[(size_t) item].kind)
        {
            case SerialPortDevice::Kind::Com:
                note = std::format (L"The {}'s data, baud rate, format and handshake lines are wired to a PC serial port.", owner);
                break;

            case SerialPortDevice::Kind::Tcp:
                note = L"Data passes over a TCP connection, made to a host or accepted on a port. DCD and DSR are on while it is open.";
                break;

            case SerialPortDevice::Kind::Modem:
                note = std::format (L"Programs on the {0} can dial out by sending \"ATDT host:port\". Programs can call into the {0} "
                                    L"by connecting to the IP address and port below, which makes the modem send RING.", m_machineName);
                break;

            default:
                break;
        }
    }
    else if (device == kpszSerialLoopback)
    {
        note = std::format (L"TX is wired back to RX, RTS to CTS, and DTR to DSR and DCD, so what the {} sends comes back into it.", owner);
    }
    else if (device == kpszSerialFileOut)
    {
        note = std::format (L"All data the {} sends is appended to the file below.", owner);
    }
    else if (device == kpszSerialFileIn)
    {
        note = std::format (L"The file below is sent to the {} at its baud rate, once a program turns the {}'s receiver on.", owner, owner);
    }
    else if (device == kpszImageWriterDevice)
    {
        note = (m_kind == Kind::Card) ? L"The ImageWriter II requires printer mode."
                                      : L"What the port sends is printed on the emulated ImageWriter II.";

        if (m_kind != Kind::Card && !m_printerNote.empty())
        {
            note += L" " + m_printerNote;
        }
    }
    else if (device.starts_with ("tcp:"))
    {
        note = std::format (L"A program on this PC, such as Casso Explorer's CassoLink, connects to this port. Bytes arrive at the {} at its baud rate.", owner);
    }
    else if (device.empty() && item == m_selected)
    {
        note = m_emptyNote;
    }

    return note;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::DescribeDevice
//
//  The label of a device set outside the list. A device that does not parse
//  is displayed verbatim.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring SerialAttachmentView::DescribeDevice (const std::string & device)
{
    return (device == kpszImageWriterDevice) ? std::wstring (L"ImageWriter II") : TextEncoding::NarrowToWide (device);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::GetMachineTitle
//
////////////////////////////////////////////////////////////////////////////////

std::wstring SerialAttachmentView::GetMachineTitle (const SettingsPanelState * state)
{
    std::string  name;



    if (state != nullptr && state->GetDefaultJson().HasString ("name", name) && !name.empty())
    {
        return TextEncoding::NarrowToWide (name);
    }

    return L"machine";
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::TryParsePort
//
////////////////////////////////////////////////////////////////////////////////

bool SerialAttachmentView::TryParsePort (
    const std::wstring  & text,
    bool                  isZeroAllowed,
    int                 & outPort)
{
    constexpr int     kMaxPort   = 65535;
    constexpr int     kDecimal   = 10;
    constexpr size_t  kMaxDigits = 5;
    int               value      = 0;
    bool              isNumeric  = !text.empty() && text.size() <= kMaxDigits && std::all_of (text.begin(), text.end(), [] (wchar_t ch) { return ch >= L'0' && ch <= L'9'; });



    if (text.empty() && isZeroAllowed)
    {
        outPort = 0;
        return true;
    }

    if (!isNumeric)
    {
        return false;
    }

    for (wchar_t ch : text)
    {
        value = value * kDecimal + (ch - L'0');
    }

    if (value < 1 || value > kMaxPort)
    {
        return false;
    }

    outPort = value;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::FindError
//
//  The first error in the options of the item selected. The text of every
//  visible box is checked, so an edit to one option doesn't clear an error in
//  another.
//
////////////////////////////////////////////////////////////////////////////////

SerialAttachmentView::Error SerialAttachmentView::FindError() const
{
    Error  error    = Error::None;
    bool   isTcp    = IsSelectedKind (SerialPortDevice::Kind::Tcp);
    bool   isModem  = IsSelectedKind (SerialPortDevice::Kind::Modem);
    bool   isCom    = IsSelectedKind (SerialPortDevice::Kind::Com);
    int    port     = 0;
    bool   isPort   = TryParsePort (m_port.GetText(), false, port);
    bool   isAnswer = TryParsePort (m_listenPort.GetText(), false, port);



    if (isTcp && m_isTcpConnect && m_tcpHost.empty())
    {
        error = Error::Host;
    }
    else if (isTcp && !isPort)
    {
        error = Error::Port;
    }
    else if (isModem && m_isAnswering && !isAnswer)
    {
        error = Error::AnswerPort;
    }
    else if (isCom && m_com.comPort.empty())
    {
        error = Error::NoComPort;
    }

    return error;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::GetErrorControl
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * SerialAttachmentView::GetErrorControl()
{
    IDxuiControl  * control = nullptr;



    switch (FindError())
    {
        case Error::Host:
            control = &m_host;
            break;

        case Error::Port:
            control = &m_port;
            break;

        case Error::AnswerPort:
            control = &m_listenPort;
            break;

        case Error::NoComPort:
            control = &m_attach;
            break;

        default:
            break;
    }

    return control;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::Stage
//
//  Stages the item selected with its options. Options with an error are not
//  staged, and the error is displayed until it is corrected.
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::Stage()
{
    Error  error = FindError();



    ShowError (error);

    if (error != Error::None)
    {
        if (m_onLayoutChanged)
        {
            m_onLayoutChanged();
        }

        return;
    }

    m_choice.device = GetItemDevice (m_selected);

    if (!IsSelected (kpszSerialFileOut) && !IsSelected (kpszSerialFileIn))
    {
        m_choice.path.clear();
    }

    Report();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::Report
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::Report()
{
    if (m_onChange)
    {
        m_onChange (m_choice);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::ShowError
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::ShowError (Error error)
{
    switch (error)
    {
        case Error::Port:
        case Error::AnswerPort:
            m_error.SetText (L"Invalid port number\nA port number is from 1 to 65535.");
            break;

        case Error::Host:
            m_error.SetText (L"No host\nType the name or address of the host to connect to.");
            break;

        case Error::NoComPort:
            m_error.SetText (L"No COM port\nThis PC has no COM ports.");
            break;

        default:
            break;
    }

    m_error.SetVisible (error != Error::None);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::OnAttachPicked
//
//  The path stays with the file attachments only. A COM port with none
//  chosen takes the first one present.
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::OnAttachPicked (int choice)
{
    bool  isValid = choice >= 0 && choice < (int) m_items.size();



    if (!isValid)
    {
        return;
    }

    m_selected = choice;

    if (IsSelectedKind (SerialPortDevice::Kind::Com) && m_com.comPort.empty())
    {
        RefreshComPorts();

        if (!m_comPortNames.empty())
        {
            m_com.comPort = TextEncoding::NarrowToWide (m_comPortNames.front());
        }
    }

    SyncControls();
    Stage();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::OnComPortPicked
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::OnComPortPicked (int choice)
{
    if (choice >= 0 && choice < (int) m_comPortNames.size())
    {
        m_com.comPort = TextEncoding::NarrowToWide (m_comPortNames[(size_t) choice]);
        Stage();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::OnBaudPicked
//
//  The first rate, 0, follows the rate the program sets.
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::OnBaudPicked (int choice)
{
    if (choice >= 0 && choice < (int) m_baudRates.size())
    {
        m_com.baud = m_baudRates[(size_t) choice];
        Stage();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::OnConnectPicked
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::OnConnectPicked (int choice)
{
    m_isTcpConnect = choice == kConnectChoice;
    Stage();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::OnHostChanged
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::OnHostChanged (const std::wstring & text)
{
    m_tcpHost = TextEncoding::WideToNarrow (text);
    Stage();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::OnPortChanged
//
//  A port that does not parse is not staged. Stage displays the error.
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::OnPortChanged (const std::wstring & text)
{
    int   port     = 0;
    bool  isParsed = TryParsePort (text, false, port);



    if (isParsed)
    {
        m_tcp.tcpPort = (uint16_t) port;
    }

    Stage();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::OnAnswerChanged
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::OnAnswerChanged (bool isOn)
{
    m_isAnswering = isOn;
    Stage();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::OnAddressPicked
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::OnAddressPicked (int choice)
{
    if (choice >= 0 && choice < (int) m_addresses.size())
    {
        GetShownAddress() = m_addresses[(size_t) choice];
        Stage();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::OnListenChanged
//
//  A port that does not parse is not staged. Stage displays the error.
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::OnListenChanged (const std::wstring & text)
{
    int   port     = 0;
    bool  isParsed = TryParsePort (text, false, port);



    if (isParsed)
    {
        m_answerPort = (uint16_t) port;
    }

    Stage();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::OnTelnetChanged
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::OnTelnetChanged (bool isOn)
{
    if (IsSelectedKind (SerialPortDevice::Kind::Modem))
    {
        m_modem.isTelnet = isOn;
    }
    else
    {
        m_tcp.isTelnet = isOn;
    }

    Stage();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView::OnBrowse
//
////////////////////////////////////////////////////////////////////////////////

void SerialAttachmentView::OnBrowse()
{
    std::string  path    = m_choice.path;
    bool         isFound = m_onBrowse && m_onBrowse (IsSelected (kpszSerialFileOut), path);



    if (isFound)
    {
        m_choice.path = path;
        SyncControls();
        Report();
    }
}
