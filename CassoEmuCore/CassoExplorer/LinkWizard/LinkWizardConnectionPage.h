#pragma once

#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardPageBase.h"
#include "CassoLink/Audio/WasapiCassetteAudio.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardConnectionPage
//
//  The PC's side of the connection, with only the fields of the checked
//  connection, as the connection dialog has them: the COM port and speed
//  for a serial cable, DHCP or an address for a network card, and the sound
//  devices for an audio cable. A Wi-Fi modem dials the PC, so its page lists
//  the PC's addresses and port to dial, and the modem's speed. A serial cable
//  on a Super Serial Card has the card's jumper setting.
//
////////////////////////////////////////////////////////////////////////////////

class LinkWizardConnectionPage : public LinkWizardPageBase
{
public:
    LinkWizardConnectionPage (std::wstring title, CassoLinkWizard & wizard);

    void  OnEnterPage () override;
    void  Layout      (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;

    bool  IsSpeedShown  () const { return m_speed->IsVisible() || m_modemSpeed->IsVisible(); }
    bool  IsPort2Shown  () const { return m_modemPort->IsVisible(); }
    bool  IsJumperShown () const { return m_jumper->IsVisible(); }

    //  A network card's choice of DHCP or an address, and the address and
    //  port boxes.
    DxuiRadioGroup  & GetAddressChoice    () { return *m_addrChoice; }
    DxuiIpv4Input   & GetAddressBox       () { return *m_address; }
    DxuiTextInput   & GetPortBox          () { return *m_netPort; }
    bool              IsAddressErrorShown () const { return m_addrError->IsVisible(); }

    //  In the radio group's order.
    enum class AddressChoice
    {
        Dhcp,
        Typed,
    };

    static constexpr const wchar_t *  kpszHeading   = L"Your PC's side of the connection";
    static constexpr const wchar_t *  kpszSerial    = L"Choose the COM port your serial cable is plugged into. With Any, each port is searched in turn.";
    static constexpr const wchar_t *  kpszPort      = L"COM port";
    static constexpr const wchar_t *  kpszSpeed     = L"Speed";
    static constexpr const wchar_t *  kpszCardAddr  = L"Card address";
    static constexpr const wchar_t *  kpszUseDhcp   = L"Get an address automatically (DHCP)";
    static constexpr const wchar_t *  kpszUseTyped  = L"Use a static IP address:";
    static constexpr const wchar_t *  kpszNetPort   = L"Port";
    static constexpr const wchar_t *  kpszSound     = L"Choose the sound devices your audio cable is plugged into.";
    static constexpr const wchar_t *  kpszOutput    = L"Sound output";
    static constexpr const wchar_t *  kpszInput     = L"Sound input";
    static constexpr const wchar_t *  kpszWifi      = L"There's nothing to set up on your PC. On the computer, have your Wi-Fi modem dial one of these addresses:";
    static constexpr const wchar_t *  kpszDial      = L"{}:{}";
    static constexpr const wchar_t *  kpszModemBaud = L"Choose the speed your Wi-Fi modem is set to:";
    static constexpr const wchar_t *  kpszModemPort = L"Plug your Wi-Fi modem into port 2, the modem port.";
    static constexpr const wchar_t *  kpszJumper    = L"On the Super Serial Card, point the jumper block toward MODEM.";
    static constexpr const wchar_t *  kpszNoAddress = L"Your PC isn't on a network. Connect it to the network your Wi-Fi modem uses.";
    static constexpr const wchar_t *  kpszNone      = L"You haven't checked a connection. Go back and check how the computer connects to your PC.";

    static constexpr int  kLabelWidthDip = 120;
    static constexpr int  kFieldWidthDip = 260;

    //  The radio group is as wide as a label and its field.
    static constexpr int  kChoiceWidthDip = kLabelWidthDip + kGapDip + kFieldWidthDip;

    //  Room for the static IP address option's button and text, left of the box.
    static constexpr int  kStaticOptionWidthDip = 180;
    static constexpr int  kAddressWidthDip      = 130;
    static constexpr int  kPortLabelWidthDip    = 30;
    static constexpr int  kPortWidthDip         = 60;

    static constexpr size_t  kMaxPortDigits = 5;


private:
    DxuiComboBox   * AddCombo     (const wchar_t * label, DxuiLabel *& outLabel, std::function<void (int)> onSelect);
    void             FillLists    ();
    void             OnAddress    ();
    void             OnChoice     (int index);
    void             ShowAddress  ();
    void             ShowMedium   ();
    bool             IsUdp        () const;

    DxuiLabel                       * m_serialNote  = nullptr;
    DxuiLabel                       * m_jumper      = nullptr;
    DxuiLabel                       * m_portLabel   = nullptr;
    DxuiComboBox                    * m_port        = nullptr;
    DxuiLabel                       * m_speedLabel  = nullptr;
    DxuiComboBox                    * m_speed       = nullptr;
    DxuiLabel                       * m_choiceLabel = nullptr;
    DxuiRadioGroup                  * m_addrChoice  = nullptr;
    DxuiIpv4Input                   * m_address     = nullptr;
    DxuiLabel                       * m_netLabel    = nullptr;
    DxuiTextInput                   * m_netPort     = nullptr;
    DxuiLabel                       * m_addrError   = nullptr;
    DxuiLabel                       * m_soundNote   = nullptr;
    DxuiLabel                       * m_outLabel    = nullptr;
    DxuiComboBox                    * m_output      = nullptr;
    DxuiLabel                       * m_inLabel     = nullptr;
    DxuiComboBox                    * m_input       = nullptr;
    DxuiLabel                       * m_wifiNote    = nullptr;
    DxuiLabel                       * m_dial        = nullptr;
    DxuiLabel                       * m_modemPort   = nullptr;
    DxuiLabel                       * m_modemNote   = nullptr;
    DxuiLabel                       * m_modemLabel  = nullptr;
    DxuiComboBox                    * m_modemSpeed  = nullptr;
    DxuiLabel                       * m_none        = nullptr;
    std::vector<AudioDeviceChoice>    m_outputs;
    std::vector<AudioDeviceChoice>    m_inputs;
};
