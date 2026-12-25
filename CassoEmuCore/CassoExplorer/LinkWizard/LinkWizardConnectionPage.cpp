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
    Row  labelRow;
    Row  fieldRow;
    Row  choiceRow;



    AddHeading (kpszHeading);

    m_serialNote = AddText  (kpszSerial);
    m_jumper     = AddText  (kpszJumper);
    m_port       = AddCombo (kpszPort,  m_portLabel,  [this] (int index) { m_wizard.GetFields().comPortIndex = index; });
    m_speed      = AddCombo (kpszSpeed, m_speedLabel, [this] (int index) { m_wizard.GetFields().speedIndex   = index; });

    m_speed->SetItems (CassoExplorerLinkChoices::GetSpeedLabels());

    m_netNote     = AddText (kpszNetwork);
    m_choiceLabel = AddText (kpszCardAddr);
    m_addrChoice  = CreateChild<DxuiRadioGroup>();
    m_addrLabel   = CreateChild<DxuiLabel> (std::wstring (kpszAddress));
    m_address     = CreateChild<DxuiTextInput>();

    m_addrChoice->SetOptions  ({ DxuiRadioOption { {}, kpszUseDhcp }, DxuiRadioOption { {}, kpszUseTyped } });
    m_addrChoice->SetOnChange ([this] (int index) { OnChoice (index); });
    m_address->SetOnChange    ([this] (const std::wstring & text) { OnAddress (text); });

    choiceRow.control   = m_addrChoice;
    choiceRow.widthDip  = kChoiceWidthDip;
    choiceRow.heightDip = kRowHeightDip * (int) m_addrChoice->GetOptions().size();
    AddRow (choiceRow);

    labelRow.control  = m_addrLabel;
    labelRow.widthDip = kLabelWidthDip;
    fieldRow.control  = m_address;
    fieldRow.widthDip = kFieldWidthDip;
    fieldRow.isBeside = true;
    AddRow (labelRow);
    AddRow (fieldRow);

    m_addrError = AddText (std::wstring(), kLabelWidthDip);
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
//  radio group in the page's rows, is moved beside the second option, in the
//  same column as the page's other fields.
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
    fieldPx.left = choicePx.left + scaler.ToPx (kLabelWidthDip) + scaler.ToPx (kGapDip);
    top          = choicePx.top;

    for (DxuiRadioOption & option : options)
    {
        option.rect = RECT { choicePx.left, top, choicePx.right, top + rowPx };
        top        += rowPx;
    }

    options.back().rect.right = fieldPx.left;

    fieldPx.top    = options.back().rect.top;
    fieldPx.right  = choicePx.right;
    fieldPx.bottom = options.back().rect.bottom;

    m_addrChoice->SetOptions (std::move (options));
    m_address->Layout (fieldPx, scaler);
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

    m_address->SetText (fields.address);

    addresses = host.GetPcAddresses();

    for (const std::wstring & address : addresses)
    {
        dial += (dial.empty() ? L"" : L"\n") + std::vformat (kpszDial, std::make_wformat_args (address, CassoLinkSettings::kModemPort));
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
////////////////////////////////////////////////////////////////////////////////

void LinkWizardConnectionPage::OnAddress (const std::wstring & text)
{
    m_wizard.GetFields().address = text;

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
//  An Uthernet or LANceGS requires an address, and so does an Uthernet II
//  that doesn't use DHCP. With DHCP, the address box is disabled and its text
//  isn't validated.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardConnectionPage::ShowAddress()
{
    const LinkWizardConnectionFields  & fields     = m_wizard.GetFields();
    bool                                isUdp      = IsUdp();
    bool                                isRequired = m_address->IsVisible() && (isUdp || !fields.UsesDhcp());
    std::wstring                        error;



    if (isRequired)
    {
        error = CassoExplorerLinkChoices::ValidateAddressFor (isUdp ? LinkTransport::Udp : LinkTransport::Uthernet, fields.address);
    }

    if (isRequired && isUdp && fields.address.empty())
    {
        error = kpszNeedsAddr;
    }

    m_address->SetEnabled   (isRequired);
    m_addrError->SetText    (error);
    m_addrError->SetVisible (!error.empty());

    SetNextEnabled (!isRequired || (error.empty() && !fields.address.empty()));
    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardConnectionPage::ShowMedium
//
//  The rows of the connection the link uses after boot, and the address
//  too when ADTPro's client uses an Uthernet. An Uthernet II has the choice
//  of DHCP or an address, and an Uthernet has only the address. A Wi-Fi
//  modem's speed has a separate combo, below the addresses to dial, after the
//  modem port's line on a //c or //c Plus. A Super Serial Card has its jumper
//  line.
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
    bool                          udp       = network && IsUdp();
    bool                          choice    = network && !udp;
    bool                          sound     = medium == LinkWizardMedium::AudioCable;
    bool                          wifi      = medium == LinkWizardMedium::WifiModem;
    bool                          isIIc     = checklist.model == AppleModel::AppleIIc || checklist.model == AppleModel::AppleIIcPlus;



    m_serialNote->SetVisible  (serial);
    m_jumper->SetVisible      (serial && LinkWizardRoutes::UsesSlotCard (checklist));
    m_portLabel->SetVisible   (serial);
    m_port->SetVisible        (serial);
    m_speedLabel->SetVisible  (serial);
    m_speed->SetVisible       (serial);
    m_netNote->SetVisible     (udp);
    m_choiceLabel->SetVisible (choice);
    m_addrChoice->SetVisible  (choice);
    m_addrLabel->SetVisible   (udp);
    m_address->SetVisible     (network);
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
    if (choice)
    {
        fields.isDhcp = fields.UsesDhcp();
        m_addrChoice->SetSelected ((int) (fields.UsesDhcp() ? AddressChoice::Dhcp : AddressChoice::Typed));
    }

    ShowAddress();
}





