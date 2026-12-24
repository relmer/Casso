#pragma once

#include "Pch.h"

#include "Devices/SerialPortDevice.h"
#include "Seams/Win32NetworkAdapters.h"
#include "Ui/Settings/SerialAttachmentChoice.h"

class DxuiHwndSource;
class IHostSerialPorts;
class SettingsPanelState;





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentView
//
//  The controls for one serial connector: the attachment drop-down with a
//  note on what the attachment does, then the chosen attachment's options.
//  A file attachment has its file and Browse; a COM port, the PC's ports,
//  read again each time the list opens, and the baud rate; TCP, connect or
//  listen, the host and the port, and Telnet; the modem, whether incoming
//  calls are allowed, the IP address and port they arrive on, and Telnet.
//  The CassoLink port, TCP port 6500 plus the port or slot number on this
//  PC, is a separate item.
//
//  The choice is a SerialPortDevice string. The options of each of TCP, the
//  modem and the COM port stay set while another attachment is picked, so
//  picking it again stages them.
//
//  The view adopts its controls into the page that has it, and Layout
//  places them from a given point and returns the bottom. Each edit is
//  reported through the change callback, after which the page stages it and
//  lays out again. A port that does not parse, a connection with no host, or
//  a COM port on a PC with no COM ports is an error under the controls. An
//  edit with an error is not staged, so the layout callback is called in
//  place of the change callback.
//
//  The list is the same for a Super Serial Card and a //c port; the kind
//  selects the wording of the notes.
//
////////////////////////////////////////////////////////////////////////////////

class SerialAttachmentView
{
public:
    enum class Kind
    {
        Card,
        BuiltInPort,
    };

    struct Metrics
    {
        int  rowHeight  = 0;
        int  rowGap     = 0;
        int  sectionGap = 0;
        int  noteHeight = 0;
        int  noteWidth  = 0;     // the controls' width when 0
    };

    using BrowseFn   = std::function<bool (bool forOutput, std::string & inOutPath)>;
    using ChangeFn   = std::function<void (const SerialAttachmentChoice & choice)>;
    using AdaptersFn = std::function<HRESULT (std::vector<NetworkAdapter> & outAdapters)>;

    SerialAttachmentView (Kind kind, std::wstring label);

    void  AdoptInto        (DxuiPanel & panel);
    void  SetPopupHost     (DxuiHwndSource * host);
    void  SetSerialPorts   (IHostSerialPorts * ports) { m_ports = ports; }
    void  SetAdapters      (AdaptersFn fn)            { m_listAdapters = std::move (fn); }
    void  SetMachineName   (std::wstring name)        { m_machineName = std::move (name); }
    void  SetTextRenderer  (IDxuiTextRenderer * renderer);
    void  SetOnBrowse      (BrowseFn fn)              { m_onBrowse = std::move (fn); }
    void  SetOnChange      (ChangeFn fn)              { m_onChange = std::move (fn); }

    // Called when an edit that is not staged changes the visible controls.
    void  SetOnLayoutChanged (std::function<void()> fn) { m_onLayoutChanged = std::move (fn); }

    void  SetChoice        (const SerialAttachmentChoice & choice);

    // SetChoice, except that an edit with an error isn't discarded while the
    // staged choice is the one it was made over.
    void  SyncChoice       (const SerialAttachmentChoice & choice);

    // A note under None while it is selected, such as why the connector
    // was emptied; empty for no note.
    void  SetEmptyNote     (std::wstring note)        { m_emptyNote = std::move (note); }

    // A sentence after the ImageWriter II's note on a built-in port; empty
    // for none.
    void  SetPrinterNote   (std::wstring note)        { m_printerNote = std::move (note); }
    void  SetCassoLinkPort (uint16_t port);
    int   Layout           (int x, int y, int labelWidth, int controlsWidth, const Metrics & metrics, const DxuiDpiScaler & scaler);

    const SerialAttachmentChoice &  GetChoice () const { return m_choice; }

    // The control to correct while there is an error, or nullptr.
    IDxuiControl *  GetErrorControl ();
    bool            IsErrorShown    () const { return m_error.IsVisible(); }

    // The device each drop-down item stages, in order, and the note for the
    // item selected.
    std::vector<std::string>  GetDevices () const;
    std::wstring              GetNote    () const { return GetItemNote (m_selected); }

    // The item selected and its main option, such as "COM port COM3", for a
    // one-line description of the connector.
    std::wstring              GetSummary () const;

    // The height Layout adds for the tallest attachment, its note measured
    // by `noteHeightPx`, and the labels of every row, so a page can size and
    // line up its label column for any choice.
    int                        GetLargestHeightPx (const Metrics & metrics, const std::function<int (const std::wstring &)> & noteHeightPx) const;
    std::vector<std::wstring>  GetRowLabels       () const;
    // The attachment drop-down's width for its longest item, so a page can
    // line its drop-downs up.
    float  GetAttachFitWidthPx (IDxuiTextRenderer & text) const { return m_attach.GetFitWidthPx (text); }

    // Test accessors.
    DxuiComboBox        & GetAttachDropdown   () { return m_attach; }
    DxuiComboBox        & GetComPortDropdown  () { return m_comPort; }
    DxuiComboBox        & GetBaudDropdown     () { return m_baud; }
    DxuiComboBox        & GetConnectDropdown  () { return m_connect; }
    DxuiTextInput       & GetHostInput        () { return m_host; }
    DxuiTextInput       & GetPortInput        () { return m_port; }
    DxuiToggle          & GetAnswerToggle     () { return m_answer; }
    DxuiComboBox        & GetAddressDropdown  () { return m_address; }
    DxuiTextInput       & GetListenPortInput  () { return m_listenPort; }
    DxuiCheckbox        & GetTelnetCheckbox   () { return m_telnet; }
    DxuiInfoTip         & GetTelnetInfoTip    () { return m_telnetTip; }
    DxuiButton          & GetBrowseButton     () { return m_browse; }
    const std::wstring  & GetNoteText         () const { return m_noteText; }
    const std::wstring  & GetErrorText        () const { return m_error.GetText(); }
    RECT                  GetErrorBounds      () const { return m_error.GetBounds(); }

    // A port number from 1 to 65535, or, when isZeroAllowed, an empty text
    // for 0.
    static bool  TryParsePort (const std::wstring & text, bool isZeroAllowed, int & outPort);

    // The staged machine's name, such as "Apple //c", or "machine" without
    // one.
    static std::wstring  GetMachineTitle (const SettingsPanelState * state);

    static constexpr uint16_t  kCassoLinkBasePort = 6500;

private:
    // A drop-down item: one exact device string, or one of TCP, the modem
    // and the COM port with the options set below the drop-down.
    struct Item
    {
        std::wstring            label;
        std::string             device;
        SerialPortDevice::Kind  kind     = SerialPortDevice::Kind::None;
        bool                    isExact  = true;
    };

    enum class Error
    {
        None,
        Port,
        AnswerPort,
        Host,
        NoComPort,
    };

    static constexpr int  kConnectChoice = 0;
    static constexpr int  kListenChoice  = 1;

    bool          IsSelected       (const char * device) const;
    bool          IsSelectedKind   (SerialPortDevice::Kind kind) const;
    std::string   GetItemDevice    (int item) const;
    std::wstring  GetItemNote      (int item) const;
    int           FindItem         (const std::string & device) const;
    void          BuildItems       ();
    void          ReadOptions      (const std::string & device);
    void          SyncControls     ();
    void          RefreshComPorts  ();
    void          RefreshAddresses ();
    std::string & GetShownAddress  ();
    Error         FindError        () const;
    void          Stage            ();
    void          Report           ();
    int           MeasureTelnetPx  (const DxuiDpiScaler & scaler) const;
    void          ShowError        (Error error);

    static std::wstring  DescribeDevice (const std::string & device);

    void  OnAttachPicked  (int choice);
    void  OnComPortPicked (int choice);
    void  OnBaudPicked    (int choice);
    void  OnConnectPicked (int choice);
    void  OnHostChanged   (const std::wstring & text);
    void  OnPortChanged   (const std::wstring & text);
    void  OnAnswerChanged (bool isOn);
    void  OnAddressPicked (int choice);
    void  OnListenChanged (const std::wstring & text);
    void  OnTelnetChanged (bool isOn);
    void  OnBrowse        ();

    Kind                        m_kind;
    std::wstring                m_label;
    std::vector<Item>           m_items;
    int                         m_selected      = 0;
    uint16_t                    m_cassoLinkPort = 0;
    SerialAttachmentChoice      m_choice;
    SerialPortDevice            m_tcp;
    bool                        m_isTcpConnect  = false;
    std::string                 m_tcpHost;
    std::string                 m_tcpListenAddress;
    SerialPortDevice            m_modem;
    bool                        m_isAnswering   = false;
    uint16_t                    m_answerPort    = 0;
    std::string                 m_answerAddress;
    std::vector<std::string>    m_addresses;
    AdaptersFn                  m_listAdapters;
    std::wstring                m_machineName   { L"machine" };
    SerialPortDevice            m_com;
    std::vector<std::string>    m_comPortNames;
    std::vector<DWORD>          m_baudRates;
    IHostSerialPorts          * m_ports         = nullptr;
    BrowseFn                    m_onBrowse;
    ChangeFn                    m_onChange;
    std::function<void()>       m_onLayoutChanged;
    std::wstring                m_noteText;
    std::wstring                m_emptyNote;
    std::wstring                m_printerNote;

    DxuiLabel                  m_attachLabel;
    DxuiComboBox               m_attach;
    DxuiLabel                  m_note;
    DxuiLabel                  m_pathLabel;
    DxuiLabel                  m_pathValue;
    DxuiButton                 m_browse;
    DxuiLabel                  m_comPortLabel;
    DxuiComboBox               m_comPort;
    DxuiLabel                  m_baudLabel;
    DxuiComboBox               m_baud;
    DxuiLabel                  m_connectLabel;
    DxuiComboBox               m_connect;
    DxuiLabel                  m_hostLabel;
    DxuiTextInput              m_host;
    DxuiLabel                  m_portLabel;
    DxuiTextInput              m_port;
    DxuiToggle                 m_answer;
    DxuiLabel                  m_addressLabel;
    DxuiComboBox               m_address;
    DxuiLabel                  m_listenPortLabel;
    DxuiTextInput              m_listenPort;
    DxuiCheckbox               m_telnet { L"Telnet" };
    DxuiInfoTip                m_telnetTip;
    IDxuiTextRenderer        * m_textRenderer  = nullptr;
    DxuiInfoBar                m_error;
};
