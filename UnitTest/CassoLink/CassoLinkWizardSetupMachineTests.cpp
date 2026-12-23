#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../NetworkTests/FakeHostNetwork.h"
#include "CassoExplorer/Actions/ActionsLinkDisk.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/CassoLinkShimBuilder.h"
#include "CassoExplorer/Model/LinkBootstrapChoices.h"
#include "CassoExplorer/Model/LinkWizardChecklist.h"
#include "CassoExplorer/Model/LinkWizardRoutes.h"
#include "CassoLink/LinkAudioBootstrap.h"
#include "CassoLink/LinkProgram.h"
#include "Core/TextEncoding.h"
#include "Seams/Win32NetworkAdapters.h"
#include "VirtualTimeRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardSetupMachineTests
//
//  The CassoLink wizard's one-time setup and saved disk on emulated Apples, on
//  one virtual clock (VirtualTimeRig), from a checklist to a link at Ready. The
//  PC's settings come from LinkWizardRoutes::MakeSettings, and the steps from
//  the calls the Setup page makes: LinkBootstrapSteps::Build, or
//  LinkBootstrapSteps::BuildForModem for a Wi-Fi modem. Each step's command is
//  typed on the Apple as the step's text instructs, at the ROM's BASIC prompt
//  with no DOS, and the step with no command and the text Choose Bootstrap
//  starts the session's bootstrap.
//
//  The saved disk is made as the Save page makes it, with a fixed adapter in
//  place of the PC's.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkWizardSetupMachineTests)
{
public:

    using Medium  = VirtualTimeRig::Medium;
    using Options = VirtualTimeRig::Options;
    using Step    = LinkBootstrapSteps::Step;

    static constexpr int              kOtherSlot    = 4;
    static constexpr uint64_t         kReadyMs      = 4 * 60 * 1000;
    static constexpr char             kCtrlA        = '\x01';
    static constexpr char             kReturn       = '\r';
    static constexpr const char *     kEnhanced     = "Apple2eEnhanced";
    static constexpr const wchar_t *  kDiskFile     = L"casso-link.dsk";
    static constexpr const wchar_t *  kPcAddress    = L"192.168.1.50";
    static constexpr const wchar_t *  kCardAddress  = L"192.168.1.60:6502";

    //  The rig with the machine only turned on, and the checklist's settings
    //  for the session.
    static Options  MakeOptions (const char * machineId, Medium medium, const LinkWizardChecklist & checklist, const LinkWizardConnectionFields & fields)
    {
        Options  options;



        options.machineId = machineId;
        options.start     = VirtualTimeRig::Start::Powered;
        options.medium    = medium;
        options.settings  = LinkWizardRoutes::MakeSettings (checklist, fields);

        return options;
    }

    //  The connection page with the PC's one COM port and Any chosen.
    static LinkWizardConnectionFields  MakeFields()
    {
        LinkWizardConnectionFields  fields;



        fields.comPorts = { L"COM9" };
        return fields;
    }

    static std::string  FormatStep (const Step & step)
    {
        return std::format ("{} [{}]", TextEncoding::WideToNarrow (step.text), TextEncoding::WideToNarrow (step.command));
    }

    static void  AssertThat (VirtualTimeRig & rig, bool condition, const std::string & what)
    {
        Assert::IsTrue (condition, TextEncoding::NarrowToWide (condition ? what : what + rig.GetScreen() + rig.Describe (0)).c_str());
    }

    //  Does each step on the Apple as its text instructs. The last must have
    //  the text Choose Bootstrap, and no other may.
    static void  FollowSteps (VirtualTimeRig & rig, const std::vector<Step> & steps)
    {
        size_t  chosen = 0;



        for (const Step & step : steps)
        {
            std::string  command = TextEncoding::WideToNarrow (step.command);
            bool         isTyped = !command.empty();

            AssertThat (rig, chosen == 0, "a step follows Choose Bootstrap: " + FormatStep (step));

            if (isTyped && step.text == LinkBootstrapSteps::kpszCtrlA)
            {
                rig.Type (kCtrlA + command + kReturn);
            }
            else if (isTyped && step.text == LinkBootstrapSteps::kpszDial)
            {
                rig.Type (command + kReturn);
                rig.AwaitDial();
            }
            else if (isTyped && step.text.find (L"type this and press Return") != std::wstring::npos)
            {
                AssertThat (rig, step.text != LinkBootstrapSteps::kpszAtPrompt || rig.IsAtPrompt(), "BASIC's prompt before: " + FormatStep (step));
                rig.Type (command + kReturn);
            }
            else if (!isTyped && step.text.find (L"Choose Bootstrap") != std::wstring::npos)
            {
                chosen++;
            }
            else if (!isTyped && step.text.find (L"Ctrl+Reset") != std::wstring::npos)
            {
                rig.PowerOn();
                rig.ReachPrompt();
            }
            else
            {
                AssertThat (rig, !isTyped && step.text.starts_with (L"Connect this PC's sound output"), "a step the test cannot follow: " + FormatStep (step));
            }
        }

        AssertThat (rig, chosen == 1, "the last step is Choose Bootstrap");
    }

    //  The bootstrap started with the checklist's settings, and the link at
    //  Ready.
    static void  AssertBootstrapEndsReady (VirtualTimeRig & rig, uint64_t limitMs)
    {
        rig.StartSession (true, limitMs);
        AssertThat (rig, rig.isReady, std::format ("the link is Ready after the bootstrap: {:08X} {}", (uint32_t) rig.bootstrap->result, rig.bootstrap->message));
    }



    //  The one-time setup over a serial cable to `port`, a //e's slot or a
    //  //c's port. A //c's port 1 starts with the step that turns the Apple off
    //  and on, and the others at the prompt.
    static void  RunCableSetup (AppleModel model, const char * machineId, int port, bool isDsrOff)
    {
        LinkWizardChecklist  checklist;
        Options              options;
        bool                 isIIc     = model == AppleModel::AppleIIc;



        checklist.model              = model;
        checklist.hasSuperSerialCard = !isIIc;
        checklist.sscSlot            = isIIc ? checklist.sscSlot : port;
        checklist.iicPort            = isIIc ? port : checklist.iicPort;
        checklist.hasNullModemCable  = true;
        checklist.hasBlank525        = true;
        LinkWizardRoutes::ApplyModel (checklist);

        options          = MakeOptions (machineId, Medium::Serial, checklist, MakeFields());
        options.port     = port;
        options.isDsrOff = isDsrOff;
        Assert::IsTrue (options.settings->transport == LinkTransport::Serial, L"MakeSettings returns a serial connection");

        VirtualTimeRig     rig   (std::move (options));
        std::vector<Step>  steps = LinkBootstrapSteps::Build (LinkWizardRoutes::MakeBootstrapChoices (checklist), LinkBootstrapSteps::Cassette());

        Assert::IsFalse (steps.empty(), L"the wizard has steps");

        if (steps.front().text != LinkBootstrapSteps::kpszPowerOff)
        {
            rig.ReachPrompt();
        }

        FollowSteps (rig, steps);
        AssertBootstrapEndsReady (rig, VirtualTimeRig::kConnectMs);
        Assert::AreEqual (isDsrOff, (rig.line.GetChip()->GetStatus() & Acia6551::kStatusDsr) != 0, L"the port's DSR input");
    }



    TEST_METHOD (TheCableSetup_EndsReady_OnAnApple2eWithACardInSlot4)
    {
        RunCableSetup (AppleModel::AppleIIe, kEnhanced, kOtherSlot, false);
    }



    //  A real //c's port 1 reads DSR not ready whatever the PC does. The
    //  one-time setup, which the wizard lists first for port 1, ignores DSR.
    TEST_METHOD (TheCableSetup_EndsReady_OnAnApple2cPort1WithDsrNotReady)
    {
        RunCableSetup (AppleModel::AppleIIc, "Apple2c", LinkWizardChecklist::kMinIIcPort, true);
    }



    //  A Wi-Fi modem: the dial goes through the firmware's terminal mode to
    //  the rig's modem, and the bootstrap over the modem's connection, at the
    //  wizard's Wi-Fi speed.
    TEST_METHOD (TheModemSetup_EndsReady_OnAnApple2eWithACard)
    {
        LinkWizardChecklist  checklist;
        std::vector<Step>    steps;
        std::string          printed;



        checklist.model              = AppleModel::AppleIIe;
        checklist.hasSuperSerialCard = true;
        checklist.hasWifiModem       = true;
        checklist.hasBlank525        = true;
        LinkWizardRoutes::ApplyModel (checklist);

        VirtualTimeRig             rig      (MakeOptions (kEnhanced, Medium::Modem, checklist, MakeFields()));
        const CassoLinkSettings  & settings = *rig.options.settings;

        Assert::IsTrue (settings.transport == LinkTransport::WifiModem, L"MakeSettings returns a Wi-Fi modem connection");
        Assert::AreEqual<DWORD> (LinkBootstrapSteps::kModemBaud, settings.baud, L"the wizard's Wi-Fi speed");

        steps = LinkBootstrapSteps::BuildForModem (LinkWizardRoutes::MakeBootstrapChoices (checklist), settings.baud, kPcAddress, CassoLinkSettings::kModemPort);

        for (const Step & step : steps)
        {
            printed = (step.text == LinkBootstrapSteps::kpszDial) ? TextEncoding::WideToNarrow (step.command) : printed;
        }

        rig.ReachPrompt();
        FollowSteps (rig, steps);
        Assert::AreEqual (std::string ("ATDT 192.168.1.50:6400"), printed, L"the dial command");
        Assert::AreEqual (printed, rig.modem.dialed, L"the modem dials what the wizard prints");

        AssertBootstrapEndsReady (rig, VirtualTimeRig::kConnectMs);
        Assert::AreEqual<uint16_t> (CassoLinkSettings::kModemPort, rig.streams.listenPort, L"the session listens on the port the wizard dials");
    }



    //  The one-time setup over an audio cable: the cassette steps typed at
    //  BASIC's prompt, then the bootstrap's audio into the cassette input.
    TEST_METHOD (TheAudioSetup_EndsReady_OnAnApple2e)
    {
        static constexpr double  kUsPerSecond = 1'000'000.0;

        LinkWizardChecklist           checklist;
        LinkBootstrapSteps::Cassette  cassette;
        std::vector<double>           halves;
        std::string                   command;



        checklist.model         = AppleModel::AppleIIe;
        checklist.hasAudioCable = true;
        checklist.hasBlank525   = true;
        LinkWizardRoutes::ApplyModel (checklist);

        VirtualTimeRig  rig (MakeOptions ("Apple2e", Medium::Cassette, checklist, LinkWizardConnectionFields()));

        Assert::IsTrue (rig.options.settings->transport == LinkTransport::Cassette, L"MakeSettings returns a cassette connection for an audio cable");

        AssertSucceeded (LinkAudioBootstrap::BuildCassetteLinkRecord (halves, command));
        command.pop_back();
        cassette.cassetteLink = true;
        cassette.readCommand  = TextEncoding::NarrowToWide (command);
        cassette.seconds      = (int) ceil (std::accumulate (halves.begin(), halves.end(), 0.0) / kUsPerSecond);
        Logger::WriteMessage (std::format ("{} seconds of audio\n", cassette.seconds).c_str());

        rig.ReachPrompt();
        FollowSteps (rig, LinkBootstrapSteps::Build (LinkWizardRoutes::MakeBootstrapChoices (checklist), cassette));
        AssertBootstrapEndsReady (rig, kReadyMs);
    }



    //  The disk the Save page saves for the settings, as
    //  ActionsLinkDisk::SaveLinkDiskImage makes it, but for the PC's adapters,
    //  in place of which it has a fixed one.
    static std::vector<Byte>  MakeSavedDisk (const LinkWizardChecklist & checklist, const CassoLinkSettings & settings)
    {
        std::vector<LinkWizardRoute>  routes  = LinkWizardRoutes::GetRoutes (checklist);
        NetworkAdapter                adapter;
        LinkShimOptions               shim;
        std::vector<Byte>             disk;
        std::vector<Byte>             file;



        Assert::IsTrue (std::ranges::find (routes, LinkWizardRoute::SaveToDevice) != routes.end(), L"the checklist allows the saved disk's route");
        Assert::IsTrue (LinkWizardRoutes::GetDiskKind (checklist) == LinkDiskChoices::Kind::AppleIIBoot, L"the Apple II boot disk");
        Assert::IsTrue (LinkWizardRoutes::GetDiskSize (checklist, LinkWizardRoute::SaveToDevice) == LinkDiskChoices::Size::Disk525, L"a 140K disk");

        adapter.address = { 192, 168, 1, 50 };
        adapter.mask    = { 255, 255, 255, 0 };
        adapter.gateway = { 192, 168, 1, 1 };

        shim.chip = LinkChip::W5100;
        shim.baud = settings.baud;
        shim.slot = CassoLinkShimBuilder::kUthernetSlot;
        AssertSucceeded (CassoLinkShimBuilder::MakeNetworkConfig (settings, { adapter }, shim.network));

        AssertSucceeded (LinkProgram::BuildUniversalBootDisk (shim, disk));
        AssertSucceeded (ActionsLinkDisk::WrapLinkDisk (disk, kDiskFile, file));
        return file;
    }



    //  An Uthernet II with a floppy emulator: the saved disk booted from drive
    //  1, and the connection started as the wizard starts it, with
    //  CassoLinkConnections::SetWizardLink and Start. The card gets an address
    //  from the emulated network's DHCP server, and listens on the port on the
    //  disk.
    TEST_METHOD (TheUthernetDisk_EndsReady_WithAnAddress)
    {
        LinkWizardChecklist         checklist;
        LinkWizardConnectionFields  fields;



        checklist.model             = AppleModel::AppleIIe;
        checklist.hasUthernet2      = true;
        checklist.hasFloppyEmulator = true;
        LinkWizardRoutes::ApplyModel (checklist);
        fields.address = kCardAddress;

        VirtualTimeRig               rig         (MakeOptions (kEnhanced, Medium::Network, checklist, fields));
        const CassoLinkSettings    & settings    = *rig.options.settings;
        CassoLinkConnections         connections (rig.streams, rig.folder, rig.fileIo);
        VirtualTimeRig::LineRelease  release     { rig.line };
        bool                         isReady     = false;

        Assert::IsTrue (settings.transport == LinkTransport::Uthernet, L"MakeSettings returns an Uthernet II connection");
        Assert::IsNotNull (rig.machine.GetRefs().uthernet, L"the card is installed");

        rig.BootDisk (MakeSavedDisk (checklist, settings));
        connections.SetWizardLink (&settings);
        AssertSucceeded (connections.Start (settings.name));

        isReady = rig.line.RunUntil ([&connections, &settings] ()
        {
            CassoLinkSession  * session = connections.GetSession (settings.name);

            return session != nullptr && session->GetState() == LinkState::Ready;
        }, kReadyMs);

        AssertThat (rig, isReady, "the wizard's link is Ready, connected to " + rig.streams.connectedTo);
        Assert::AreEqual (TextEncoding::WideToNarrow (kCardAddress), rig.streams.connectedTo, L"the address the PC connects to");
    }
};
