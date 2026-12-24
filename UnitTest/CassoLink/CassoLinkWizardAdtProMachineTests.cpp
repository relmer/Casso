#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CassoExplorer/LinkWizard/LinkWizardAdtProPage.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/LinkWizardChecklist.h"
#include "CassoExplorer/Model/LinkWizardRoutes.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "AdtProClient.h"
#include "CassoLinkWizardRig.h"
#include "VirtualTimeRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardAdtProMachineTests
//
//  The CassoLink wizard's ADTPro route against ADTPro 2.1.0's client, booted
//  from ADTPro's disk in an emulated Apple, on one virtual clock
//  (VirtualTimeRig). The PC's side is the wizard's sequence:
//  CassoLinkConnections starts the connection from
//  LinkWizardRoutes::MakeAdtProSettings for the checklist and offers the
//  CassoLink disk under the wizard's file name. The keys typed follow the steps
//  the ADTPro page lists: the startup key, Configure with the comms device and
//  baud rate the page prints, Receive, the file name, and drive 2 to write it
//  to.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkWizardAdtProMachineTests)
{
public:

    using Client = AdtProClient;
    using Medium = VirtualTimeRig::Medium;
    using Wizard = CassoLinkWizardRig;

    static constexpr uint64_t      kReplyMs        = 30 * 1000;
    static constexpr uint64_t      kScanMs         = 10 * 1000;
    static constexpr uint64_t      kTransferMs     = 4 * 60 * 1000;
    static constexpr uint64_t      kQuietMs        = 5 * 1000;
    static constexpr uint64_t      kOpenMs         = 100;
    static constexpr int           kReceiveDrive   = 2;
    static constexpr size_t        kBufferBlocks   = 40;    // ADTPro writes this many blocks before it requests the next
    static constexpr size_t        kBlockBytes     = 512;
    static constexpr const char *  kCardAddress    = "192.168.1.60:6502";
    static constexpr const char *  kServerAddress  = "192.168.1.50";
    static constexpr const char *  kEthernetSlot   = "ETHERNET SLOT";
    static constexpr const char *  kServerIp       = "SERVER IP ADDR";
    static constexpr const char *  kConfigureDhcp  = "CONFIGURE DHCP";
    static constexpr const char *  kCommsDevice    = "COMMS DEVICE";
    static constexpr const char *  kBaudRate       = "BAUD RATE";
    static constexpr const char *  kWaitingForHost = "WAITING FOR HOST REPLY";
    static constexpr const char *  kComplete       = "COMPLETE";
    static constexpr Byte          kKeyRight       = 0x15;



    //  The comms device the wizard's step prints, up to the note in
    //  parentheses a //c's port has after it.
    static std::string  GetScreenDevice (const LinkWizardChecklist & checklist)
    {
        std::string  device = TextEncoding::WideToNarrow (LinkWizardAdtProPage::GetCommsDevice (checklist));
        size_t       note   = device.find (" (");



        return (note == std::string::npos) ? device : device.substr (0, note);
    }

    //  The entry with `label` on ADTPro's configuration screen selected with
    //  the up and down arrows and changed with the right arrow until it
    //  has the value `wanted`.
    static void  SetConfigValue (TestMachine & machine, const std::string & label, const std::string & wanted)
    {
        int  row     = Client::FindRow (machine, label);
        int  presses = 0;



        Assert::IsTrue (row >= 0, Client::Widen (std::format ("{} is on the configuration screen:\n{}", label, Client::GetScreen (machine))).c_str());

        for (presses = 0; !Client::IsRowSelected (machine, row) && presses < Client::kMaxKeyPresses; presses++)
        {
            Client::PressKey (machine, Client::kKeyDown);
        }

        SetSelectedValue (machine, label, wanted);
    }

    //  The selected entry with `label` on ADTPro's configuration screen
    //  changed with the right arrow until it has the value `wanted`.
    static void  SetSelectedValue (TestMachine & machine, const std::string & label, const std::string & wanted)
    {
        int  row     = Client::FindRow (machine, label);
        int  presses = 0;



        Assert::IsTrue (row >= 0 && Client::IsRowSelected (machine, row), Client::Widen (std::format ("{} is selected:\n{}", label, Client::GetScreen (machine))).c_str());

        for (presses = 0; Client::GetValue (machine, label) != wanted && presses < Client::kMaxKeyPresses; presses++)
        {
            Client::PressKey (machine, kKeyRight);
        }

        Assert::AreEqual (wanted, Client::GetValue (machine, label), Client::Widen (std::format ("{} offers {}:\n{}", label, wanted, Client::GetScreen (machine))).c_str());
    }

    //  An address entry on ADTPro's configuration screen, typed in. An
    //  address entry is drawn with no inverse when selected, so the entry
    //  above it is selected with the down arrow, and then the address entry
    //  with one more. The screen has each part right-aligned in three
    //  columns, so the spaces are removed before the comparison.
    static void  SetIpAddress (TestMachine & machine, const std::string & above, const std::string & label, const std::string & address)
    {
        int          row     = Client::FindRow (machine, above);
        int          presses = 0;
        std::string  shown;



        Assert::IsTrue (row >= 0, Client::Widen (std::format ("{} is on the configuration screen:\n{}", above, Client::GetScreen (machine))).c_str());

        for (presses = 0; !Client::IsRowSelected (machine, row) && presses < Client::kMaxKeyPresses; presses++)
        {
            Client::PressKey (machine, Client::kKeyDown);
        }

        Assert::IsTrue (Client::IsRowSelected (machine, row), Client::Widen (std::format ("{} is selected:\n{}", above, Client::GetScreen (machine))).c_str());

        Client::PressKey (machine, Client::kKeyDown);
        Client::Type (machine, address);

        //  The cursor flashes on the entry's last digit until the next entry
        //  is selected.
        Client::PressKey (machine, Client::kKeyDown);

        shown = Client::GetValue (machine, label);
        std::erase (shown, ' ');
        Assert::AreEqual (address, shown, Client::Widen (std::format ("{} takes {}:\n{}", label, address, Client::GetScreen (machine))).c_str());
    }

    //  The Configure key the page's step lists, from the main menu to the
    //  configuration screen.
    static void  PressConfigureKey (TestMachine & machine, const std::vector<std::string> & steps, size_t & ioNext)
    {
        Client::Type (machine, Client::GetStepKey (Client::TakeStep (steps, ioNext, "to choose Configure.")));
        Assert::IsTrue (Client::IsShown (machine, "CONFIGURE ADTPRO PARAMETERS"), Client::Widen ("the configuration screen:\n" + Client::GetScreen (machine)).c_str());
    }

    //  Return, which the page's step lists for going back to the main menu.
    static void  PressBackToMenu (TestMachine & machine, const std::vector<std::string> & steps, size_t & ioNext)
    {
        Client::TakeStep (steps, ioNext, "Press Return to go back to ADTPro's menu.");
        Client::PressKey (machine, Client::kKeyReturn);
        Assert::IsTrue (Client::IsShown (machine, Client::kMainMenu), Client::Widen ("the main menu after Configure:\n" + Client::GetScreen (machine)).c_str());
    }

    //  The page's serial steps up to Receive: the startup key, Configure,
    //  COMMS DEVICE and BAUD RATE as the steps list them, and Return.
    static void  ConfigureSerial (TestMachine & machine, const LinkWizardChecklist & checklist, DWORD baud)
    {
        std::vector<std::string>  steps  = Client::GetPageSteps (checklist, baud, {});
        size_t                    next   = 0;
        std::string               device = TextEncoding::WideToNarrow (LinkWizardAdtProPage::GetCommsDevice (checklist));



        Client::TakeStep (steps, next, "Boot your ADTPro disk");
        Client::PressStartupKey (machine, steps, next);
        PressConfigureKey (machine, steps, next);

        Client::TakeStep (steps, next, "Use the arrow keys to set COMMS DEVICE to " + device + ".");
        SetConfigValue (machine, kCommsDevice, GetScreenDevice (checklist));

        Client::TakeStep (steps, next, std::format ("Set BAUD RATE to {}.", baud));
        SetConfigValue (machine, kBaudRate, std::to_string (baud));

        PressBackToMenu (machine, steps, next);
    }

    //  The rig with ADTPro's disk in drive 1 and a blank disk in drive 2,
    //  turned on. ADTPro's code is run in full, as the polls the line passes
    //  over are only the link program's.
    static VirtualTimeRig::Options  MakeOptions (const char * machineId, Medium medium, const LinkWizardChecklist & checklist, const LinkWizardConnectionFields & fields)
    {
        VirtualTimeRig::Options  options = Wizard::MakeOptions (machineId, medium, checklist, fields);



        options.settings     = LinkWizardRoutes::MakeAdtProSettings (checklist, fields);
        options.disk         = Client::ReadAdtProDisk();
        options.skipsPolls   = false;
        options.hasOtherCard = false;
        options.disk2.assign (NibbleFormat::kImageByteSize, 0);

        return options;
    }

    static void  AssertThat (VirtualTimeRig & rig, bool condition, const std::string & what)
    {
        Assert::IsTrue (condition, Client::Widen (condition ? what : what + ":\n" + Client::GetScreen (rig.machine)).c_str());
    }

    //  The page's Receive step and its file name, from ADTPro's main menu.
    static void  TypeReceive (VirtualTimeRig & rig, const std::vector<std::string> & steps)
    {
        static constexpr uint64_t  kPromptCycles = 2 * Client::kClockHz;

        std::string  fileName = TextEncoding::WideToNarrow (LinkWizardAdtProPage::kpszFile140);
        size_t       next     = 0;



        Client::Type (rig.machine, Client::GetStepKey (Client::TakeStep (steps, next, "to choose Receive.")));
        Client::RunUntilShown (rig.machine, Client::kFileName, kPromptCycles, "the prompt for the file name");
        Client::TakeStep (steps, next, "Type " + fileName + ", and press Return.");
        Client::Type (rig.machine, fileName + "\r");
    }

    //  The ADTPro page's offer on the wizard's connection, and the Apple's
    //  Receive of it to drive 2, until ADTPro has written its buffer once or,
    //  with `isWhole`, has written the disk.
    static void  RunOffer (VirtualTimeRig & rig, const LinkWizardChecklist & checklist, const LinkWizardConnectionFields & fields, bool isWhole)
    {
        const CassoLinkSettings      & settings    = *rig.options.settings;
        std::vector<Byte>              offered     = Client::MakeOfferedDisk (checklist, Wizard::MakeShimOptions (LinkWizardRoutes::MakeSettings (checklist, fields)));
        std::vector<std::string>       steps       = Client::GetPageSteps (checklist, settings.baud, {});
        size_t                         compared    = isWhole ? offered.size() : kBufferBlocks * kBlockBytes;
        CassoLinkConnections           connections (rig.streams, rig.folder, rig.fileIo);
        VirtualTimeRig::LineRelease    release     { rig.line };
        LinkOfferProgress              progress;
        std::vector<Byte>              received;
        std::string                    failure;
        size_t                         next        = 0;
        bool                           isMet       = false;



        connections.SetWizardLink (&settings);
        AssertSucceeded (connections.Start (settings.name));
        AssertSucceeded (connections.OfferDisk (settings.name, TextEncoding::WideToNarrow (LinkWizardAdtProPage::kpszFile140), offered));
        rig.RunFor (kOpenMs);

        TypeReceive (rig, steps);
        isMet = rig.WaitFor ([&rig] () { return Client::IsShown (rig.machine, Client::kVolumes); }, kReplyMs);
        AssertThat (rig, isMet, "ADTPro lists the drives once the PC replies");

        isMet = rig.WaitFor ([&rig] () { return Client::IsVolumeListed (rig.machine); }, kScanMs);
        AssertThat (rig, isMet, "the drives are scanned");
        Client::TakeStep (steps, next, "ADTPro lists your drives. Select the drive with your blank disk, and press Return.");
        failure = Client::PickDrive2 (rig.machine);
        Assert::IsTrue (failure.empty(), Client::Widen (failure).c_str());

        isMet = rig.WaitFor ([&] ()
        {
            progress = connections.GetOfferProgress (settings.name);

            if (isWhole)
            {
                return progress.isDone && Client::IsShown (rig.machine, kComplete);
            }

            return progress.blocksSent > kBufferBlocks;
        }, kTransferMs);

        AssertThat (rig, isMet, std::format ("ADTPro receives the disk ({} of {} blocks)", progress.blocksSent, progress.totalBlocks));

        received = rig.ReadMachineDisk (kReceiveDrive);
        Assert::IsTrue (std::equal (offered.begin(), offered.begin() + (ptrdiff_t) compared, received.begin()), L"drive 2 has the offered image");
    }

    //  The checklist of a serial cable to `port`, a Super Serial Card's slot or
    //  a //c's port, with ADTPro's disk.
    static LinkWizardChecklist  MakeChecklist (AppleModel model, int port)
    {
        LinkWizardChecklist  checklist = Wizard::MakeCableChecklist (model, port);



        checklist.hasAdtProDisk = true;
        LinkWizardRoutes::ApplyModel (checklist);
        return checklist;
    }

    static void  RunSerialRoute (AppleModel model, const char * machineId, int port)
    {
        LinkWizardChecklist         checklist = MakeChecklist (model, port);
        LinkWizardConnectionFields  fields    = Wizard::MakeFields();
        VirtualTimeRig::Options     options   = MakeOptions (machineId, Medium::Serial, checklist, fields);



        options.port = port;
        Assert::IsTrue (options.settings->transport == LinkTransport::AdtProServer, L"MakeAdtProSettings returns an ADTPro-compatible server for a serial cable");
        Assert::AreEqual (std::string ("COM9"), options.settings->port, L"the PC's one COM port");

        VirtualTimeRig  rig (std::move (options));

        ConfigureSerial (rig.machine, checklist, rig.options.settings->baud);
        RunOffer (rig, checklist, fields, false);
    }



    TEST_METHOD (TheSerialRoute_SendsTheDisk_ToAnApple2eWithASuperSerialCard)
    {
        RunSerialRoute (AppleModel::AppleIIe, Wizard::kEnhanced, VirtualTimeLine::kPort);
    }



    TEST_METHOD (TheSerialRoute_SendsTheDisk_ToAnApple2cOnPort2)
    {
        RunSerialRoute (AppleModel::AppleIIc, Wizard::kIIc, LinkWizardChecklist::kMaxIIcPort);
    }



    TEST_METHOD (TheSerialRoute_SendsTheDisk_ToAnApple2cOnPort1)
    {
        RunSerialRoute (AppleModel::AppleIIc, Wizard::kIIc, LinkWizardChecklist::kMinIIcPort);
    }



    //  A real //c's port 1 reads DSR not ready whatever the PC does, and
    //  ADTPro's send routine loops until DSR is ready, so ADTPro sends nothing
    //  after the file name. With DSR ready its request follows the Return that
    //  ends the file name at once. The ADTPro page then has the line for
    //  nothing arrived and the DSR hint.
    TEST_METHOD (TheSerialRoute_SendsNothing_ToAnApple2cOnPort1WithDsrNotReady)
    {
        LinkWizardChecklist         checklist = MakeChecklist (AppleModel::AppleIIc, LinkWizardChecklist::kMinIIcPort);
        LinkWizardConnectionFields  fields    = Wizard::MakeFields();
        LinkWizardMedium            medium    = LinkWizardRoutes::GetAdtProMedium (checklist);
        VirtualTimeRig::Options     options   = MakeOptions (Wizard::kIIc, Medium::Serial, checklist, fields);
        LinkOfferProgress           progress;



        options.port     = LinkWizardChecklist::kMinIIcPort;
        options.isDsrOff = true;

        VirtualTimeRig               rig         (std::move (options));
        const CassoLinkSettings    & settings    = *rig.options.settings;
        CassoLinkConnections         connections (rig.streams, rig.folder, rig.fileIo);
        VirtualTimeRig::LineRelease  release     { rig.line };

        ConfigureSerial (rig.machine, checklist, settings.baud);
        connections.SetWizardLink (&settings);
        AssertSucceeded (connections.Start (settings.name));
        AssertSucceeded (connections.OfferDisk (settings.name, TextEncoding::WideToNarrow (LinkWizardAdtProPage::kpszFile140), std::vector<Byte> (NibbleFormat::kImageByteSize, 0)));
        rig.RunFor (kOpenMs);

        TypeReceive (rig, Client::GetPageSteps (checklist, settings.baud, {}));
        rig.RunFor (kQuietMs);
        progress = connections.GetOfferProgress (settings.name);

        AssertThat (rig, Client::IsShown (rig.machine, kWaitingForHost), "ADTPro is at its request to the PC");
        Assert::IsFalse (progress.isDone, L"no transfer");
        Assert::AreEqual<uint64_t> (0, (uint64_t) progress.bytesReceived, L"no byte from the Apple");
        Assert::AreEqual<uint64_t> (0, (uint64_t) progress.requestsReceived, L"no request from ADTPro");
        Assert::AreEqual (LinkWizardAdtProPage::kpszNothingYet, LinkWizardAdtProPage::DescribeObserved (medium, progress, LinkWizardAdtProPage::kpszFile140).c_str());
        Assert::AreEqual (LinkWizardAdtProPage::kpszDsrHint, LinkWizardAdtProPage::GetDsrHint (checklist, medium, progress).c_str());
    }



    //  An Uthernet II: ADTPro's Ethernet client's Receive of the whole disk,
    //  against the ADTPro server on Ethernet that MakeAdtProSettings returns.
    TEST_METHOD (TheEthernetRoute_SendsTheDisk_ToAnApple2eWithAnUthernet2)
    {
        static constexpr int  kSlot = LinkWizardChecklist::kDefaultUthernetSlot;

        LinkWizardChecklist         checklist;
        LinkWizardConnectionFields  fields;
        std::vector<std::string>    steps;
        size_t                      next = 0;



        checklist.model         = AppleModel::AppleIIe;
        checklist.hasUthernet2  = true;
        checklist.uthernet2Slot = kSlot;
        checklist.hasAdtProDisk = true;
        checklist.hasBlank525   = true;
        LinkWizardRoutes::ApplyModel (checklist);
        fields.address = Client::Widen (kCardAddress);

        VirtualTimeRig  rig (MakeOptions (Wizard::kEnhanced, Medium::Network, checklist, fields));

        Assert::IsTrue (rig.options.settings->transport == LinkTransport::AdtProUdp, L"MakeAdtProSettings returns an ADTPro server over Ethernet for an Uthernet II");
        steps = Client::GetPageSteps (checklist, rig.options.settings->baud, { Client::Widen (kServerAddress) });

        Client::TakeStep (steps, next, "Boot your ADTPro disk");
        Client::PressStartupKey (rig.machine, steps, next);
        PressConfigureKey (rig.machine, steps, next);

        //  Configure starts on ETHERNET SLOT, and SetIpAddress presses the
        //  down arrow after the address.
        Client::TakeStep (steps, next, std::format ("Use the right arrow to set ETHERNET SLOT to {}.", kSlot));
        SetSelectedValue (rig.machine, kEthernetSlot, std::to_string (kSlot));

        Client::TakeStep (steps, next, std::format ("Press the down arrow until you get to the line after CONFIGURE DHCP, and type {} for SERVER IP ADDR.", kServerAddress));
        Client::TakeStep (steps, next, "Press the down arrow.");
        SetIpAddress (rig.machine, kConfigureDhcp, kServerIp, kServerAddress);
        PressBackToMenu (rig.machine, steps, next);

        RunOffer (rig, checklist, fields, true);
    }
};
