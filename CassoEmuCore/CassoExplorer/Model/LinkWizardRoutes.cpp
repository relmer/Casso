#include "Pch.h"

#include "CassoExplorer/CassoExplorerLinkDialog.h"
#include "CassoExplorer/Model/LinkWizardRoutes.h"





//  The built-in hardware of each model, as the checklist treats it. A hidden
//  item is absent from the checklist and never counts toward a route. A
//  locked item is checked and disabled.
//
//  Apple II    locks nothing. Hides the built-in serial port, 3.5" disks and
//              the SOS disk.
//  Apple //e   locks nothing. Hides the built-in serial port and the SOS disk.
//  Apple //c   locks the built-in serial port. Hides the Super Serial Card,
//              Uthernet II, Uthernet and the storage card (no slots), the
//              audio cable (no cassette port) and the SOS disk.
//  //c Plus    as the //c.
//  Apple IIgs  locks the built-in serial port. Hides the Super Serial Card
//              (its modem port is the serial port), the audio cable (no
//              cassette port) and the SOS disk.
//  Apple ///   locks the built-in serial port. Hides the Super Serial Card,
//              the audio cable, Uthernet II and Uthernet (Apple II cards),
//              the storage card (it boots only from its built-in drive) and
//              3.5" disks.
//
//  The disks a model reads: 5.25" disks on every model, and 3.5" disks on
//  the //e, //c, //c Plus and IIgs (the //e and //c through a 3.5" drive).
//  The //c Plus and IIgs boot from a 3.5" disk on the floppy emulator route,
//  where the larger image is the one they boot. A storage card always takes
//  the 800K block image.





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::IsLocked
//
////////////////////////////////////////////////////////////////////////////////

bool LinkWizardRoutes::IsLocked (AppleModel model, LinkWizardItem item)
{
    bool  hasBuiltInSerial = model == AppleModel::AppleIIc
                          || model == AppleModel::AppleIIcPlus
                          || model == AppleModel::AppleIIgs
                          || model == AppleModel::Apple3;



    return item == LinkWizardItem::BuiltInSerial && hasBuiltInSerial;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::IsHidden
//
////////////////////////////////////////////////////////////////////////////////

bool LinkWizardRoutes::IsHidden (AppleModel model, LinkWizardItem item)
{
    bool  isIIc         = model == AppleModel::AppleIIc || model == AppleModel::AppleIIcPlus;
    bool  isIIgs        = model == AppleModel::AppleIIgs;
    bool  isApple3      = model == AppleModel::Apple3;
    bool  hasNoSerial   = model == AppleModel::AppleII  || model == AppleModel::AppleIIe;
    bool  hasNo35Drive  = model == AppleModel::AppleII  || isApple3;
    bool  hasNoCassette = isIIc || isIIgs || isApple3;
    bool  isHidden      = false;



    switch (item)
    {
        case LinkWizardItem::SuperSerialCard:  isHidden = isIIc || isIIgs || isApple3;  break;
        case LinkWizardItem::BuiltInSerial:    isHidden = hasNoSerial;                  break;
        case LinkWizardItem::AudioCable:       isHidden = hasNoCassette;                break;
        case LinkWizardItem::Uthernet2:
        case LinkWizardItem::Uthernet:         isHidden = isIIc || isApple3;            break;
        case LinkWizardItem::Blank35:          isHidden = hasNo35Drive;                 break;
        case LinkWizardItem::SosDisk:          isHidden = !isApple3;                    break;
        case LinkWizardItem::StorageCard:      isHidden = isIIc || isApple3;            break;
        default:                                                                        break;
    }

    return isHidden;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::ApplyModel
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardRoutes::ApplyModel (LinkWizardChecklist & checklist)
{
    if (IsLocked (checklist.model, LinkWizardItem::BuiltInSerial))
    {
        checklist.hasBuiltInSerial = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::IsPresent
//
////////////////////////////////////////////////////////////////////////////////

bool LinkWizardRoutes::IsPresent (const LinkWizardChecklist & checklist, LinkWizardItem item)
{
    bool  isChecked = false;
    bool  isHidden  = IsHidden (checklist.model, item);
    bool  isLocked  = IsLocked (checklist.model, item);



    switch (item)
    {
        case LinkWizardItem::SuperSerialCard:  isChecked = checklist.hasSuperSerialCard;  break;
        case LinkWizardItem::BuiltInSerial:    isChecked = checklist.hasBuiltInSerial;    break;
        case LinkWizardItem::NullModemCable:   isChecked = checklist.hasNullModemCable;   break;
        case LinkWizardItem::WifiModem:        isChecked = checklist.hasWifiModem;        break;
        case LinkWizardItem::AudioCable:       isChecked = checklist.hasAudioCable;       break;
        case LinkWizardItem::Uthernet2:        isChecked = checklist.hasUthernet2;        break;
        case LinkWizardItem::Uthernet:         isChecked = checklist.hasUthernet;         break;
        case LinkWizardItem::AdtProDisk:       isChecked = checklist.hasAdtProDisk;       break;
        case LinkWizardItem::Blank525:         isChecked = checklist.hasBlank525;         break;
        case LinkWizardItem::Blank35:          isChecked = checklist.hasBlank35;          break;
        case LinkWizardItem::FloppyEmulator:   isChecked = checklist.hasFloppyEmulator;   break;
        case LinkWizardItem::StorageCard:      isChecked = checklist.hasStorageCard;      break;
        case LinkWizardItem::DiskWriter:       isChecked = checklist.hasDiskWriter;       break;
        case LinkWizardItem::SosDisk:          isChecked = checklist.hasSosDisk;          break;
    }

    return !isHidden && (isLocked || isChecked);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::HasSerialPort
//
//  A Super Serial Card or the built-in serial port, which a null-modem cable
//  or a Wi-Fi modem plugs into.
//
////////////////////////////////////////////////////////////////////////////////

bool LinkWizardRoutes::HasSerialPort (const LinkWizardChecklist & checklist)
{
    return IsPresent (checklist, LinkWizardItem::SuperSerialCard)
        || IsPresent (checklist, LinkWizardItem::BuiltInSerial);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::HasSerialCable
//
//  A null-modem cable plugged into a Super Serial Card or the built-in port.
//
////////////////////////////////////////////////////////////////////////////////

bool LinkWizardRoutes::HasSerialCable (const LinkWizardChecklist & checklist)
{
    return HasSerialPort (checklist) && IsPresent (checklist, LinkWizardItem::NullModemCable);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::CanReadBlankDisk
//
//  Whether a blank disk is checked that the model reads. A 3.5" disk on a
//  model that hides it doesn't count.
//
////////////////////////////////////////////////////////////////////////////////

bool LinkWizardRoutes::CanReadBlankDisk (const LinkWizardChecklist & checklist)
{
    return IsPresent (checklist, LinkWizardItem::Blank525)
        || IsPresent (checklist, LinkWizardItem::Blank35);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::CanBootstrap
//
//  Whether the one-time setup applies: the link runs over a serial cable, a
//  Wi-Fi modem or an audio cable, on a model that has bootstrap steps. The
//  Apple /// has no bootstrap steps.
//
////////////////////////////////////////////////////////////////////////////////

bool LinkWizardRoutes::CanBootstrap (const LinkWizardChecklist & checklist)
{
    LinkWizardMedium  medium = GetMedium (checklist);



    return (medium == LinkWizardMedium::SerialCable
         || medium == LinkWizardMedium::WifiModem
         || medium == LinkWizardMedium::AudioCable)
        && checklist.model != AppleModel::Apple3;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::HasRequiredDisk
//
//  Whether the checklist has what every route requires to make the CassoLink
//  disk: the SOS disk on an Apple ///, and nothing on any other model.
//
////////////////////////////////////////////////////////////////////////////////

bool LinkWizardRoutes::HasRequiredDisk (const LinkWizardChecklist & checklist)
{
    return checklist.model != AppleModel::Apple3
        || IsPresent (checklist, LinkWizardItem::SosDisk);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::GetMedium
//
////////////////////////////////////////////////////////////////////////////////

LinkWizardMedium LinkWizardRoutes::GetMedium (const LinkWizardChecklist & checklist)
{
    LinkWizardMedium  medium = LinkWizardMedium::None;



    if (HasSerialCable (checklist))
    {
        medium = LinkWizardMedium::SerialCable;
    }
    else if (HasSerialPort (checklist) && IsPresent (checklist, LinkWizardItem::WifiModem))
    {
        medium = LinkWizardMedium::WifiModem;
    }
    else if (IsPresent (checklist, LinkWizardItem::Uthernet2))
    {
        medium = LinkWizardMedium::Uthernet2;
    }
    else if (IsPresent (checklist, LinkWizardItem::Uthernet))
    {
        medium = LinkWizardMedium::Uthernet;
    }
    else if (IsPresent (checklist, LinkWizardItem::AudioCable))
    {
        medium = LinkWizardMedium::AudioCable;
    }

    return medium;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::GetAdtProMedium
//
////////////////////////////////////////////////////////////////////////////////

LinkWizardMedium LinkWizardRoutes::GetAdtProMedium (const LinkWizardChecklist & checklist)
{
    LinkWizardMedium  medium = LinkWizardMedium::None;



    if (HasSerialCable (checklist))
    {
        medium = LinkWizardMedium::SerialCable;
    }
    else if (IsPresent (checklist, LinkWizardItem::Uthernet2))
    {
        medium = LinkWizardMedium::Uthernet2;
    }
    else if (IsPresent (checklist, LinkWizardItem::Uthernet))
    {
        medium = LinkWizardMedium::Uthernet;
    }
    else if (IsPresent (checklist, LinkWizardItem::AudioCable))
    {
        medium = LinkWizardMedium::AudioCable;
    }

    return medium;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::GetRoutes
//
////////////////////////////////////////////////////////////////////////////////

std::vector<LinkWizardRoute> LinkWizardRoutes::GetRoutes (const LinkWizardChecklist & checklist)
{
    std::vector<LinkWizardRoute>            routes;
    std::vector<LinkWizardRoute>::iterator  adtPro;
    std::vector<LinkWizardRoute>::iterator  bootstrap;
    bool                                    isReady   = GetMedium (checklist) != LinkWizardMedium::None && HasRequiredDisk (checklist);
    bool                                    canRead   = CanReadBlankDisk (checklist);
    bool                                    hasAdtPro = IsPresent (checklist, LinkWizardItem::AdtProDisk) && GetAdtProMedium (checklist) != LinkWizardMedium::None;
    bool                                    hasImages = IsPresent (checklist, LinkWizardItem::FloppyEmulator)
                                                     || IsPresent (checklist, LinkWizardItem::StorageCard);



    if (isReady && hasImages)
    {
        routes.push_back (LinkWizardRoute::SaveToDevice);
    }

    if (isReady && IsPresent (checklist, LinkWizardItem::DiskWriter) && canRead)
    {
        routes.push_back (LinkWizardRoute::SaveForDiskWriter);
    }

    if (isReady && hasAdtPro && canRead)
    {
        routes.push_back (LinkWizardRoute::AdtPro);
    }

    if (isReady && CanBootstrap (checklist) && canRead)
    {
        routes.push_back (LinkWizardRoute::Bootstrap);
    }

    if (PrefersSetupOverAdtPro (checklist))
    {
        adtPro    = std::find (routes.begin(), routes.end(), LinkWizardRoute::AdtPro);
        bootstrap = std::find (routes.begin(), routes.end(), LinkWizardRoute::Bootstrap);

        if (adtPro != routes.end() && bootstrap != routes.end())
        {
            std::iter_swap (adtPro, bootstrap);
        }
    }

    return routes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::PrefersSetupOverAdtPro
//
//  On an Apple //c's port 1, the 6551's DSR input reads not ready whatever
//  the PC does, and ADTPro sends only when DSR reads ready. The one-time
//  setup ignores DSR. The //c Plus was not measured.
//
////////////////////////////////////////////////////////////////////////////////

bool LinkWizardRoutes::PrefersSetupOverAdtPro (const LinkWizardChecklist & checklist)
{
    return checklist.model == AppleModel::AppleIIc
        && GetAdtProMedium (checklist) == LinkWizardMedium::SerialCable
        && checklist.iicPort == LinkWizardChecklist::kMinIIcPort
        && CanBootstrap (checklist);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::GetMissing
//
//  Each entry would help a route become allowed: a connection, an ADTPro
//  disk when a connection ADTPro uses is checked, a floppy emulator, storage
//  card or disk writer when no other way to get the disk to the Apple
//  exists, the Apple ///'s SOS disk, and a blank disk the model reads when no
//  floppy emulator or storage card is checked.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<LinkWizardMissing> LinkWizardRoutes::GetMissing (const LinkWizardChecklist & checklist)
{
    std::vector<LinkWizardMissing>  missing;
    bool                            hasAdtProMedium = GetAdtProMedium (checklist) != LinkWizardMedium::None;
    bool                            hasAdtProDisk   = IsPresent (checklist, LinkWizardItem::AdtProDisk);
    bool                            hasImageDevice  = IsPresent (checklist, LinkWizardItem::FloppyEmulator)
                                                   || IsPresent (checklist, LinkWizardItem::StorageCard);
    bool                            hasDevice       = hasImageDevice
                                                   || IsPresent (checklist, LinkWizardItem::DiskWriter);
    bool                            hasWay          = hasDevice
                                                   || (hasAdtProDisk && hasAdtProMedium)
                                                   || CanBootstrap (checklist);
    bool                            canRead         = CanReadBlankDisk (checklist);
    bool                            isAllowed       = !GetRoutes (checklist).empty();



    if (!isAllowed)
    {
        if (GetMedium (checklist) == LinkWizardMedium::None)
        {
            missing.push_back (LinkWizardMissing::Connection);
        }

        if (!hasWay && hasAdtProMedium && !hasAdtProDisk)
        {
            missing.push_back (LinkWizardMissing::AdtProDisk);
        }

        if (!hasWay)
        {
            missing.push_back (LinkWizardMissing::ImageDevice);
        }

        if (!HasRequiredDisk (checklist))
        {
            missing.push_back (LinkWizardMissing::SosDisk);
        }

        if (!canRead && !hasImageDevice)
        {
            missing.push_back (LinkWizardMissing::DiskForModel);
        }
    }

    return missing;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::UsesStorageCard
//
//  A storage card is present and a floppy emulator is not. The floppy
//  emulator takes precedence when both are checked.
//
////////////////////////////////////////////////////////////////////////////////

bool LinkWizardRoutes::UsesStorageCard (const LinkWizardChecklist & checklist)
{
    return IsPresent (checklist, LinkWizardItem::StorageCard)
        && !IsPresent (checklist, LinkWizardItem::FloppyEmulator);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::GetDiskSize
//
//  A floppy emulator route makes the larger disk the model boots: 3.5" on
//  the //c Plus and IIgs, 5.25" on the others. A storage card route makes
//  the 3.5" block image on every model. The other routes write a disk the
//  user has: 3.5" when only 3.5" disks are checked, else 5.25".
//
////////////////////////////////////////////////////////////////////////////////

LinkDiskChoices::Size LinkWizardRoutes::GetDiskSize (const LinkWizardChecklist & checklist, LinkWizardRoute route)
{
    bool  isBigBooter = checklist.model == AppleModel::AppleIIcPlus || checklist.model == AppleModel::AppleIIgs;
    bool  has35Alone  = IsPresent (checklist, LinkWizardItem::Blank35) && !IsPresent (checklist, LinkWizardItem::Blank525);
    bool  use35       = (route == LinkWizardRoute::SaveToDevice) ? (isBigBooter || UsesStorageCard (checklist)) : has35Alone;



    return use35 ? LinkDiskChoices::Size::Disk35 : LinkDiskChoices::Size::Disk525;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::GetDiskKind
//
////////////////////////////////////////////////////////////////////////////////

LinkDiskChoices::Kind LinkWizardRoutes::GetDiskKind (const LinkWizardChecklist & checklist)
{
    return checklist.model == AppleModel::Apple3 ? LinkDiskChoices::Kind::Apple3Boot : LinkDiskChoices::Kind::AppleIIBoot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::GetSteps
//
//  The four labels every route starts with, then one for each of the
//  route's pages after Route.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> LinkWizardRoutes::GetSteps (LinkWizardRoute route)
{
    std::vector<std::wstring>  steps = { L"Get started", L"What you have", L"Connection", L"How to connect" };



    switch (route)
    {
        case LinkWizardRoute::SaveToDevice:
        case LinkWizardRoute::SaveForDiskWriter:
            steps.push_back (L"Save the disk image");
            break;

        case LinkWizardRoute::AdtPro:
            steps.push_back (L"Send with ADTPro");
            break;

        case LinkWizardRoute::Bootstrap:
            steps.push_back (L"Start CassoLink");
            steps.push_back (L"Write the disk");
            break;
    }

    steps.push_back (L"Boot the disk");
    steps.push_back (L"Done");

    return steps;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::GetPageSequence
//
////////////////////////////////////////////////////////////////////////////////

std::vector<LinkWizardPage> LinkWizardRoutes::GetPageSequence (LinkWizardRoute route)
{
    std::vector<LinkWizardPage>  pages;



    switch (route)
    {
        case LinkWizardRoute::SaveToDevice:
        case LinkWizardRoute::SaveForDiskWriter:
            pages = { LinkWizardPage::Save, LinkWizardPage::Boot, LinkWizardPage::Finish };
            break;

        case LinkWizardRoute::AdtPro:
            pages = { LinkWizardPage::AdtPro, LinkWizardPage::Boot, LinkWizardPage::Finish };
            break;

        case LinkWizardRoute::Bootstrap:
            pages = { LinkWizardPage::Setup, LinkWizardPage::Write, LinkWizardPage::Boot, LinkWizardPage::Finish };
            break;
    }

    return pages;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardConnectionFields::GetDefaultWifiSpeedIndex
//
////////////////////////////////////////////////////////////////////////////////

int LinkWizardConnectionFields::GetDefaultWifiSpeedIndex()
{
    return CassoExplorerLinkChoices::GetSpeedIndex (LinkBootstrapSteps::kModemBaud);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::MakeSettingsFor
//
//  The connection dialog's settings for a transport. A cassette link also
//  has the audio devices.
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkSettings LinkWizardRoutes::MakeSettingsFor (LinkTransport transport, const LinkWizardConnectionFields & fields)
{
    int                bootstrapIndex = CassoExplorerLinkChoices::GetSpeedIndex (CassoLinkSettings::kDefaultBootstrapBaud);
    CassoLinkSettings  settings       = CassoExplorerLinkChoices::MakeSettings (CassoExplorerLinkChoices::GetTransportIndex (transport),
                                                                                fields.comPorts,
                                                                                fields.comPortIndex,
                                                                                fields.address,
                                                                                fields.speedIndex,
                                                                                bootstrapIndex,
                                                                                false,
                                                                                fields.folder);



    if (CassoExplorerLinkChoices::UsesSound (transport))
    {
        settings.cassetteAudio = { fields.outputId, fields.inputId };
    }

    return settings;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::MakeSettings
//
//  Settings with no connection when nothing is checked. A Wi-Fi modem has
//  a separate speed field and runs at that one speed, so the bootstrap uses the
//  link's speed. An Apple /// runs at kApple3MaxBaud at most. A network card
//  that uses DHCP has an empty address, whatever was typed. A static address
//  with no port gets the default port.
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkSettings LinkWizardRoutes::MakeSettings (const LinkWizardChecklist & checklist, const LinkWizardConnectionFields & fields)
{
    LinkWizardMedium            medium = GetMedium (checklist);
    CassoLinkSettings           settings;
    LinkWizardConnectionFields  modem  = fields;
    LinkWizardConnectionFields  card   = fields;
    std::wstring                host;
    std::wstring                port;



    modem.speedIndex = fields.wifiSpeedIndex;

    if (!fields.UsesDhcp())
    {
        CassoExplorerLinkChoices::SplitAddress (fields.address, host, port);
    }

    card.address = CassoExplorerLinkChoices::JoinAddress (host, port);

    switch (medium)
    {
        case LinkWizardMedium::SerialCable: settings = MakeSettingsFor (LinkTransport::Serial,    fields);  break;
        case LinkWizardMedium::WifiModem:   settings = MakeSettingsFor (LinkTransport::WifiModem, modem);   break;
        case LinkWizardMedium::AudioCable:  settings = MakeSettingsFor (LinkTransport::Cassette,  fields);  break;
        case LinkWizardMedium::Uthernet2:   settings = MakeSettingsFor (LinkTransport::Uthernet,  card);    break;
        case LinkWizardMedium::Uthernet:    settings = MakeSettingsFor (LinkTransport::Udp,       card);    break;
        case LinkWizardMedium::None:                                                                        break;
    }

    if (checklist.model == AppleModel::Apple3 && settings.baud > kApple3MaxBaud)
    {
        settings.baud = kApple3MaxBaud;
    }

    if (medium == LinkWizardMedium::WifiModem)
    {
        settings.bootstrapBaud = settings.baud;
    }

    return settings;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::GetSpeedIndex
//
////////////////////////////////////////////////////////////////////////////////

int LinkWizardRoutes::GetSpeedIndex (const LinkWizardChecklist & checklist, int speedIndex)
{
    int   apple3Index = CassoExplorerLinkChoices::GetSpeedIndex (kApple3MaxBaud);
    bool  isKnown     = speedIndex >= 0 && speedIndex < (int) std::size (CassoExplorerLinkChoices::kSpeeds);
    bool  isTooFast   = isKnown && CassoExplorerLinkChoices::kSpeeds[speedIndex] > kApple3MaxBaud;



    return (checklist.model == AppleModel::Apple3 && isTooFast) ? apple3Index : speedIndex;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::MakeAdtProSettings
//
//  A serial cable uses an ADTPro-compatible server on the COM port, the only
//  session that serves ADTPro's client on a serial line. An audio cable uses
//  the same settings as MakeSettings. An Uthernet II or an Uthernet uses an
//  ADTPro server over Ethernet, which listens for ADTPro's Ethernet client on
//  UDP and needs no Apple address. The settings have no connection when ADTPro has no
//  connection to use. ADTPro's BAUD RATE offers 19200 and 115200 only, so a
//  serial cable at any other speed is served at 115200; the link's speed
//  after boot comes from MakeSettings.
//
//  ADTPro's client never sends the reply that CassoLink's port search
//  recognizes, so a serial cable with COM port Any is never found. When the
//  PC has exactly one COM port, the settings use it. With several, the port
//  is empty and HasAdtProPort returns false.
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkSettings LinkWizardRoutes::MakeAdtProSettings (const LinkWizardChecklist & checklist, const LinkWizardConnectionFields & fields)
{
    LinkWizardMedium            medium   = GetAdtProMedium (checklist);
    LinkWizardConnectionFields  adtPro   = fields;
    LinkWizardConnectionFields  ethernet = fields;
    CassoLinkSettings           settings;



    if (fields.comPortIndex == 0 && fields.comPorts.size() == 1)
    {
        adtPro.comPortIndex = 1;
    }

    adtPro.comPortIndex   = CassoExplorerLinkChoices::MovePortIndex (LinkTransport::Serial, LinkTransport::AdtProServer, adtPro.comPortIndex);
    ethernet.comPortIndex = CassoExplorerLinkChoices::kEthernetLine;

    switch (medium)
    {
        case LinkWizardMedium::SerialCable: settings = MakeSettingsFor (LinkTransport::AdtProServer, adtPro);    break;
        case LinkWizardMedium::AudioCable:  settings = MakeSettingsFor (LinkTransport::Cassette,     fields);    break;
        case LinkWizardMedium::Uthernet2:
        case LinkWizardMedium::Uthernet:    settings = MakeSettingsFor (LinkTransport::AdtProServer, ethernet);  break;
        default:                                                                                                 break;
    }

    if (medium == LinkWizardMedium::SerialCable && settings.baud != kAdtProLowBaud)
    {
        settings.baud = kAdtProHighBaud;
    }

    return settings;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::HasAdtProPort
//
//  False only for a serial cable whose ADTPro settings have no COM port.
//  Every other connection has nothing to choose.
//
////////////////////////////////////////////////////////////////////////////////

bool LinkWizardRoutes::HasAdtProPort (const LinkWizardChecklist & checklist, const LinkWizardConnectionFields & fields)
{
    bool               isSerial = GetAdtProMedium (checklist) == LinkWizardMedium::SerialCable;
    CassoLinkSettings  settings = MakeAdtProSettings (checklist, fields);



    return !isSerial || !settings.port.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::MakeBootstrapChoices
//
//  The //c and //c Plus start over the serial port the checklist selects,
//  or port 2 for a Wi-Fi modem, and the IIgs over its modem port. An Apple
//  ][ or //e uses the Super Serial Card in the checked slot. An audio cable
//  uses the cassette port. An Uthernet has no bootstrap, so its choices
//  are the defaults.
//
////////////////////////////////////////////////////////////////////////////////

LinkBootstrapChoices LinkWizardRoutes::MakeBootstrapChoices (const LinkWizardChecklist & checklist)
{
    LinkBootstrapChoices  choices;
    LinkWizardMedium      medium   = GetMedium (checklist);
    bool                  isSerial = medium == LinkWizardMedium::SerialCable || medium == LinkWizardMedium::WifiModem;
    bool                  isIIc    = checklist.model == AppleModel::AppleIIc || checklist.model == AppleModel::AppleIIcPlus;
    bool                  isIIgs   = checklist.model == AppleModel::AppleIIgs;
    bool                  isOnSlot = checklist.model == AppleModel::AppleII || checklist.model == AppleModel::AppleIIe;



    if (medium == LinkWizardMedium::AudioCable)
    {
        choices.port = LinkBootstrapChoices::Port::Cassette;
    }
    else if (isSerial && isIIc)
    {
        choices.port    = LinkBootstrapChoices::Port::AppleIIcSerial;
        choices.iicPort = (medium == LinkWizardMedium::WifiModem) ? LinkBootstrapChoices::kDefaultIIcPort : checklist.iicPort;
    }
    else if (isSerial && isIIgs)
    {
        choices.port = LinkBootstrapChoices::Port::AppleIIgsModem;
    }
    else if (isSerial && isOnSlot)
    {
        choices.port = LinkBootstrapChoices::Port::SuperSerialCard;
        choices.slot = checklist.sscSlot;
    }

    return choices;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes::UsesSlotCard
//
//  The model test matches MakeBootstrapChoices: an Apple ][ or //e has no
//  built-in serial port.
//
////////////////////////////////////////////////////////////////////////////////

bool LinkWizardRoutes::UsesSlotCard (const LinkWizardChecklist & checklist)
{
    bool  isOnSlot = checklist.model == AppleModel::AppleII || checklist.model == AppleModel::AppleIIe;



    return isOnSlot && IsPresent (checklist, LinkWizardItem::SuperSerialCard);
}





