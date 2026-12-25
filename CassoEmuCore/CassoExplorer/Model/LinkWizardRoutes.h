#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/LinkBootstrapChoices.h"
#include "CassoExplorer/Model/LinkDiskChoices.h"
#include "CassoExplorer/Model/LinkWizardChecklist.h"
#include "CassoLink/CassoLinkSettings.h"





enum class LinkWizardRoute
{
    SaveToDevice,
    SaveForDiskWriter,
    AdtPro,
    Bootstrap,
};

//  The connection the link uses after the Apple boots CassoLink.
enum class LinkWizardMedium
{
    None,
    SerialCable,
    WifiModem,
    AudioCable,
    Uthernet2,
    Uthernet,
};

//  What a checklist lacks when no route is allowed.
enum class LinkWizardMissing
{
    Connection,
    AdtProDisk,
    ImageDevice,
    SosDisk,
    DiskForModel,
};

//  The checklist's items that a model can lock or hide.
enum class LinkWizardItem
{
    SuperSerialCard,
    BuiltInSerial,
    NullModemCable,
    WifiModem,
    AudioCable,
    Uthernet2,
    Uthernet,
    AdtProDisk,
    Blank525,
    Blank35,
    FloppyEmulator,
    StorageCard,
    DiskWriter,
    SosDisk,
};

//  The wizard's pages. The route's pages follow Route, in the order
//  LinkWizardRoutes::GetPageSequence returns.
enum class LinkWizardPage
{
    Intro,
    Checklist,
    Connection,
    Route,
    Save,
    AdtPro,
    Setup,
    Write,
    Boot,
    Finish,
};





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardConnectionFields
//
//  The values on the connection page: the PC's COM ports and the one chosen
//  (0 for Any, then the ports in order), the serial cable's speed and the
//  Wi-Fi modem's speed as indexes in CassoExplorerLinkChoices::kSpeeds, the
//  address of an Uthernet II or an
//  Uthernet, whether an Uthernet II gets its address by DHCP instead, the
//  audio device ids for an audio cable (empty for the Windows default), and
//  the folder an ADTPro server serves.
//
////////////////////////////////////////////////////////////////////////////////

struct LinkWizardConnectionFields
{
    static constexpr int  kDefaultSpeedIndex = 0;       // 115200

    //  The index of LinkBootstrapSteps::kModemBaud, the only speed the Wi-Fi
    //  modem's bootstrap works at.
    static int  GetDefaultWifiSpeedIndex ();

    //  The Uthernet II's choice. Until one is made, DHCP is used only when
    //  there is no address.
    bool  UsesDhcp () const { return isDhcp.value_or (address.empty()); }

    std::vector<std::wstring>  comPorts;
    int                        comPortIndex   = 0;
    int                        speedIndex     = kDefaultSpeedIndex;
    int                        wifiSpeedIndex = GetDefaultWifiSpeedIndex();
    std::wstring               address;
    std::optional<bool>        isDhcp;
    std::wstring               outputId;
    std::wstring               inputId;
    std::wstring               folder;
};





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutes
//
//  The CassoLink wizard's rules: each model's built-in hardware, the route
//  a checklist allows, what is missing when none is, the disk to make, the
//  steps and pages of a route, and the connection settings and bootstrap
//  choices a checklist becomes. The hardware a model hides doesn't count,
//  and the hardware it locks always does.
//
////////////////////////////////////////////////////////////////////////////////

class LinkWizardRoutes
{
public:
    //  Checks the items the model locks.
    static void  ApplyModel (LinkWizardChecklist & checklist);

    //  An item the model has built in, which is checked and disabled; an
    //  item the model cannot have, which is absent from the checklist.
    static bool  IsLocked (AppleModel model, LinkWizardItem item);
    static bool  IsHidden (AppleModel model, LinkWizardItem item);

    //  Whether the item counts toward a route: not hidden, and locked or
    //  checked.
    static bool  IsPresent (const LinkWizardChecklist & checklist, LinkWizardItem item);

    //  The connection the link uses after boot: the serial cable, then the
    //  Wi-Fi modem, the Uthernet II, the Uthernet, and the audio cable. None
    //  when nothing is checked. A serial cable counts only with a serial port
    //  to plug into.
    static LinkWizardMedium  GetMedium (const LinkWizardChecklist & checklist);

    //  The connection ADTPro uses: the serial cable, then the Uthernet II,
    //  the Uthernet and the audio cable. None when only a Wi-Fi modem is
    //  checked. A Wi-Fi modem counts as a medium only with a serial port.
    static LinkWizardMedium  GetAdtProMedium (const LinkWizardChecklist & checklist);

    //  Every route the checklist allows, in the order the wizard prefers.
    static std::vector<LinkWizardRoute>    GetRoutes  (const LinkWizardChecklist & checklist);

    //  What would allow a route, in LinkWizardMissing's order; empty when a
    //  route is allowed.
    static std::vector<LinkWizardMissing>  GetMissing (const LinkWizardChecklist & checklist);

    //  Whether the one-time setup comes ahead of ADTPro: a serial cable on an
    //  Apple //c's port 1, where ADTPro never sends.
    static bool  PrefersSetupOverAdtPro (const LinkWizardChecklist & checklist);

    //  Whether the disk goes to a storage card: one is present and a floppy
    //  emulator is not.
    static bool  UsesStorageCard (const LinkWizardChecklist & checklist);

    static LinkDiskChoices::Size  GetDiskSize (const LinkWizardChecklist & checklist, LinkWizardRoute route);
    static LinkDiskChoices::Kind  GetDiskKind (const LinkWizardChecklist & checklist);

    //  The step list's labels for a route, and the pages after Route.
    static std::vector<std::wstring>    GetSteps        (LinkWizardRoute route);
    static std::vector<LinkWizardPage>  GetPageSequence (LinkWizardRoute route);

    //  The settings of the connection the link uses, and of the connection
    //  the ADTPro route serves over: the same, except Ethernet is UDP.
    static CassoLinkSettings  MakeSettings       (const LinkWizardChecklist & checklist, const LinkWizardConnectionFields & fields);
    static CassoLinkSettings  MakeAdtProSettings (const LinkWizardChecklist & checklist, const LinkWizardConnectionFields & fields);

    //  The serial speed index the connection page selects: kApple3MaxBaud's
    //  on an Apple /// when the index is faster, else the index.
    static int  GetSpeedIndex (const LinkWizardChecklist & checklist, int speedIndex);

    //  False when ADTPro's serial cable has no COM port: Any with several on
    //  the PC.
    static bool  HasAdtProPort (const LinkWizardChecklist & checklist, const LinkWizardConnectionFields & fields);

    static LinkBootstrapChoices  MakeBootstrapChoices (const LinkWizardChecklist & checklist);

    //  Whether the serial port is a Super Serial Card in a slot, as on an
    //  Apple ][ or //e.
    static bool  UsesSlotCard (const LinkWizardChecklist & checklist);

    //  ADTPro's BAUD RATE choices.
    static constexpr DWORD  kAdtProLowBaud  = 19200;
    static constexpr DWORD  kAdtProHighBaud = 115200;

    //  The fastest serial speed the Apple ///'s 6551 runs at, from its 16x
    //  external clock. Its CassoLink SOS disk is made only at this speed or
    //  slower.
    static constexpr DWORD  kApple3MaxBaud  = 115200;

private:
    static bool  HasSerialPort    (const LinkWizardChecklist & checklist);
    static bool  HasSerialCable   (const LinkWizardChecklist & checklist);
    static bool  CanReadBlankDisk (const LinkWizardChecklist & checklist);
    static bool  CanBootstrap     (const LinkWizardChecklist & checklist);
    static bool  HasRequiredDisk  (const LinkWizardChecklist & checklist);

    static CassoLinkSettings  MakeSettingsFor (LinkTransport transport, const LinkWizardConnectionFields & fields);
};
