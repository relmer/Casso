#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardConnectionPage.h"
#include "CassoExplorer/CassoExplorerLinkDialog.h"
#include "CassoExplorer/CassoLinkWizard.h"
#include "CassoExplorer/ILinkWizardHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardConnectionPage::LinkWizardConnectionPage
//
////////////////////////////////////////////////////////////////////////////////

LinkWizardConnectionPage::LinkWizardConnectionPage (std::wstring title, CassoLinkWizard & wizard)
    : LinkWizardPageBase (std::move (title), wizard)
{
    Row  choiceRow;
    Row  fieldRow;



    AddHeading (kpszHeading);

    m_serialNote = AddText  (kpszSerial);
    m_jumper     = AddText  (kpszJumper);
    m_port       = AddCombo (kpszPort,  m_portLabel,  [this] (int index) { m_wizard.GetFields().comPortIndex = index; });
    m_speed      = AddCombo (kpszSpeed, m_speedLabel, [this] (int index) { m_wizard.GetFields().speedIndex   = index; });

    m_speed->SetItems (CassoExplorerLinkChoices::GetSpeedLabels());

    m_choiceLabel = AddText (kpszCardAddr);
    m_addrChoice  = CreateChild<DxuiRadioGroup>();
    m_address     = CreateChild<DxuiIpv4Input>();
    m_netLabel    = CreateChild<DxuiLabel> (std::wstring (kpszNetPort));
    m_netPort     = CreateChild<DxuiTextInput>();

    m_addrChoice->SetOptions  ({ DxuiRadioOption { {}, kpszUseDhcp }, DxuiRadioOption { {}, kpszUseTyped } });
    m_addrChoice->SetOnChange ([this] (int index) { OnChoice (index); });

    m_address->SetOnChange       ([this] (const std::wstring &) { OnAddress(); });
    m_address->SetOnPortPasted   ([this] (const std::wstring & port) { m_netPort->SetText (port); OnAddress(); });
    m_address->SetOnFocusChanged ([this] (bool) { ShowAddress(); });

    m_netPort->SetOnChange          ([this] (const std::wstring &) { OnAddress(); });
    m_netPort->SetMaxLength         (kMaxPortDigits);
    m_netPort->SetPlaceholder       (CassoExplorerLinkChoices::kDefaultNetPort);
    m_netPort->SetPlaceholderItalic (true);

    choiceRow.control   = m_addrChoice;
    choiceRow.widthDip  = kChoiceWidthDip;
    choiceRow.heightDip = kRowHeightDip * (int) m_addrChoice->GetOptions().size() + kGapDip;
    AddRow (choiceRow);

    fieldRow.control  = m_address;
    fieldRow.widthDip = kAddressWidthDip;
    fieldRow.isBeside = true;
    AddRow (fieldRow);

    m_addrError = AddText (std::wstring(), kStaticOptionWidthDip + kGapDip);
    m_addrError->SetTextRole (DxuiTextRole::Error);

    m_soundNote = AddText  (kpszSound);
    m_output    = AddCombo (kpszOutput, m_outLabel, [this] (int index) { m_wizard.GetFields().outputId = CassoExplorerLinkChoices::GetSoundId (m_outputs, index); });
    m_input     = AddCombo (kpszInput,  m_inLabel,  [this] (int index) { m_wizard.GetFields().inputId  = CassoExplorerLinkChoices::GetSoundId (m_inputs,  index); });

    m_wifiNote = AddText (kpszWifi);
    m_dial     = AddText (std::wstring(), kIndentDip);

    m_modemPort  = AddText  (kpszModemPort);
    m_modemNote  = AddText  (kpszModemBaud);
    m_modemSpeed = AddCombo (kpszSpeed, m_modemLabel, [this] (int index) { m_wizard.GetFields().wifiSpeedIndex = index; });
    m_modemSpeed->SetItems (CassoExplorerLinkChoices::GetSpeedLabels());

    m_none = AddText (kpszNone);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardConnectionPage::AddCombo
//
//  A label with its drop-down beside it.
//
////////////////////////////////////////////////////////////////////////////////

DxuiComboBox * LinkWizardConnectionPage::AddCombo (const wchar_t * label, DxuiLabel *& outLabel, std::function<void (int)> onSelect)
{
    DxuiComboBox  * combo = nullptr;
    Row             labelRow;
    Row             comboRow;



    outLabel = CreateChild<DxuiLabel> (std::wstring (label));
    combo    = CreateChild<DxuiComboBox>();
    combo->SetPopupHost (m_wizard.GetPopupHost());
    combo->SetSelect (std::move (onSelect));

    labelRow.control  = outLabel;
    labelRow.widthDip = kLabelWidthDip;
    comboRow.control  = combo;
    comboRow.widthDip = kFieldWidthDip;
    comboRow.isBeside = true;

    AddRow (labelRow);
    AddRow (comboRow);

    return combo;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardConnectionPage::Layout
//
//  Each radio option is one row tall. The address box, which follows the
//  radio group in the page's rows, is moved beside the second option, with
//  the port's label and box after it.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardConnectionPage::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    std::vector<DxuiRadioOption>  options  = m_addrChoice->GetOptions();
    RECT                          choicePx = {};
    RECT                          fieldPx  = {};
    int                           rowPx    = scaler.ToPx (kRowHeightDip);
    int                           top      = 0;



    LinkWizardPageBase::Layout (boundsPx, scaler);

    if (!m_addrChoice->IsVisible())
    {
        return;
    }

    choicePx     = m_addrChoice->GetBounds();
    fieldPx.left = choicePx.left + scaler.ToPx (kStaticOptionWidthDip) + scaler.ToPx (kGapDip);
    top          = choicePx.top;

    for (DxuiRadioOption & option : options)
    {
        option.rect = RECT { choicePx.left, top, choicePx.right, top + rowPx };
        top        += rowPx + scaler.ToPx (kGapDip);
    }

    options.back().rect.right = fieldPx.left;

    fieldPx.top    = options.back().rect.top;
    fieldPx.right  = fieldPx.left + scaler.ToPx (kAddressWidthDip);
    fieldPx.bottom = options.back().rect.bottom;

    m_addrChoice->SetOptions (std::move (options));
    m_address->Layout (fieldPx, scaler);

    fieldPx.left  = fieldPx.right + scaler.ToPx (kGapDip);
    fieldPx.right = fieldPx.left  + scaler.ToPx (kPortLabelWidthDip);
    m_netLabel->Layout (fieldPx, scaler);

    fieldPx.left  = fieldPx.right;
    fieldPx.right = fieldPx.left + scaler.ToPx (kPortWidthDip);
    m_netPort->Layout (fieldPx, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardConnectionPage::OnEnterPage
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardConnectionPage::OnEnterPage()
{
    FillLists();
    ShowMedium();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardConnectionPage::FillLists
//
//  The PC's COM ports and sound devices, read each time the page opens, so
//  an adapter plugged in since is listed. A list that can't be read is
//  left empty, with Any or the default device. On an Apple ///, a serial
//  speed above 115,200 baud is changed to 115,200.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardConnectionPage::FillLists()
{
    HRESULT                       hr     = S_OK;
    LinkWizardConnectionFields  & fields = m_wizard.GetFields();
    ILinkWizardHost             & host   = m_wizard.GetHost();
    std::vector<std::wstring>     addresses;
    std::wstring                  dial;
    std::wstring                  address;
    std::wstring                  port;



    fields.comPorts.clear();
    hr = host.ListComPorts (fields.comPorts);
    IGNORE_RETURN_VALUE (hr, S_OK);

    m_port->SetItems     (CassoExplorerLinkChoices::GetPortLabels (LinkTransport::Serial, fields.comPorts));
    m_port->SetSelected  (fields.comPortIndex);
    fields.speedIndex = LinkWizardRoutes::GetSpeedIndex (m_wizard.GetChecklist(), fields.speedIndex);
    m_speed->SetSelected (fields.speedIndex);

    m_modemSpeed->SetSelected (fields.wifiSpeedIndex);

    m_outputs.clear();
    m_inputs.clear();

    hr = host.ListAudioDevices (false, m_outputs);
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = host.ListAudioDevices (true, m_inputs);
    IGNORE_RETURN_VALUE (hr, S_OK);

    m_output->SetItems    (CassoExplorerLinkChoices::GetSoundLabels (m_outputs));
    m_output->SetSelected (CassoExplorerLinkChoices::GetSoundIndex (m_outputs, fields.outputId));
    m_input->SetItems     (CassoExplorerLinkChoices::GetSoundLabels (m_inputs));
    m_input->SetSelected  (CassoExplorerLinkChoices::GetSoundIndex (m_inputs, fields.inputId));

    CassoExplorerLinkChoices::SplitAddress (fields.address, address, port);
    m_address->SetText (address);
    m_netPort->SetText (port);

    for (DxuiTextInput * box : std::initializer_list<DxuiTextInput *> { m_address, m_netPort })
    {
        box->SetHwnd         (m_wizard.GetHwnd());
        box->SetTextRenderer (m_wizard.GetTextRenderer());
    }

    addresses = host.GetPcAddresses();

    for (const std::wstring & pcAddress : addresses)
    {
        dial += (dial.empty() ? L"" : L"\n") + std::vformat (kpszDial, std::make_wformat_args (pcAddress, CassoLinkSettings::kModemPort));
    }

    m_dial->SetText (dial.empty() ? std::wstring (kpszNoAddress) : dial);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardConnectionPage::IsUdp
//
//  Whether the address is an Uthernet's or a LANceGS's, which the link and
//  ADTPro both use over UDP.
//
////////////////////////////////////////////////////////////////////////////////

bool LinkWizardConnectionPage::IsUdp() const
{
    const LinkWizardChecklist  & checklist = m_wizard.GetChecklist();



    return LinkWizardRoutes::GetMedium (checklist) == LinkWizardMedium::Uthernet
        || LinkWizardRoutes::GetAdtProMedium (checklist) == LinkWizardMedium::Uthernet;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardConnectionPage::OnAddress
//
//  The address field has the port after a colon only when one is typed.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardConnectionPage::OnAddress()
{
    const std::wstring  & port = m_netPort->GetText();



    m_wizard.GetFields().address = m_address->GetText() + (port.empty() ? std::wstring() : L":" + port);

    ShowAddress();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardConnectionPage::OnChoice
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardConnectionPage::OnChoice (int index)
{
    m_wizard.GetFields().isDhcp = index == (int) AddressChoice::Dhcp;

    ShowAddress();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardConnectionPage::ShowAddress
//
//  A network card that doesn't use DHCP requires an address. With DHCP, the
//  address and port boxes are disabled and their text isn't validated. While
//  the address box has focus, an address that is only partly typed disables
//  Next with no error displayed.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardConnectionPage::ShowAddress()
{
    bool          isRequired = m_address->IsVisible() && !m_wizard.GetFields().UsesDhcp();
    bool          isComplete = m_address->IsComplete();
    bool          isPartial  = m_address->IsFocused() && !isComplete;
    std::wstring  error;



    if (isRequired && !m_address->GetText().empty())
    {
        error = CassoExplorerLinkChoices::ValidateHostAndPort (IsUdp() ? LinkTransport::Udp : LinkTransport::Uthernet, m_address->GetText(), m_netPort->GetText());
    }

    m_address->SetEnabled   (isRequired);
    m_netPort->SetEnabled   (isRequired);
    m_addrError->SetText    (error);
    m_addrError->SetVisible (!error.empty() && !isPartial);

    SetNextEnabled (!isRequired || (error.empty() && isComplete));
    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardConnectionPage::ShowMedium
//
//  The rows of the connection the link uses after boot, and a network card's
//  too when ADTPro's client uses one. Every network card has the choice of
//  DHCP or an address. A Wi-Fi modem's speed has a separate combo, below the
//  addresses to dial, after the modem port's line on a //c or //c Plus. A
//  Super Serial Card has its jumper line.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardConnectionPage::ShowMedium()
{
    LinkWizardChecklist         & checklist = m_wizard.GetChecklist();
    LinkWizardConnectionFields  & fields    = m_wizard.GetFields();
    LinkWizardMedium              medium    = LinkWizardRoutes::GetMedium (checklist);
    LinkWizardMedium              adtPro    = LinkWizardRoutes::GetAdtProMedium (checklist);
    bool                          serial    = medium == LinkWizardMedium::SerialCable;
    bool                          network   = medium == LinkWizardMedium::Uthernet2 || medium == LinkWizardMedium::Uthernet
                                           || adtPro == LinkWizardMedium::Uthernet2 || adtPro == LinkWizardMedium::Uthernet;
    bool                          sound     = medium == LinkWizardMedium::AudioCable;
    bool                          wifi      = medium == LinkWizardMedium::WifiModem;
    bool                          isIIc     = checklist.model == AppleModel::AppleIIc || checklist.model == AppleModel::AppleIIcPlus;



    m_serialNote->SetVisible  (serial);
    m_jumper->SetVisible      (serial && LinkWizardRoutes::UsesSlotCard (checklist));
    m_portLabel->SetVisible   (serial);
    m_port->SetVisible        (serial);
    m_speedLabel->SetVisible  (serial);
    m_speed->SetVisible       (serial);
    m_choiceLabel->SetVisible (network);
    m_addrChoice->SetVisible  (network);
    m_address->SetVisible     (network);
    m_netLabel->SetVisible    (network);
    m_netPort->SetVisible     (network);
    m_soundNote->SetVisible   (sound);
    m_outLabel->SetVisible    (sound);
    m_output->SetVisible      (sound);
    m_inLabel->SetVisible     (sound);
    m_input->SetVisible       (sound);
    m_wifiNote->SetVisible    (wifi);
    m_dial->SetVisible        (wifi);
    m_modemPort->SetVisible   (wifi && isIIc);
    m_modemNote->SetVisible   (wifi);
    m_modemLabel->SetVisible  (wifi);
    m_modemSpeed->SetVisible  (wifi);
    m_none->SetVisible        (medium == LinkWizardMedium::None && adtPro == LinkWizardMedium::None);

    //  The choice is stored, so clearing the address box doesn't change it.
    if (network)
    {
        fields.isDhcp = fields.UsesDhcp();
        m_addrChoice->SetSelected ((int) (fields.UsesDhcp() ? AddressChoice::Dhcp : AddressChoice::Typed));
    }

    ShowAddress();
}





