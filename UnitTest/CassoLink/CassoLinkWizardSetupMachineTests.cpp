#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/CassoLinkConnectionText.h"
#include "CassoExplorer/Model/LinkBootstrapChoices.h"
#include "CassoExplorer/Model/LinkWizardChecklist.h"
#include "CassoExplorer/Model/LinkWizardRoutes.h"
#include "Core/TextEncoding.h"
#include "CassoLinkWizardRig.h"
#include "VirtualTimeRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardSetupMachineTests
//
//  The CassoLink wizard's one-time setup on emulated Apples, on one virtual
//  clock (VirtualTimeRig), from a checklist to a link at Ready. The PC's
//  settings come from LinkWizardRoutes::MakeSettings, and the steps from the
//  calls the Setup page makes: LinkBootstrapSteps::Build, or
//  LinkBootstrapSteps::BuildForModem for a Wi-Fi modem. Each step's command is
//  typed on the Apple as the step's text instructs, at the ROM's BASIC prompt
//  with no DOS, and the step with no command and the text Choose Bootstrap
//  starts the session's bootstrap. Over a cable, the bootstrap is started as
//  CassoLinkManager::StartBootstrap starts it, on the wizard's connection.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkWizardSetupMachineTests)
{
public:

    using Medium  = VirtualTimeRig::Medium;
    using Options = VirtualTimeRig::Options;
    using Step    = LinkBootstrapSteps::Step;
    using Wizard  = CassoLinkWizardRig;

    static constexpr const wchar_t *  kPcAddress = L"192.168.1.50";

    //  The wizard's connection bootstrapped with the checklist's settings, and
    //  its link at Ready.
    static void  AssertConnectionEndsReady (VirtualTimeRig & rig)
    {
        const CassoLinkSettings    & settings    = *rig.options.settings;
        CassoLinkConnections         connections (rig.streams, rig.folder, rig.fileIo);
        VirtualTimeRig::LineRelease  release     { rig.line };
        std::optional<std::wstring>  result;
        bool                         isReady     = false;



        connections.SetWizardLink (&settings);

        AssertSucceeded (connections.Bootstrap (settings.name, false, [&result] (const LinkOperation & operation) -> std::wstring
        {
            result = FAILED (operation.result) ? CassoLinkConnectionText::DescribeFailure (operation) : std::wstring();
            return std::wstring();
        }));

        rig.WaitFor ([&connections, &settings, &result, &isReady] ()
        {
            CassoLinkSession  * session = connections.GetSession (settings.name);

            connections.RunCompletions();
            isReady = result == std::wstring() && session != nullptr && session->GetState() == LinkState::Ready;

            return result.has_value() && (isReady || !result->empty());
        }, VirtualTimeRig::kConnectMs);

        Wizard::AssertThat (rig, isReady, "the link is Ready after the bootstrap: " + TextEncoding::WideToNarrow (result.value_or (L"the bootstrap has not ended")));
    }



    //  The one-time setup over a serial cable to `port`, a card's slot or a
    //  //c's port. A //c's port 1 starts with the step that turns the Apple off
    //  and on, and the others at the prompt.
    static void  RunCableSetup (AppleModel model, const char * machineId, int port, bool isDsrOff = false)
    {
        LinkWizardChecklist  checklist = Wizard::MakeCableChecklist (model, port);
        Options              options   = Wizard::MakeOptions (machineId, Medium::Serial, checklist, Wizard::MakeFields());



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

        Wizard::FollowSteps (rig, steps);
        AssertConnectionEndsReady (rig);
        Assert::AreEqual (isDsrOff, (dynamic_cast<Acia6551 *> (rig.line.GetChip())->GetStatus() & Acia6551::kStatusDsr) != 0, L"the port's DSR input");
    }



    TEST_METHOD (TheCableSetup_EndsReady_OnAnApple2eWithACardInSlot4)
    {
        RunCableSetup (AppleModel::AppleIIe, Wizard::kEnhanced, Wizard::kOtherSlot);
    }



    TEST_METHOD (TheCableSetup_EndsReady_OnAnApple2PlusWithACard)
    {
        RunCableSetup (AppleModel::AppleII, Wizard::kPlus, LinkWizardChecklist::kDefaultSscSlot);
    }



    TEST_METHOD (TheCableSetup_EndsReady_OnAnApple2cPort2)
    {
        RunCableSetup (AppleModel::AppleIIc, Wizard::kIIc, LinkWizardChecklist::kMaxIIcPort);
    }



    //  A real //c's port 1 reads DSR not ready whatever the PC does. The
    //  one-time setup, which the wizard lists first for port 1, ignores DSR.
    TEST_METHOD (TheCableSetup_EndsReady_OnAnApple2cPort1WithDsrNotReady)
    {
        RunCableSetup (AppleModel::AppleIIc, Wizard::kIIc, LinkWizardChecklist::kMinIIcPort, true);
    }



    TEST_METHOD (TheCableSetup_EndsReady_OnAnApple2cPlusPort2)
    {
        RunCableSetup (AppleModel::AppleIIcPlus, Wizard::kIIcPlus, LinkWizardChecklist::kMaxIIcPort);
    }



    TEST_METHOD (TheCableSetup_EndsReady_OnAnApple2cPlusPort1)
    {
        RunCableSetup (AppleModel::AppleIIcPlus, Wizard::kIIcPlus, LinkWizardChecklist::kMinIIcPort);
    }



    //  A Wi-Fi modem: the dial goes through the firmware's terminal mode to
    //  the rig's modem, and the bootstrap over the modem's connection, at the
    //  wizard's Wi-Fi speed.
    static void  RunModemSetup (AppleModel model, const char * machineId)
    {
        LinkWizardChecklist        checklist = Wizard::MakeModemChecklist (model);
        VirtualTimeRig             rig       (Wizard::MakeOptions (machineId, Medium::Modem, checklist, Wizard::MakeFields()));
        const CassoLinkSettings  & settings  = *rig.options.settings;
        std::vector<Step>          steps     = LinkBootstrapSteps::BuildForModem (LinkWizardRoutes::MakeBootstrapChoices (checklist), settings.baud, kPcAddress, CassoLinkSettings::kModemPort);
        std::string                printed;



        Assert::IsTrue (settings.transport == LinkTransport::WifiModem, L"MakeSettings returns a Wi-Fi modem connection");
        Assert::AreEqual<DWORD> (LinkBootstrapSteps::kModemBaud, settings.baud, L"the wizard's Wi-Fi speed");

        for (const Step & step : steps)
        {
            printed = (step.text == LinkBootstrapSteps::kpszDial) ? TextEncoding::WideToNarrow (step.command) : printed;
        }

        rig.ReachPrompt();
        Wizard::FollowSteps (rig, steps);
        Assert::AreEqual (std::string ("ATDT 192.168.1.50:6400"), printed, L"the dial command");
        Assert::AreEqual (printed, rig.modem.dialed, L"the modem dials what the wizard prints");

        rig.StartSession (true);
        Wizard::AssertThat (rig, rig.isReady, std::format ("the link is Ready after the bootstrap: {:08X} {}", (uint32_t) rig.bootstrap->result, rig.bootstrap->message));
        Assert::AreEqual<uint16_t> (CassoLinkSettings::kModemPort, rig.streams.listenPort, L"the session listens on the port the wizard dials");
    }



    TEST_METHOD (TheModemSetup_EndsReady_OnAnApple2eWithACard)
    {
        RunModemSetup (AppleModel::AppleIIe, Wizard::kEnhanced);
    }



    TEST_METHOD (TheModemSetup_EndsReady_OnAnApple2cPort2)
    {
        RunModemSetup (AppleModel::AppleIIc, Wizard::kIIc);
    }
};
