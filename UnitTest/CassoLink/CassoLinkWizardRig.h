#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/CassoLinkShimBuilder.h"
#include "CassoExplorer/Model/LinkBootstrapChoices.h"
#include "CassoExplorer/Model/LinkWizardChecklist.h"
#include "CassoExplorer/Model/LinkWizardRoutes.h"
#include "Core/TextEncoding.h"
#include "Seams/Win32NetworkAdapters.h"
#include "VirtualTimeRig.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardRig
//
//  What the CassoLink wizard's machine tests share: checklists checked as a
//  user checks them, the VirtualTimeRig options for a checklist, and the Setup
//  page's steps typed on the Apple.
//
////////////////////////////////////////////////////////////////////////////////

struct CassoLinkWizardRig
{
    using Assert  = Microsoft::VisualStudio::CppUnitTestFramework::Assert;
    using Medium  = VirtualTimeRig::Medium;
    using Options = VirtualTimeRig::Options;
    using Step    = LinkBootstrapSteps::Step;

    static constexpr int           kOtherSlot = 4;
    static constexpr char          kCtrlA     = '\x01';
    static constexpr char          kReturn    = '\r';
    static constexpr const char *  kPlus      = "Apple2Plus";
    static constexpr const char *  kEnhanced  = "Apple2eEnhanced";
    static constexpr const char *  kIIc       = "Apple2c";
    static constexpr const char *  kIIcPlus   = "Apple2cPlus";

    static constexpr const wchar_t *  kPcName = L"CASSO-PC";



    static bool  IsIIcFamily (AppleModel model) { return model == AppleModel::AppleIIc || model == AppleModel::AppleIIcPlus; }

    //  The checklist of a serial cable to `port`, a Super Serial Card's slot or
    //  a //c's port, and a blank disk.
    static LinkWizardChecklist  MakeCableChecklist (AppleModel model, int port)
    {
        LinkWizardChecklist  checklist;
        bool                 isIIc = IsIIcFamily (model);



        checklist.model              = model;
        checklist.hasSuperSerialCard = !isIIc;
        checklist.sscSlot            = isIIc ? checklist.sscSlot : port;
        checklist.iicPort            = isIIc ? port : checklist.iicPort;
        checklist.hasNullModemCable  = true;
        checklist.hasBlank525        = true;
        LinkWizardRoutes::ApplyModel (checklist);

        return checklist;
    }

    //  The checklist of a Wi-Fi modem on a //e's card in slot 2 or on a //c.
    static LinkWizardChecklist  MakeModemChecklist (AppleModel model)
    {
        LinkWizardChecklist  checklist;



        checklist.model              = model;
        checklist.hasSuperSerialCard = !IsIIcFamily (model);
        checklist.hasWifiModem       = true;
        checklist.hasBlank525        = true;
        LinkWizardRoutes::ApplyModel (checklist);

        return checklist;
    }

    //  The connection page with the PC's one COM port and Any chosen.
    static LinkWizardConnectionFields  MakeFields()
    {
        LinkWizardConnectionFields  fields;



        fields.comPorts = { L"COM9" };
        return fields;
    }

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

    //  What CassoLinkShimBuilder::MakeShimOptions returns for the settings on
    //  a PC with this name and adapter. A search has no address, and gets the
    //  default network.
    static LinkShimOptions  MakeShimOptions (const CassoLinkSettings & settings)
    {
        LinkShimOptions  options;
        NetworkAdapter   adapter;



        if (settings.transport != LinkTransport::Uthernet)
        {
            return CassoLinkShimBuilder::MakeShimOptions (kPcName, settings);
        }

        adapter.address = { 192, 168, 1, 50 };
        adapter.mask    = { 255, 255, 255, 0 };
        adapter.gateway = { 192, 168, 1, 1 };

        options.chip = LinkChip::W5100;
        options.baud = settings.baud;
        options.slot = LinkWizardChecklist::kDefaultUthernetSlot;

        if (!settings.IsSearch())
        {
            AssertSucceeded (CassoLinkShimBuilder::MakeNetworkConfig (settings, { adapter }, options.network));
        }

        return options;
    }

    static void  AssertThat (VirtualTimeRig & rig, bool condition, const std::string & what)
    {
        Assert::IsTrue (condition, TextEncoding::NarrowToWide (condition ? what : what + rig.GetScreen() + rig.Describe (0)).c_str());
    }

    static std::string  FormatStep (const Step & step)
    {
        return std::format ("{} [{}]", TextEncoding::WideToNarrow (step.text), TextEncoding::WideToNarrow (step.command));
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
            else
            {
                AssertThat (rig, !isTyped && step.text.find (L"Ctrl+Reset") != std::wstring::npos, "a step the test cannot follow: " + FormatStep (step));
                rig.PowerOn();
                rig.ReachPrompt();
            }
        }

        AssertThat (rig, chosen == 1, "the last step is Choose Bootstrap");
    }
};
