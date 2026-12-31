#include "Pch.h"

#include "CassoExplorer/CassoExplorerLinkDialog.h"
#include "CassoExplorer/CassoLinkWizard.h"
#include "CassoExplorer/ILinkWizardHost.h"
#include "CassoExplorer/LinkWizard/LinkWizardAdtProPage.h"
#include "CassoExplorer/LinkWizard/LinkWizardBootPage.h"
#include "CassoExplorer/LinkWizard/LinkWizardConnectionPage.h"
#include "CassoExplorer/LinkWizard/LinkWizardRoutePage.h"
#include "CassoExplorer/LinkWizard/LinkWizardSavePage.h"
#include "CassoExplorer/LinkWizard/LinkWizardSetupPage.h"
#include "CassoExplorer/LinkWizard/LinkWizardWritePage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FakeLinkWizardHost
//
//  Records the wizard's calls into CassoLink and answers them from fields a
//  test sets.
//
////////////////////////////////////////////////////////////////////////////////

class FakeLinkWizardHost : public ILinkWizardHost
{
public:
    HRESULT  SetWizardLink (const CassoLinkSettings * settings) override
    {
        links.push_back (settings != nullptr ? std::optional<CassoLinkSettings> (*settings) : std::nullopt);
        return S_OK;
    }

    HRESULT  StartBootstrap (const std::string & link, const LinkBootstrapChoices & choices, BootstrapDone done) override
    {
        UNREFERENCED_PARAMETER (link);

        bootstraps.push_back (choices);
        bootstrapDone = std::move (done);
        return S_OK;
    }

    std::vector<LinkBootstrapSteps::Step>  GetBootstrapSteps (const std::string & link, const LinkBootstrapChoices & choices) override
    {
        UNREFERENCED_PARAMETER (link);
        UNREFERENCED_PARAMETER (choices);

        return steps;
    }

    HRESULT  OfferDisk (const std::string & link, const std::string & fileName, std::vector<Byte> bytes) override
    {
        UNREFERENCED_PARAMETER (link);
        UNREFERENCED_PARAMETER (bytes);

        offered.push_back (fileName);
        return S_OK;
    }

    void               WithdrawDisk     (const std::string & link) override       { UNREFERENCED_PARAMETER (link); ++withdrawals; }
    LinkOfferProgress  GetOfferProgress (const std::string & link) const override { UNREFERENCED_PARAMETER (link); return offer; }

    void  StartDiskWrite (const std::string & link, int drive, LinkDiskChoices::Kind kind, const std::wstring & usersDisk, std::function<void()> onNoDisk) override
    {
        UNREFERENCED_PARAMETER (link);
        UNREFERENCED_PARAMETER (kind);
        UNREFERENCED_PARAMETER (usersDisk);

        writes.push_back (drive);
        noDisk = std::move (onNoDisk);
    }

    LinkWriteProgress                  GetDiskWriteProgress (const std::string & link) const override { UNREFERENCED_PARAMETER (link); return write; }
    std::vector<LinkTreeEntry::Drive>  GetDrives            (const std::string & link) const override { UNREFERENCED_PARAMETER (link); return drives; }

    std::wstring  SaveImage (const std::wstring & path, LinkDiskChoices::Size size, LinkDiskChoices::Kind kind, const CassoLinkSettings & settings,
                             const std::wstring & sosDiskPath) override
    {
        UNREFERENCED_PARAMETER (kind);
        UNREFERENCED_PARAMETER (settings);
        UNREFERENCED_PARAMETER (sosDiskPath);

        savedPath = path;
        savedSize = size;
        ++saves;
        return std::wstring();
    }

    std::wstring  MakeDiskImage (LinkDiskChoices::Size size, LinkDiskChoices::Kind kind, const CassoLinkSettings & settings, const std::wstring & sosDiskPath,
                                 const std::wstring & fileName, std::vector<Byte> & outBytes) override
    {
        UNREFERENCED_PARAMETER (size);
        UNREFERENCED_PARAMETER (kind);
        UNREFERENCED_PARAMETER (settings);
        UNREFERENCED_PARAMETER (sosDiskPath);
        UNREFERENCED_PARAMETER (fileName);

        outBytes.assign (1, 0);
        return std::wstring();
    }

    bool  BrowseSavePath (LinkDiskChoices::Kind kind, LinkDiskChoices::Size size, std::wstring & ioPath) override
    {
        UNREFERENCED_PARAMETER (kind);
        UNREFERENCED_PARAMETER (size);

        ioPath = L"C:\\Disks\\CassoLink.po";
        return true;
    }

    bool  BrowseSosDisk (std::wstring & ioPath) override { UNREFERENCED_PARAMETER (ioPath); return false; }

    bool  IsConnectionReplying (const std::string & link) const override { UNREFERENCED_PARAMETER (link); return replying; }
    bool  IsConnectionLoading  (const std::string & link) const override { UNREFERENCED_PARAMETER (link); return loading; }

    HRESULT  ListComPorts     (std::vector<std::wstring> & outPorts) override                     { outPorts = comPorts; return S_OK; }
    HRESULT  ListAudioDevices (bool inputs, std::vector<AudioDeviceChoice> & outDevices) override { UNREFERENCED_PARAMETER (inputs); outDevices.clear(); return S_OK; }

    std::vector<std::wstring>  GetPcAddresses() override { return { L"192.168.1.20" }; }

    std::string  FindOrAddConnection (const CassoLinkSettings & settings) override
    {
        added.push_back (settings);
        return settings.name;
    }

    void  SaveChecklist (const LinkWizardChecklist & checklist) override { savedChecklists.push_back (checklist); }

    void  StartTour() override { ++tours; }
    void  ShowHelp()  override { ++helps; }

    //  The last connection the wizard set, or none for a cleared one.
    bool  IsLinkCleared() const { return !links.empty() && !links.back().has_value(); }

    std::vector<std::optional<CassoLinkSettings>>  links;
    std::vector<LinkBootstrapChoices>              bootstraps;
    BootstrapDone                                  bootstrapDone;
    std::vector<LinkBootstrapSteps::Step>          steps       = { LinkBootstrapSteps::Step { L"Type this on the computer:", L"IN#2" } };
    std::vector<std::string>                       offered;
    std::vector<std::wstring>                      comPorts    = { L"COM3" };
    int                                            withdrawals = 0;
    LinkOfferProgress                              offer;
    std::vector<int>                               writes;
    std::function<void()>                          noDisk;
    LinkWriteProgress                              write;
    std::vector<LinkTreeEntry::Drive>              drives;
    std::wstring                                   savedPath;
    LinkDiskChoices::Size                          savedSize   = LinkDiskChoices::Size::Disk525;
    int                                            saves       = 0;
    bool                                           replying    = false;
    bool                                           loading     = false;
    std::vector<CassoLinkSettings>                 added;
    std::vector<LinkWizardChecklist>               savedChecklists;
    int                                            tours       = 0;
    int                                            helps       = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardTests
//
//  The wizard is built and driven without a window, as DxuiWizardTests does:
//  a test subclass calls OnCreate for the pages and OnCancel for Cancel, and
//  the fake host answers for CassoLink.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkWizardTests)
{
public:
    using Page = LinkWizardPage;

    class TestWizard : public CassoLinkWizard
    {
    public:
        TestWizard (ILinkWizardHost & host, const LinkWizardChecklist & checklist) : CassoLinkWizard (host, checklist) {}

        void  Build()  { OnCreate(); }
        void  Cancel() { OnCancel(); }

        template <class T>
        T *  GetPageAs (Page page) const { return dynamic_cast<T *> (GetLinkPage (page)); }
    };

    //  The text as a page of a wizard for the model has it.
    static std::wstring  Named (const std::wstring & text, AppleModel model = AppleModel::AppleIIe)
    {
        return LinkWizardPageBase::UseModelName (text, model);
    }


    static LinkWizardChecklist  MakeSerialChecklist()
    {
        LinkWizardChecklist  checklist;

        checklist.model              = AppleModel::AppleIIe;
        checklist.hasSuperSerialCard = true;
        checklist.hasNullModemCable  = true;
        checklist.hasBlank525        = true;
        return checklist;
    }

    static LinkWizardChecklist  MakeAdtProSerialChecklist()
    {
        LinkWizardChecklist  checklist = MakeSerialChecklist();

        checklist.hasAdtProDisk = true;
        return checklist;
    }

    //  Next from the first page to the route page.
    static void  GoToRoute (TestWizard & wizard)
    {
        wizard.GoNext();
        wizard.GoNext();
        wizard.GoNext();
        Assert::AreEqual ((int) Page::Route, wizard.GetActiveIndex());
    }


    TEST_METHOD (SetupRoute_PagesInOrder)
    {
        FakeLinkWizardHost  host;
        TestWizard          wizard (host, MakeSerialChecklist());

        wizard.Build();
        GoToRoute (wizard);

        Assert::IsTrue ((int) LinkWizardRoute::Bootstrap == (int) wizard.GetRoute());
        Assert::AreEqual (L"Start CassoLink", wizard.GetSteps()[CassoLinkWizard::kRouteStepCount].c_str());

        wizard.GoNext();
        Assert::AreEqual ((int) Page::Setup, wizard.GetActiveIndex());

        host.replying = true;
        wizard.GetPageAs<LinkWizardSetupPage> (Page::Setup)->Send();
        wizard.Poll (0);
        wizard.GoNext();
        Assert::AreEqual ((int) Page::Write, wizard.GetActiveIndex());

        wizard.GoNext();
        Assert::AreEqual ((int) Page::Write, wizard.GetActiveIndex(), L"Next is disabled until the write ends");

        host.drives.push_back (LinkTreeEntry::Drive());
        wizard.Poll (0);
        wizard.GetPageAs<LinkWizardWritePage> (Page::Write)->Write();
        host.write.state = LinkWriteProgress::State::Done;
        wizard.Poll (0);
        wizard.GoNext();
        Assert::AreEqual ((int) Page::Boot, wizard.GetActiveIndex());

        //  The Apple replies from the typed program until it restarts.
        wizard.Poll (0);
        Assert::IsFalse (wizard.IsNextEnabled(), L"Next is disabled until the Apple restarts");
        host.replying = false;
        wizard.Poll (1);
        host.replying = true;
        wizard.Poll (2);
        wizard.GoNext();
        Assert::AreEqual ((int) Page::Finish, wizard.GetActiveIndex());
        Assert::IsTrue   (wizard.IsLastPage());
    }


    TEST_METHOD (SetupPage_SlotCommandAndNextWaitsForTheApple)
    {
        FakeLinkWizardHost     host;
        TestWizard             wizard (host, MakeSerialChecklist());
        LinkWizardSetupPage  * setup = nullptr;

        wizard.Build();
        GoToRoute (wizard);
        wizard.GoNext();

        setup = wizard.GetPageAs<LinkWizardSetupPage> (Page::Setup);
        Assert::IsFalse  (wizard.IsNextEnabled(), L"Next is disabled before Send");
        Assert::AreEqual (L"IN#2", setup->GetListedSteps()[0].second.c_str());
        Assert::IsTrue   (host.links.back().has_value(), L"the wizard's connection is set");

        setup->Send();
        Assert::AreEqual ((size_t) 1, host.bootstraps.size());
        Assert::AreEqual (2, host.bootstraps[0].slot);

        wizard.Poll (0);
        Assert::IsFalse (wizard.IsNextEnabled(), L"Next is disabled until the Apple answers");

        host.replying = true;
        wizard.Poll (1);
        Assert::IsTrue (wizard.IsNextEnabled());
    }


    //  CassoLink is running on the Apple from an earlier bootstrap.
    TEST_METHOD (SetupPage_AnAppleThatAnswersWithoutABootstrap_EnablesNext)
    {
        FakeLinkWizardHost     host;
        TestWizard             wizard (host, MakeSerialChecklist());
        LinkWizardSetupPage  * setup = nullptr;

        wizard.Build();
        GoToRoute (wizard);
        wizard.GoNext();

        setup = wizard.GetPageAs<LinkWizardSetupPage> (Page::Setup);
        wizard.Poll (0);
        Assert::IsFalse (wizard.IsNextEnabled(), L"Next is disabled with no answer");

        host.loading = true;
        wizard.Poll (1);
        Assert::AreEqual (Named (LinkWizardSetupPage::kpszRunning).c_str(), setup->GetStatusText().c_str());
        Assert::IsFalse  (wizard.IsNextEnabled(), L"Next is disabled while the program loads");

        host.loading  = false;
        host.replying = true;
        wizard.Poll (1);
        Assert::IsTrue   (wizard.IsNextEnabled());
        Assert::AreEqual ((size_t) 0, host.bootstraps.size(), L"nothing was typed");
        Assert::AreEqual (LinkWizardSetupPage::GetConnectedText (AppleModel::AppleIIe).c_str(), setup->GetStatusText().c_str());
    }


    //  Another program has the COM port. The connection opens it again by
    //  itself, so the text is cleared once the open succeeds.
    TEST_METHOD (SetupPage_APortAnotherProgramHas_IsReported_UntilItOpens)
    {
        FakeLinkWizardHost     host;
        TestWizard             wizard (host, MakeSerialChecklist());
        LinkWizardSetupPage  * setup = nullptr;

        wizard.Build();
        GoToRoute (wizard);
        wizard.GoNext();

        setup = wizard.GetPageAs<LinkWizardSetupPage> (Page::Setup);
        host.offer.openFailure = "COM3 is in use by another program.";
        wizard.Poll (0);
        Assert::AreEqual (L"Failed: COM3 is in use by another program.", setup->GetStatusText().c_str());
        Assert::IsTrue   (setup->GetStatusState() == DxuiProgressBar::State::Failed);

        host.offer.openFailure.clear();
        wizard.Poll (1);
        Assert::AreEqual (L"", setup->GetStatusText().c_str());
    }


    //  The power cycle is no remedy for a port that failed to open.
    TEST_METHOD (SetupPage_ABootstrapOnAPortAnotherProgramHas_ListsNoPowerCycle)
    {
        FakeLinkWizardHost     host;
        TestWizard             wizard (host, MakeSerialChecklist());
        LinkWizardSetupPage  * setup = nullptr;

        host.steps = { LinkBootstrapSteps::Step { LinkBootstrapSteps::kpszPowerOff, L"" } };

        wizard.Build();
        GoToRoute (wizard);
        wizard.GoNext();

        setup = wizard.GetPageAs<LinkWizardSetupPage> (Page::Setup);
        setup->Send();
        host.offer.openFailure = "COM3 is in use by another program.";
        host.bootstrapDone (L"COM3 is in use by another program.");
        wizard.Poll (0);
        Assert::AreEqual (L"Failed: COM3 is in use by another program.", setup->GetStatusText().c_str());
    }


    TEST_METHOD (BootPage_APortAnotherProgramHas_IsReported_UntilItOpens)
    {
        FakeLinkWizardHost    host;
        LinkWizardChecklist   checklist = MakeSerialChecklist();
        LinkWizardBootPage  * boot      = nullptr;

        checklist.hasFloppyEmulator = true;

        TestWizard  wizard (host, checklist);

        wizard.Build();
        GoToRoute (wizard);
        wizard.GoNext();
        wizard.GetPageAs<LinkWizardSavePage> (Page::Save)->Save();
        wizard.GoNext();
        Assert::AreEqual ((int) Page::Boot, wizard.GetActiveIndex());

        boot = wizard.GetPageAs<LinkWizardBootPage> (Page::Boot);
        host.offer.openFailure = "COM3 is in use by another program.";
        wizard.Poll (0);
        Assert::AreEqual (L"Failed: COM3 is in use by another program.", boot->GetStatusText().c_str());

        //  The wait for the Apple is counted from the open.
        wizard.Poll (CassoLinkWizard::kAnswerTimeoutMs);
        host.offer.openFailure.clear();
        wizard.Poll (CassoLinkWizard::kAnswerTimeoutMs + 1);
        Assert::AreEqual (Named (LinkWizardPageBase::kpszWaiting).c_str(), boot->GetStatusText().c_str());

        host.replying = true;
        wizard.Poll (CassoLinkWizard::kAnswerTimeoutMs + 2);
        Assert::IsTrue (wizard.IsNextEnabled());
    }


    TEST_METHOD (UseModelName_ReplacesComputerAfterYourOrThe)
    {
        Assert::AreEqual (L"Put a disk in your Apple //c's drive.",         Named (L"Put a disk in your computer's drive.", AppleModel::AppleIIc).c_str());
        Assert::AreEqual (L"Waiting for the Apple IIgs...",                 Named (L"Waiting for the computer...", AppleModel::AppleIIgs).c_str());
        Assert::AreEqual (L"The Apple //e answered. The Apple //e is on.",  Named (L"The computer answered. The computer is on.").c_str());
        Assert::AreEqual (L"your Apple //c is connected",                   Named (L"your Apple //c is connected", AppleModel::AppleIIc).c_str());
        Assert::AreEqual (L"On an Apple //c, ADTPro's client",              Named (L"On an Apple //c, ADTPro's client").c_str());
        Assert::AreEqual (L"your Apple computer",                           Named (L"your Apple computer").c_str());
    }


    //  The Apple replies from the typed program when the page opens. Its
    //  reply counts after it has stopped and started again.
    TEST_METHOD (BootPage_AfterTheOneTimeSetup_NextWaitsForTheRestart)
    {
        FakeLinkWizardHost    host;
        TestWizard            wizard (host, MakeSerialChecklist());
        LinkWizardBootPage  * boot = nullptr;

        host.replying = true;
        host.drives.push_back (LinkTreeEntry::Drive());
        host.write.state = LinkWriteProgress::State::Done;

        wizard.Build();
        GoToRoute (wizard);
        wizard.GoNext();
        wizard.GetPageAs<LinkWizardSetupPage> (Page::Setup)->Send();
        wizard.Poll (0);
        wizard.GoNext();
        wizard.GetPageAs<LinkWizardWritePage> (Page::Write)->Write();
        wizard.Poll (0);
        wizard.GoNext();
        Assert::AreEqual ((int) Page::Boot, wizard.GetActiveIndex());

        boot = wizard.GetPageAs<LinkWizardBootPage> (Page::Boot);

        //  The wait for the Apple is counted from its restart.
        wizard.Poll (0);
        wizard.Poll (CassoLinkWizard::kAnswerTimeoutMs * 2);
        Assert::IsFalse  (wizard.IsNextEnabled(), L"Next is disabled before the restart");
        Assert::IsTrue   (boot->GetStatusState() == DxuiProgressBar::State::Indeterminate, L"no timeout before the restart");

        host.replying = false;
        wizard.Poll (CassoLinkWizard::kAnswerTimeoutMs * 2 + 1);
        Assert::IsFalse (wizard.IsNextEnabled());

        host.replying = true;
        wizard.Poll (CassoLinkWizard::kAnswerTimeoutMs * 2 + 2);
        Assert::IsTrue (wizard.IsNextEnabled());
    }


    TEST_METHOD (WritePage_ThePercentageIsBesideTheBar_AndTheStatusUnderIt)
    {
        FakeLinkWizardHost     host;
        TestWizard             wizard (host, MakeSerialChecklist());
        LinkWizardWritePage  * write = nullptr;

        host.replying = true;
        host.drives.push_back (LinkTreeEntry::Drive());

        wizard.Build();
        GoToRoute (wizard);
        wizard.GoNext();
        wizard.GetPageAs<LinkWizardSetupPage> (Page::Setup)->Send();
        wizard.Poll (0);
        wizard.GoNext();

        write = wizard.GetPageAs<LinkWizardWritePage> (Page::Write);
        write->Write();
        host.write.state    = LinkWriteProgress::State::Running;
        host.write.progress = 0.5;
        wizard.Poll (0);
        Assert::AreEqual (L"50%", write->GetStatusPercent().c_str());
        Assert::AreEqual (LinkWizardWritePage::kpszWriting, write->GetStatusText().c_str());

        host.write.state = LinkWriteProgress::State::Done;
        wizard.Poll (1);
        Assert::AreEqual (L"", write->GetStatusPercent().c_str());
    }


    TEST_METHOD (SetupPage_NoAnswerListsWhatToCheck)    {
        FakeLinkWizardHost     host;
        TestWizard             wizard (host, MakeSerialChecklist());
        LinkWizardSetupPage  * setup = nullptr;

        wizard.Build();
        GoToRoute (wizard);
        wizard.GoNext();

        setup = wizard.GetPageAs<LinkWizardSetupPage> (Page::Setup);
        setup->Send();
        wizard.Poll (0);
        wizard.Poll (CassoLinkWizard::kAnswerTimeoutMs);

        Assert::IsTrue  (setup->GetStatusState() == DxuiProgressBar::State::Failed);
        Assert::IsFalse (wizard.IsNextEnabled());
    }


    static LinkWizardChecklist  MakeWifiChecklist()
    {
        LinkWizardChecklist  checklist;

        checklist.model              = AppleModel::AppleIIe;
        checklist.hasSuperSerialCard = true;
        checklist.hasWifiModem       = true;
        checklist.hasBlank525        = true;
        return checklist;
    }

    //  The Setup page for a Wi-Fi modem set to `baud`.
    static LinkWizardSetupPage *  GoToWifiSetup (TestWizard & wizard, DWORD baud)
    {
        wizard.Build();
        GoToRoute (wizard);
        wizard.GetFields().wifiSpeedIndex = CassoExplorerLinkChoices::GetSpeedIndex (baud);
        wizard.GoNext();
        Assert::AreEqual ((int) Page::Setup, wizard.GetActiveIndex());

        return wizard.GetPageAs<LinkWizardSetupPage> (Page::Setup);
    }

    //  The checklist on a //c, which has no Super Serial Card.
    static LinkWizardChecklist  MakeIIc (LinkWizardChecklist checklist)
    {
        checklist.model              = AppleModel::AppleIIc;
        checklist.hasSuperSerialCard = false;
        return checklist;
    }

    //  The Connection page for a checklist.
    static LinkWizardConnectionPage *  GoToConnection (TestWizard & wizard)
    {
        wizard.Build();
        wizard.GoNext();
        wizard.GoNext();
        Assert::AreEqual ((int) Page::Connection, wizard.GetActiveIndex());

        return wizard.GetPageAs<LinkWizardConnectionPage> (Page::Connection);
    }


    TEST_METHOD (SetupPage_WifiModemSetsTheSpeedThenDials)
    {
        FakeLinkWizardHost                                  host;
        TestWizard                                          wizard (host, MakeWifiChecklist());
        LinkWizardSetupPage                               * setup = nullptr;
        std::vector<std::pair<std::wstring, std::wstring>>  steps;

        wizard.Build();
        GoToRoute (wizard);
        wizard.GoNext();
        Assert::AreEqual ((int) Page::Setup, wizard.GetActiveIndex(), L"the default Wi-Fi speed reaches the steps");

        setup = wizard.GetPageAs<LinkWizardSetupPage> (Page::Setup);
        steps = setup->GetListedSteps();

        Assert::AreEqual ((size_t) 6, steps.size());
        Assert::AreEqual (L"IN#2",                   steps[0].second.c_str());
        Assert::AreEqual (L"14B",                    steps[1].second.c_str());
        Assert::AreEqual (L"T",                      steps[2].second.c_str());
        Assert::AreEqual (L"ATDT 192.168.1.20:6400", steps[3].second.c_str());
        Assert::AreEqual (L"Q",                      steps[4].second.c_str());
        Assert::AreEqual (L"",                       steps[5].second.c_str());
        Assert::IsTrue   (steps[3].first.find (LinkBootstrapSteps::kpszDial) != std::wstring::npos);
        Assert::IsTrue   (setup->IsSendEnabled());
        Assert::IsFalse  (setup->IsWrongSpeedShown());
    }


    TEST_METHOD (BuildForModem_At19200_ListsNoSteps)
    {
        LinkBootstrapChoices  choices;

        Assert::IsTrue (LinkBootstrapSteps::BuildForModem (choices, 19200, L"10.0.0.5", CassoLinkSettings::kModemPort).empty());
    }


    TEST_METHOD (BuildForModem_AppleIIcUsesPort2)
    {
        LinkBootstrapChoices                   choices;
        std::vector<LinkBootstrapSteps::Step>  steps;

        choices.port    = LinkBootstrapChoices::Port::AppleIIcSerial;
        choices.iicPort = 1;
        steps = LinkBootstrapSteps::BuildForModem (choices, LinkBootstrapSteps::kModemBaud, L"10.0.0.5", CassoLinkSettings::kModemPort);

        Assert::AreEqual (L"IN#2", steps[0].command.c_str());
    }


    TEST_METHOD (SetupPage_WifiModemAt19200_ListsNoStepsAndDisablesSend)
    {
        FakeLinkWizardHost     host;
        TestWizard             wizard (host, MakeWifiChecklist());
        LinkWizardSetupPage  * setup = GoToWifiSetup (wizard, 19200);

        Assert::IsTrue  (setup->GetListedSteps().empty());
        Assert::IsTrue  (setup->IsWrongSpeedShown());
        Assert::IsFalse (setup->IsSendEnabled());
    }


    TEST_METHOD (ConnectionFields_DefaultWifiSpeedIs9600)
    {
        LinkWizardConnectionFields  fields;

        Assert::AreEqual ((DWORD) 9600, CassoExplorerLinkChoices::kSpeeds[fields.wifiSpeedIndex]);
        Assert::AreEqual ((DWORD) 9600, LinkWizardRoutes::MakeSettings (MakeWifiChecklist(), fields).baud);
    }


    TEST_METHOD (MakeBootstrapChoices_WifiModemOnIIcPort1_UsesPort2)
    {
        LinkWizardChecklist   checklist;
        LinkBootstrapChoices  choices;

        checklist.model        = AppleModel::AppleIIc;
        checklist.hasWifiModem = true;
        checklist.iicPort      = 1;
        choices = LinkWizardRoutes::MakeBootstrapChoices (checklist);

        Assert::IsTrue   (choices.port == LinkBootstrapChoices::Port::AppleIIcSerial);
        Assert::AreEqual (2, choices.iicPort);
    }


    TEST_METHOD (MakeSettings_WifiModem_UsesTheWifiSpeedForBoth)
    {
        LinkWizardConnectionFields  fields;
        CassoLinkSettings           settings;

        fields.speedIndex     = CassoExplorerLinkChoices::GetSpeedIndex (115200);
        fields.wifiSpeedIndex = CassoExplorerLinkChoices::GetSpeedIndex (19200);
        settings = LinkWizardRoutes::MakeSettings (MakeWifiChecklist(), fields);

        Assert::IsTrue   (settings.transport == LinkTransport::WifiModem);
        Assert::AreEqual ((DWORD) 19200, settings.baud);
        Assert::AreEqual (settings.baud, settings.bootstrapBaud);
    }


    TEST_METHOD (MakeAdtProSettings_SerialAt9600_Uses115200)
    {
        LinkWizardConnectionFields  fields;

        fields.comPorts     = { L"COM3" };
        fields.comPortIndex = 1;
        fields.speedIndex   = CassoExplorerLinkChoices::GetSpeedIndex (9600);
        Assert::AreEqual ((DWORD) 115200, LinkWizardRoutes::MakeAdtProSettings (MakeSerialChecklist(), fields).baud);

        fields.speedIndex   = CassoExplorerLinkChoices::GetSpeedIndex (19200);
        Assert::AreEqual ((DWORD) 19200, LinkWizardRoutes::MakeAdtProSettings (MakeSerialChecklist(), fields).baud);
    }


    TEST_METHOD (AdtProPage_SerialWithTwoComPortsAndAny_AsksForAPortAndDoesNotOffer)
    {
        FakeLinkWizardHost      host;
        TestWizard              wizard (host, MakeAdtProSerialChecklist());
        LinkWizardAdtProPage  * page = nullptr;

        host.comPorts = { L"COM3", L"COM4" };
        wizard.Build();
        GoToRoute (wizard);
        wizard.SetRoute (LinkWizardRoute::AdtPro);
        wizard.GoNext();
        Assert::AreEqual ((int) Page::AdtPro, wizard.GetActiveIndex());

        page = wizard.GetPageAs<LinkWizardAdtProPage> (Page::AdtPro);
        Assert::IsTrue   (page->GetStatusState() == DxuiProgressBar::State::Failed);
        Assert::AreEqual (LinkWizardAdtProPage::kpszChoosePort, page->GetStatusText().c_str());
        Assert::AreEqual ((size_t) 0, host.offered.size(), L"the disk is not offered");
        Assert::IsFalse  (wizard.IsNextEnabled());
    }


    TEST_METHOD (AdtProPage_SerialWithOneComPortAndAny_OffersOnThatPort)
    {
        FakeLinkWizardHost  host;
        TestWizard          wizard (host, MakeAdtProSerialChecklist());

        wizard.Build();
        GoToRoute (wizard);
        wizard.SetRoute (LinkWizardRoute::AdtPro);
        wizard.GoNext();
        Assert::AreEqual ((int) Page::AdtPro, wizard.GetActiveIndex());
        Assert::AreEqual ((size_t) 1, host.offered.size());
        Assert::AreEqual ("COM3", host.links.back()->port.c_str());
    }


    TEST_METHOD (ConnectionPage_WifiModemShowsTheSpeed)
    {
        FakeLinkWizardHost  host;
        TestWizard          wizard (host, MakeWifiChecklist());

        Assert::IsTrue (GoToConnection (wizard)->IsSpeedShown());
    }


    TEST_METHOD (ConnectionPage_Port2LineOnTheIIcOnly)
    {
        FakeLinkWizardHost  host;
        TestWizard          wizardIIe (host, MakeWifiChecklist());
        TestWizard          wizardIIc (host, MakeIIc (MakeWifiChecklist()));

        Assert::IsTrue  (GoToConnection (wizardIIc)->IsPort2Shown());
        Assert::IsFalse (GoToConnection (wizardIIe)->IsPort2Shown());
    }


    TEST_METHOD (ConnectionPage_JumperLineOnASuperSerialCardOnly)
    {
        FakeLinkWizardHost  host;
        TestWizard          wizardIIe (host, MakeSerialChecklist());
        TestWizard          wizardIIc (host, MakeIIc (MakeSerialChecklist()));

        Assert::IsTrue  (GoToConnection (wizardIIe)->IsJumperShown());
        Assert::IsFalse (GoToConnection (wizardIIc)->IsJumperShown());
    }


    static constexpr const wchar_t *  kpszCardAddress = L"192.168.1.50:6502";

    static LinkWizardChecklist  MakeUthernet2Checklist()
    {
        LinkWizardChecklist  checklist;

        checklist.model         = AppleModel::AppleIIe;
        checklist.hasUthernet2  = true;
        checklist.hasAdtProDisk = true;
        checklist.hasBlank525   = true;
        return checklist;
    }

    //  The same Apple with an original Uthernet or a LANceGS instead.
    static LinkWizardChecklist  MakeUthernetChecklist()
    {
        LinkWizardChecklist  checklist = MakeUthernet2Checklist();

        checklist.hasUthernet2 = false;
        checklist.hasUthernet  = true;
        return checklist;
    }

    //  An arrow key on the focused radio group.
    static void  PressArrow (DxuiRadioGroup & choice, WPARAM vk)
    {
        choice.SetFocused (true);
        Assert::IsTrue (choice.OnKey (vk));
        choice.SetFocused (false);
    }

    //  Replaces the address box's text by typing.
    static void  TypeAddress (DxuiTextInput & box, const std::wstring & text)
    {
        box.SetText    (L"");
        box.SetFocused (true);

        for (wchar_t ch : text)
        {
            Assert::IsTrue (box.OnChar (ch));
        }

        box.SetFocused (false);
    }


    TEST_METHOD (ConnectionPage_Uthernet2_StartsOnDhcpWithNextEnabled)
    {
        FakeLinkWizardHost          host;
        TestWizard                  wizard (host, MakeUthernet2Checklist());
        LinkWizardConnectionPage  * page   = GoToConnection (wizard);
        DxuiRadioGroup            & choice = page->GetAddressChoice();

        Assert::IsTrue   (choice.IsVisible());
        Assert::AreEqual ((size_t) 2, choice.GetOptions().size());
        Assert::AreEqual (LinkWizardConnectionPage::kpszUseDhcp,  choice.GetOptions()[0].label.c_str());
        Assert::AreEqual (LinkWizardConnectionPage::kpszUseTyped, choice.GetOptions()[1].label.c_str());
        Assert::AreEqual (0, choice.GetSelected());
        Assert::IsTrue   (page->GetAddressBox().IsVisible());
        Assert::IsFalse  (page->GetAddressBox().IsEnabled());
        Assert::IsTrue   (wizard.IsNextEnabled());
    }


    TEST_METHOD (ConnectionPage_Uthernet2_ATypedAddressMustBeValid)
    {
        FakeLinkWizardHost          host;
        TestWizard                  wizard (host, MakeUthernet2Checklist());
        LinkWizardConnectionPage  * page = GoToConnection (wizard);
        DxuiTextInput             & box  = page->GetAddressBox();

        PressArrow (page->GetAddressChoice(), VK_DOWN);
        Assert::IsTrue  (box.IsEnabled());
        Assert::IsFalse (wizard.IsNextEnabled(), L"an empty address");

        TypeAddress (box, L"192.168.1");
        Assert::IsFalse (wizard.IsNextEnabled(), L"part of an address");

        TypeAddress (box, L"192.168.1.50");
        Assert::IsTrue   (wizard.IsNextEnabled(), L"an address with no port");
        Assert::AreEqual ("192.168.1.50:6502", wizard.MakeSettings().address.c_str());

        TypeAddress (page->GetPortBox(), L"70000");
        Assert::IsFalse (wizard.IsNextEnabled(), L"a bad port");
        Assert::IsTrue  (page->IsAddressErrorShown());

        TypeAddress (page->GetPortBox(), L"6600");
        Assert::IsTrue   (wizard.IsNextEnabled());
        Assert::AreEqual ("192.168.1.50:6600", wizard.MakeSettings().address.c_str());
    }


    TEST_METHOD (ConnectionPage_PartialAddress_HasNoErrorUntilFocusLeaves)
    {
        FakeLinkWizardHost          host;
        TestWizard                  wizard (host, MakeUthernet2Checklist());
        LinkWizardConnectionPage  * page = GoToConnection (wizard);
        DxuiTextInput             & box  = page->GetAddressBox();
        DxuiFocusManager            focus;

        PressArrow (page->GetAddressChoice(), VK_DOWN);
        focus.Attach     (page);
        focus.SetFocused (&box);

        TypeAddress (box, L"192.1");
        Assert::IsFalse (page->IsAddressErrorShown(), L"partly typed");
        Assert::IsFalse (wizard.IsNextEnabled());

        focus.SetFocused (&page->GetAddressChoice());
        Assert::IsTrue  (page->IsAddressErrorShown(), L"partly typed, and focus left");
        Assert::IsFalse (wizard.IsNextEnabled());

        focus.SetFocused (&box);
        Assert::IsFalse (page->IsAddressErrorShown(), L"back in the box");

        TypeAddress (box, L"192.168.1.50");
        Assert::IsFalse (page->IsAddressErrorShown());
        Assert::IsTrue  (wizard.IsNextEnabled());

        focus.SetFocused (nullptr);
        Assert::IsFalse (page->IsAddressErrorShown());
    }


    TEST_METHOD (ConnectionPage_Uthernet2_DhcpIgnoresTheTextInTheBox)
    {
        FakeLinkWizardHost          host;
        TestWizard                  wizard (host, MakeUthernet2Checklist());
        LinkWizardConnectionPage  * page = GoToConnection (wizard);
        DxuiTextInput             & box  = page->GetAddressBox();

        PressArrow  (page->GetAddressChoice(), VK_DOWN);
        TypeAddress (box, L"192.1");
        Assert::IsFalse (wizard.IsNextEnabled());

        PressArrow (page->GetAddressChoice(), VK_UP);
        Assert::IsTrue   (wizard.IsNextEnabled());
        Assert::IsFalse  (box.IsEnabled());
        Assert::AreEqual (L"192.1..", box.GetText().c_str());
        Assert::IsTrue   (wizard.MakeSettings().address.empty());
    }


    TEST_METHOD (ConnectionPage_Uthernet2_BackRestoresTheChoice)
    {
        FakeLinkWizardHost          host;
        TestWizard                  wizard (host, MakeUthernet2Checklist());
        LinkWizardConnectionPage  * page = GoToConnection (wizard);

        PressArrow  (page->GetAddressChoice(), VK_DOWN);
        page->GetAddressBox().PasteText (kpszCardAddress);
        Assert::AreEqual (L"6502", page->GetPortBox().GetText().c_str(), L"the port of the pasted address");
        wizard.GoBack();
        wizard.GoNext();
        Assert::AreEqual (1, page->GetAddressChoice().GetSelected());
        Assert::AreEqual (L"192.168.1.50", page->GetAddressBox().GetText().c_str());
        Assert::AreEqual (L"6502", page->GetPortBox().GetText().c_str());

        PressArrow (page->GetAddressChoice(), VK_UP);
        wizard.GoBack();
        wizard.GoNext();
        Assert::AreEqual (0, page->GetAddressChoice().GetSelected(), L"DHCP, with an address in the box");
        Assert::AreEqual (L"192.168.1.50", page->GetAddressBox().GetText().c_str());
        Assert::AreEqual (L"6502", page->GetPortBox().GetText().c_str());
    }


    TEST_METHOD (ConnectionPage_Uthernet2_WithAnAddress_StartsOnTheAddress)
    {
        FakeLinkWizardHost          host;
        TestWizard                  wizard (host, MakeUthernet2Checklist());
        LinkWizardConnectionPage  * page = nullptr;

        wizard.GetFields().address = kpszCardAddress;
        page = GoToConnection (wizard);

        Assert::AreEqual (1, page->GetAddressChoice().GetSelected());
        Assert::IsTrue   (page->GetAddressBox().IsEnabled());
        Assert::IsTrue   (wizard.IsNextEnabled());
    }


    //  Tab stops at the radio group, and at the address and port boxes only
    //  when they are enabled.
    static void  CheckAddressTabOrder (const LinkWizardChecklist & checklist)
    {
        constexpr RECT              kPageRect = { 0, 0, 500, 400 };
        FakeLinkWizardHost          host;
        TestWizard                  wizard (host, checklist);
        LinkWizardConnectionPage  * page   = GoToConnection (wizard);
        DxuiRadioGroup            & choice = page->GetAddressChoice();
        DxuiTextInput             & box    = page->GetAddressBox();
        DxuiDpiScaler               scaler;
        DxuiFocusManager            focus;

        page->Layout (kPageRect, scaler);
        focus.Attach (page);
        Assert::AreEqual ((size_t) 1, focus.GetTabOrderCount());
        Assert::IsTrue   (focus.GetTabOrderAt (0) == &choice);

        PressArrow (choice, VK_DOWN);
        focus.Rebuild();
        Assert::AreEqual ((size_t) 3, focus.GetTabOrderCount());
        Assert::IsTrue   (focus.GetTabOrderAt (0) == &choice);
        Assert::IsTrue   (focus.GetTabOrderAt (1) == &box);
        Assert::IsTrue   (focus.GetTabOrderAt (2) == &page->GetPortBox());

        Assert::AreEqual (choice.GetOptions()[1].rect.top,   box.GetBounds().top, L"the box is on the second option's row");
        Assert::AreEqual (choice.GetOptions()[1].rect.right, box.GetBounds().left);
    }


    TEST_METHOD (ConnectionPage_Uthernet2_TabSkipsTheDisabledAddressBox)
    {
        CheckAddressTabOrder (MakeUthernet2Checklist());
    }


    TEST_METHOD (ConnectionPage_Uthernet_TabSkipsTheDisabledAddressBox)
    {
        CheckAddressTabOrder (MakeUthernetChecklist());
    }


    TEST_METHOD (ConnectionPage_Uthernet_StartsOnDhcpWithNextEnabled)
    {
        FakeLinkWizardHost          host;
        TestWizard                  wizard (host, MakeUthernetChecklist());
        LinkWizardConnectionPage  * page     = GoToConnection (wizard);
        CassoLinkSettings           settings = wizard.MakeSettings();

        Assert::IsTrue   (page->GetAddressChoice().IsVisible());
        Assert::AreEqual (0, page->GetAddressChoice().GetSelected());
        Assert::IsTrue   (page->GetAddressBox().IsVisible());
        Assert::IsFalse  (page->GetAddressBox().IsEnabled());
        Assert::IsTrue   (wizard.IsNextEnabled());
        Assert::IsTrue   (settings.transport == LinkTransport::Udp);
        Assert::IsTrue   (settings.IsSearch());
    }


    TEST_METHOD (ConnectionPage_Uthernet_ATypedAddressMustBeValid)
    {
        FakeLinkWizardHost          host;
        TestWizard                  wizard (host, MakeUthernetChecklist());
        LinkWizardConnectionPage  * page = GoToConnection (wizard);
        DxuiTextInput             & box  = page->GetAddressBox();

        PressArrow (page->GetAddressChoice(), VK_DOWN);
        Assert::IsTrue  (box.IsEnabled());
        Assert::IsFalse (wizard.IsNextEnabled(), L"an empty address");

        TypeAddress (box, L"192.168.1");
        Assert::IsFalse (wizard.IsNextEnabled(), L"part of an address");

        TypeAddress (box, L"192.168.1.50");
        Assert::IsTrue   (wizard.IsNextEnabled(), L"an address with no port");
        Assert::AreEqual ("192.168.1.50:6502", wizard.MakeSettings().address.c_str());

        TypeAddress (page->GetPortBox(), L"70000");
        Assert::IsFalse (wizard.IsNextEnabled(), L"a bad port");
        Assert::IsTrue  (page->IsAddressErrorShown());

        TypeAddress (page->GetPortBox(), L"6600");
        Assert::IsTrue   (wizard.IsNextEnabled());
        Assert::AreEqual ("192.168.1.50:6600", wizard.MakeSettings().address.c_str());

        PressArrow (page->GetAddressChoice(), VK_UP);
        Assert::IsTrue (wizard.IsNextEnabled());
        Assert::IsTrue (wizard.MakeSettings().address.empty(), L"DHCP, with an address in the box");
    }


    TEST_METHOD (ConnectionPage_Serial_HasNoAddressOrChoice)
    {
        FakeLinkWizardHost          host;
        TestWizard                  wizard (host, MakeSerialChecklist());
        LinkWizardConnectionPage  * page = GoToConnection (wizard);

        Assert::IsFalse (page->GetAddressChoice().IsVisible());
        Assert::IsFalse (page->GetAddressBox().IsVisible());
        Assert::IsTrue  (wizard.IsNextEnabled());
    }


    TEST_METHOD (Cancel_SavesNoConnectionAndClearsTheLink)
    {
        FakeLinkWizardHost  host;
        TestWizard          wizard (host, MakeSerialChecklist());

        wizard.Build();
        GoToRoute (wizard);
        wizard.GoNext();

        wizard.Cancel();

        Assert::IsTrue   (host.added.empty(), L"Cancel adds no connection");
        Assert::IsTrue   (host.IsLinkCleared());
        Assert::IsTrue   (wizard.GetLinkName().empty());
    }


    TEST_METHOD (Finish_SavesTheConnectionOnce)
    {
        FakeLinkWizardHost  host;
        TestWizard          wizard (host, MakeSerialChecklist());

        host.replying = true;
        host.drives.push_back (LinkTreeEntry::Drive());
        host.write.state = LinkWriteProgress::State::Done;

        wizard.Build();
        GoToRoute (wizard);
        wizard.GoNext();
        wizard.GetPageAs<LinkWizardSetupPage> (Page::Setup)->Send();
        wizard.Poll (0);
        wizard.GoNext();
        wizard.GetPageAs<LinkWizardWritePage> (Page::Write)->Write();
        wizard.Poll (0);
        wizard.GoNext();

        //  The Apple replies from the typed program until it restarts.
        wizard.Poll (0);
        Assert::IsFalse (wizard.IsNextEnabled(), L"Next is disabled until the Apple restarts");
        host.replying = false;
        wizard.Poll (1);
        host.replying = true;
        wizard.Poll (2);
        wizard.GoNext();
        Assert::AreEqual ((size_t) 1, host.added.size(), L"saved when the last page opens");

        wizard.GoNext();

        Assert::AreEqual ((size_t) 1, host.added.size());
        Assert::IsTrue   (host.added[0].transport == LinkTransport::Serial);
        Assert::IsTrue   (host.IsLinkCleared());
    }


    TEST_METHOD (SaveRoute_PagesInOrderAnd800KForTheIIcPlus)
    {
        FakeLinkWizardHost     host;
        LinkWizardChecklist    checklist;
        TestWizard           * wizard = nullptr;

        checklist.model             = AppleModel::AppleIIcPlus;
        checklist.hasNullModemCable = true;
        checklist.hasFloppyEmulator = true;

        wizard = new TestWizard (host, checklist);
        wizard->Build();
        GoToRoute (*wizard);

        Assert::IsTrue ((int) LinkWizardRoute::SaveToDevice == (int) wizard->GetRoute());

        wizard->GoNext();
        Assert::AreEqual ((int) Page::Save, wizard->GetActiveIndex());
        Assert::IsFalse  (wizard->IsNextEnabled(), L"Next is disabled until the image is saved");

        wizard->GetPageAs<LinkWizardSavePage> (Page::Save)->Save();
        Assert::AreEqual (1, host.saves);
        Assert::IsTrue   (host.savedSize == LinkDiskChoices::Size::Disk35);
        Assert::IsTrue   (wizard->IsNextEnabled());

        wizard->GoNext();
        Assert::AreEqual ((int) Page::Boot, wizard->GetActiveIndex());

        host.replying = true;
        wizard->Poll (0);
        wizard->GoNext();
        Assert::AreEqual ((int) Page::Finish, wizard->GetActiveIndex());

        delete wizard;
    }


    TEST_METHOD (SaveRoute_StorageCardOnAnAppleIIe_Saves800K)
    {
        FakeLinkWizardHost     host;
        LinkWizardChecklist    checklist;
        TestWizard           * wizard = nullptr;

        checklist.model              = AppleModel::AppleIIe;
        checklist.hasSuperSerialCard = true;
        checklist.hasNullModemCable  = true;
        checklist.hasStorageCard     = true;

        wizard = new TestWizard (host, checklist);
        wizard->Build();
        GoToRoute (*wizard);

        Assert::IsTrue ((int) LinkWizardRoute::SaveToDevice == (int) wizard->GetRoute());

        wizard->GoNext();
        wizard->GetPageAs<LinkWizardSavePage> (Page::Save)->Save();
        Assert::IsTrue (host.savedSize == LinkDiskChoices::Size::Disk35);

        delete wizard;
    }


    TEST_METHOD (AdtProRoute_OffersTheDiskThenSwitchesToTheUthernet2)
    {
        FakeLinkWizardHost      host;
        LinkWizardChecklist     checklist;
        TestWizard            * wizard = nullptr;

        checklist.model         = AppleModel::AppleIIe;
        checklist.hasUthernet2  = true;
        checklist.hasAdtProDisk = true;
        checklist.hasBlank525   = true;

        wizard = new TestWizard (host, checklist);
        wizard->Build();
        GoToRoute (*wizard);

        Assert::IsTrue ((int) LinkWizardRoute::AdtPro == (int) wizard->GetRoute());

        wizard->GoNext();
        Assert::AreEqual ((int) Page::AdtPro, wizard->GetActiveIndex());
        Assert::IsTrue   (host.links.back()->transport == LinkTransport::AdtProUdp, L"ADTPro's Ethernet client uses an ADTPro server over Ethernet");
        Assert::AreEqual ((size_t) 1, host.offered.size());
        Assert::AreEqual ("CASSOLINK.DSK", host.offered[0].c_str());
        Assert::IsFalse  (wizard->IsNextEnabled());

        host.offer.totalBlocks = 280;
        host.offer.blocksSent  = 140;
        wizard->Poll (0);
        Assert::IsFalse (wizard->IsNextEnabled(), L"Next is disabled until the last block is sent");

        host.offer.blocksSent = 280;
        wizard->Poll (0);
        Assert::IsFalse (wizard->IsNextEnabled(), L"Next is disabled until ADTPro acknowledges the last block");

        host.offer.isDone = true;
        wizard->Poll (0);
        Assert::IsTrue (wizard->IsNextEnabled());

        wizard->GoNext();
        Assert::AreEqual ((int) Page::Boot, wizard->GetActiveIndex());
        Assert::IsTrue   (host.links.back()->transport == LinkTransport::Uthernet, L"the boot page uses the Uthernet II");
        Assert::IsTrue   (host.withdrawals > 0, L"the offer is withdrawn");

        delete wizard;
    }


    TEST_METHOD (RouteRadio_ListsEveryAllowedRouteAndSelectingOneSwitchesTheSteps)
    {
        FakeLinkWizardHost     host;
        LinkWizardChecklist    checklist = MakeSerialChecklist();
        TestWizard           * wizard    = nullptr;
        LinkWizardRoutePage  * page      = nullptr;
        DxuiRadioGroup       * radio     = nullptr;
        std::wstring           before;

        checklist.hasFloppyEmulator = true;

        wizard = new TestWizard (host, checklist);
        wizard->Build();
        GoToRoute (*wizard);

        page  = wizard->GetPageAs<LinkWizardRoutePage> (Page::Route);
        radio = &page->GetRouteRadio();
        Assert::IsTrue   ((int) LinkWizardRoute::SaveToDevice == (int) wizard->GetRoute());
        Assert::AreEqual (L"Save the disk image", wizard->GetSteps()[CassoLinkWizard::kRouteStepCount].c_str());
        Assert::AreEqual ((size_t) 2, page->GetAllowedRoutes().size(), L"every route the checklist allows");
        Assert::AreEqual ((size_t) 2, radio->GetOptions().size());
        Assert::IsTrue   ((int) LinkWizardRoute::SaveToDevice == (int) page->GetAllowedRoutes()[0]);
        Assert::IsTrue   ((int) LinkWizardRoute::Bootstrap == (int) page->GetAllowedRoutes()[1]);
        Assert::AreEqual (0, radio->GetSelected(), L"the current route is selected");
        Assert::AreEqual (Named (LinkWizardRoutePage::GetRouteText (LinkWizardRoute::Bootstrap).choice).c_str(), radio->GetOptions()[1].label.c_str());

        before = page->GetStepText()[0];

        radio->SetFocused (true);
        Assert::IsTrue (radio->OnKey ((WPARAM) VK_DOWN));

        Assert::AreEqual (1, radio->GetSelected());
        Assert::IsTrue   ((int) LinkWizardRoute::Bootstrap == (int) wizard->GetRoute());
        Assert::AreNotEqual (before.c_str(), page->GetStepText()[0].c_str(), L"the steps below the list change");
        Assert::AreEqual (Named (LinkWizardRoutePage::GetRouteText (LinkWizardRoute::Bootstrap).steps[0]).c_str(), page->GetStepText()[0].c_str());
        Assert::AreEqual (L"Start CassoLink", wizard->GetSteps()[CassoLinkWizard::kRouteStepCount].c_str());

        wizard->GoNext();
        Assert::AreEqual ((int) Page::Setup, wizard->GetActiveIndex());

        delete wizard;
    }


    TEST_METHOD (NoRoute_ListsWhatIsMissingAndDisablesNext)
    {
        FakeLinkWizardHost     host;
        LinkWizardChecklist    checklist;
        TestWizard           * wizard = nullptr;
        LinkWizardRoutePage  * page   = nullptr;

        checklist.model        = AppleModel::AppleIIe;
        checklist.hasUthernet2 = true;

        wizard = new TestWizard (host, checklist);
        wizard->Build();
        GoToRoute (*wizard);

        page = wizard->GetPageAs<LinkWizardRoutePage> (Page::Route);
        Assert::IsFalse (wizard->HasRoute());
        Assert::IsFalse (wizard->IsNextEnabled());
        Assert::IsFalse (page->GetMissingText().empty());
        Assert::AreEqual ((size_t) CassoLinkWizard::kRouteStepCount, wizard->GetSteps().size(), L"The steps end at How to connect");

        wizard->GoNext();
        Assert::AreEqual ((int) Page::Route, wizard->GetActiveIndex(), L"Next does nothing");

        delete wizard;
    }


    TEST_METHOD (AdtProCommsDevice_MatchesTheModelsSerialPort)
    {
        LinkWizardChecklist  checklist;

        checklist.model = AppleModel::AppleIIc;
        Assert::AreEqual (LinkWizardAdtProPage::kpszIIcPort2, LinkWizardAdtProPage::GetCommsDevice (checklist).c_str());

        checklist.model = AppleModel::AppleIIcPlus;
        Assert::AreEqual (LinkWizardAdtProPage::kpszIIcPort2, LinkWizardAdtProPage::GetCommsDevice (checklist).c_str());

        checklist.iicPort = 1;
        Assert::AreEqual (LinkWizardAdtProPage::kpszIIcPort1, LinkWizardAdtProPage::GetCommsDevice (checklist).c_str());

        checklist.model = AppleModel::AppleIIc;
        Assert::AreEqual (LinkWizardAdtProPage::kpszIIcPort1, LinkWizardAdtProPage::GetCommsDevice (checklist).c_str());

        checklist.iicPort = 2;
        Assert::AreEqual (LinkWizardAdtProPage::kpszIIcPort2, LinkWizardAdtProPage::GetCommsDevice (checklist).c_str());

        checklist.model = AppleModel::AppleIIgs;
        Assert::AreEqual (LinkWizardAdtProPage::kpszIIgs, LinkWizardAdtProPage::GetCommsDevice (checklist).c_str());

        checklist.model   = AppleModel::AppleIIe;
        checklist.sscSlot = 4;
        Assert::AreEqual (L"SSC SLOT 4", LinkWizardAdtProPage::GetCommsDevice (checklist).c_str());
    }


    TEST_METHOD (AdtProStartupKey_MatchesTheMedium)
    {
        Assert::AreEqual (L"S", LinkWizardAdtProPage::GetStartupKey (LinkWizardMedium::SerialCable).c_str());
        Assert::AreEqual (L"A", LinkWizardAdtProPage::GetStartupKey (LinkWizardMedium::AudioCable).c_str());
        Assert::AreEqual (L"E", LinkWizardAdtProPage::GetStartupKey (LinkWizardMedium::Uthernet2).c_str());
        Assert::AreEqual (L"E", LinkWizardAdtProPage::GetStartupKey (LinkWizardMedium::Uthernet).c_str());
        Assert::IsTrue   (LinkWizardAdtProPage::GetStartupKey (LinkWizardMedium::None).empty());
    }


    TEST_METHOD (AdtProStartupMenu_IsHiddenOnTheApple3)
    {
        LinkWizardChecklist  checklist;

        checklist.model = AppleModel::AppleIIe;
        Assert::IsTrue (LinkWizardAdtProPage::HasStartupMenu (checklist));

        checklist.model = AppleModel::Apple3;
        Assert::IsFalse (LinkWizardAdtProPage::HasStartupMenu (checklist));
    }


    static void  AssertSteps (const std::vector<std::wstring> & expected, const std::vector<std::wstring> & actual, bool isOnPage = false)
    {
        Assert::AreEqual (expected.size(), actual.size(), L"step count");

        for (size_t i = 0; i < expected.size(); i++)
        {
            Assert::AreEqual ((isOnPage ? Named (expected[i]) : expected[i]).c_str(), actual[i].c_str());
        }
    }


    TEST_METHOD (AdtProSteps_EthernetSetsTheSlotAndAddressOneActionPerStep)
    {
        LinkWizardChecklist        checklist;
        std::vector<std::wstring>  addresses = { L"192.168.1.20", L"10.0.0.5" };
        std::vector<std::wstring>  none;

        checklist.model         = AppleModel::AppleIIe;
        checklist.uthernet2Slot = 5;
        checklist.uthernetSlot  = 4;

        AssertSteps ({ L"1. Boot your ADTPro disk on the computer.",
                       L"2. At ADTPro's startup menu, press E.",
                       L"3. Press G to choose Configure.",
                       L"4. Use the right arrow to set ETHERNET SLOT to 5.",
                       L"5. Press the down arrow until you get to the line after CONFIGURE DHCP, and type 192.168.1.20 for SERVER IP ADDR.",
                       L"6. Press the down arrow.",
                       L"7. Press Return to go back to ADTPro's menu.",
                       L"8. Press R to choose Receive.",
                       L"9. Type CASSOLINK.DSK, and press Return.",
                       L"10. ADTPro lists your drives. Select the drive with your blank disk, and press Return." },
                     LinkWizardAdtProPage::GetSteps (checklist, LinkWizardMedium::Uthernet2, 9600, addresses, LinkWizardAdtProPage::kpszFile140));

        Assert::AreEqual (L"4. Use the right arrow to set ETHERNET SLOT to 4.",
                          LinkWizardAdtProPage::GetSteps (checklist, LinkWizardMedium::Uthernet, 9600, addresses, LinkWizardAdtProPage::kpszFile140)[3].c_str());
        Assert::AreEqual (L"5. Press the down arrow until you get to the line after CONFIGURE DHCP, and type your PC's address for SERVER IP ADDR.",
                          LinkWizardAdtProPage::GetSteps (checklist, LinkWizardMedium::Uthernet2, 9600, none, LinkWizardAdtProPage::kpszFile140)[4].c_str());
        Assert::IsTrue (LinkWizardAdtProPage::GetSteps (checklist, LinkWizardMedium::Uthernet2, 9600, none, LinkWizardAdtProPage::kpszFile140).size() <= LinkWizardAdtProPage::kMaxSteps);
    }


    TEST_METHOD (AdtProSteps_SerialSetsTheDeviceAndBaudRateOneActionPerStep)
    {
        LinkWizardChecklist        checklist;
        std::vector<std::wstring>  addresses = { L"192.168.1.20" };

        checklist.model   = AppleModel::AppleIIe;
        checklist.sscSlot = 4;

        AssertSteps ({ L"1. Boot your ADTPro disk on the computer.",
                       L"2. At ADTPro's startup menu, press S.",
                       L"3. Press G to choose Configure.",
                       L"4. Use the arrow keys to set COMMS DEVICE to SSC SLOT 4.",
                       L"5. Set BAUD RATE to 115200.",
                       L"6. Press Return to go back to ADTPro's menu.",
                       L"7. Press R to choose Receive.",
                       L"8. Type CASSOLINK.PO, and press Return.",
                       L"9. ADTPro lists your drives. Select the drive with your blank disk, and press Return." },
                     LinkWizardAdtProPage::GetSteps (checklist, LinkWizardMedium::SerialCable, 115200, addresses, LinkWizardAdtProPage::kpszFile800));

        checklist.model = AppleModel::Apple3;

        AssertSteps ({ L"1. Boot your ADTPro disk on the computer.",
                       L"2. Press G to choose Configure.",
                       L"3. Use the arrow keys to set COMMS DEVICE to /// SERIAL.",
                       L"4. Set BAUD RATE to 115200.",
                       L"5. Press Return to go back to ADTPro's menu.",
                       L"6. Press R to choose Receive.",
                       L"7. Type CASSOLINK.DSK, and press Return.",
                       L"8. ADTPro lists your drives. Select the drive with your blank disk, and press Return." },
                     LinkWizardAdtProPage::GetSteps (checklist, LinkWizardMedium::SerialCable, 115200, addresses, LinkWizardAdtProPage::kpszFile140));
    }


    TEST_METHOD (AdtProSteps_AudioHasNoConfigure)
    {
        LinkWizardChecklist  checklist;

        checklist.model = AppleModel::AppleIIe;

        AssertSteps ({ L"1. Boot your ADTPro disk on the computer.",
                       L"2. At ADTPro's startup menu, press A.",
                       L"3. Press R to choose Receive.",
                       L"4. Type CASSOLINK.DSK, and press Return.",
                       L"5. ADTPro lists your drives. Select the drive with your blank disk, and press Return." },
                     LinkWizardAdtProPage::GetSteps (checklist, LinkWizardMedium::AudioCable, 115200, {}, LinkWizardAdtProPage::kpszFile140));
    }


    //  The ADTPro page on a serial cable, opened from the route page.
    static LinkWizardAdtProPage *  GoToAdtPro (TestWizard & wizard)
    {
        wizard.Build();
        GoToRoute (wizard);
        wizard.SetRoute (LinkWizardRoute::AdtPro);
        wizard.GoNext();
        Assert::AreEqual ((int) Page::AdtPro, wizard.GetActiveIndex());

        return wizard.GetPageAs<LinkWizardAdtProPage> (Page::AdtPro);
    }


    TEST_METHOD (AdtProPage_ListsEachStepOnItsOwnLine)
    {
        FakeLinkWizardHost      host;
        TestWizard              wizard (host, MakeAdtProSerialChecklist());
        LinkWizardAdtProPage  * page = GoToAdtPro (wizard);

        AssertSteps (LinkWizardAdtProPage::GetSteps (wizard.GetChecklist(), LinkWizardMedium::SerialCable, wizard.MakeAdtProSettings().baud, host.GetPcAddresses(), page->GetFileName()),
                     page->GetStepText(), true);
    }


    TEST_METHOD (AdtProPage_ObservedLine_FollowsWhatArrivesFromTheApple)
    {
        FakeLinkWizardHost      host;
        TestWizard              wizard (host, MakeAdtProSerialChecklist());
        LinkWizardAdtProPage  * page = GoToAdtPro (wizard);

        Assert::AreEqual (Named (LinkWizardAdtProPage::kpszNothingYet).c_str(), page->GetObservedText().c_str());

        host.offer.bytesReceived = 40;
        wizard.Poll (0);
        Assert::AreEqual (Named (LinkWizardAdtProPage::kpszNotAdtProSerial).c_str(), page->GetObservedText().c_str());

        host.offer.requestsReceived = 1;
        wizard.Poll (0);
        Assert::AreEqual (L"ADTPro asked for CASSOLINK.DSK.", page->GetObservedText().c_str());
    }


    TEST_METHOD (AdtProPage_ObservedLine_ShowsTheOpenFailure)
    {
        FakeLinkWizardHost      host;
        TestWizard              wizard (host, MakeAdtProSerialChecklist());
        LinkWizardAdtProPage  * page = GoToAdtPro (wizard);

        host.offer.bytesReceived = 40;
        host.offer.openFailure   = "COM3 is in use by another program.";
        wizard.Poll (0);
        Assert::AreEqual (L"COM3 is in use by another program.", page->GetObservedText().c_str());
    }


    TEST_METHOD (AdtProPage_ObservedLine_HiddenWithNoPort)
    {
        FakeLinkWizardHost      host;
        TestWizard              wizard (host, MakeAdtProSerialChecklist());
        LinkWizardAdtProPage  * page = nullptr;

        host.comPorts = { L"COM3", L"COM4" };
        page          = GoToAdtPro (wizard);
        Assert::IsTrue (page->GetObservedText().empty());
    }


    //  A //c on `port` with a serial cable and ADTPro's disk.
    static LinkWizardChecklist  MakeAdtProIIc (int port)
    {
        LinkWizardChecklist  checklist = MakeIIc (MakeAdtProSerialChecklist());

        checklist.iicPort = port;
        return checklist;
    }


    TEST_METHOD (RoutePage_Apple2cPort1_DefaultsToTheSetupAndShowsTheAdtProNote)
    {
        FakeLinkWizardHost     host;
        TestWizard             wizard (host, MakeAdtProIIc (LinkWizardChecklist::kMinIIcPort));
        LinkWizardRoutePage  * page  = nullptr;
        DxuiRadioGroup       * radio = nullptr;

        wizard.Build();
        GoToRoute (wizard);

        page  = wizard.GetPageAs<LinkWizardRoutePage> (Page::Route);
        radio = &page->GetRouteRadio();
        Assert::IsTrue   ((int) LinkWizardRoute::Bootstrap == (int) wizard.GetRoute(), L"the setup is the default");
        Assert::AreEqual (LinkWizardRoutePage::kpszAdtProPort1, page->GetAdtProPortText().c_str());

        radio->SetFocused (true);
        Assert::IsTrue (radio->OnKey ((WPARAM) VK_DOWN));
        Assert::IsTrue   ((int) LinkWizardRoute::AdtPro == (int) wizard.GetRoute());
        Assert::AreEqual (LinkWizardRoutePage::kpszAdtProPort1, page->GetAdtProPortText().c_str(), L"visible with ADTPro selected");
    }


    TEST_METHOD (RoutePage_Apple2cPort2_HidesTheAdtProNote)
    {
        FakeLinkWizardHost     host;
        TestWizard             wizard (host, MakeAdtProIIc (LinkWizardChecklist::kMaxIIcPort));
        LinkWizardRoutePage  * page = nullptr;

        wizard.Build();
        GoToRoute (wizard);

        page = wizard.GetPageAs<LinkWizardRoutePage> (Page::Route);
        Assert::IsTrue ((int) LinkWizardRoute::AdtPro == (int) wizard.GetRoute());
        Assert::IsTrue (page->GetAdtProPortText().empty());
    }


    TEST_METHOD (RoutePage_Apple2cPort1WithoutAdtPro_HidesTheAdtProNote)
    {
        FakeLinkWizardHost     host;
        LinkWizardChecklist    checklist = MakeAdtProIIc (LinkWizardChecklist::kMinIIcPort);
        TestWizard           * wizard    = nullptr;
        LinkWizardRoutePage  * page      = nullptr;

        checklist.hasAdtProDisk = false;

        wizard = new TestWizard (host, checklist);
        wizard->Build();
        GoToRoute (*wizard);

        page = wizard->GetPageAs<LinkWizardRoutePage> (Page::Route);
        Assert::IsTrue (page->GetAdtProPortText().empty());

        delete wizard;
    }


    TEST_METHOD (GetDsrHint_IsForASerialCableOnAnApple2cWhileNothingArrives)
    {
        LinkWizardChecklist  iic   = MakeAdtProIIc (LinkWizardChecklist::kMinIIcPort);
        LinkWizardChecklist  iie   = MakeAdtProSerialChecklist();
        LinkWizardChecklist  plus  = iic;
        LinkOfferProgress    none;
        LinkOfferProgress    bytes;
        LinkOfferProgress    request;
        LinkOfferProgress    failed;

        plus.model               = AppleModel::AppleIIcPlus;
        bytes.bytesReceived      = 1;
        request.requestsReceived = 1;
        failed.openFailure       = "COM3 is in use by another program.";

        Assert::AreEqual (LinkWizardAdtProPage::kpszDsrHint, LinkWizardAdtProPage::GetDsrHint (iic, LinkWizardMedium::SerialCable, none).c_str());
        Assert::IsTrue (LinkWizardAdtProPage::GetDsrHint (iic,  LinkWizardMedium::SerialCable, bytes).empty(),  L"bytes arrived");
        Assert::IsTrue (LinkWizardAdtProPage::GetDsrHint (iic,  LinkWizardMedium::SerialCable, request).empty(), L"a request arrived");
        Assert::IsTrue (LinkWizardAdtProPage::GetDsrHint (iic,  LinkWizardMedium::SerialCable, failed).empty(), L"the port failed to open");
        Assert::IsTrue (LinkWizardAdtProPage::GetDsrHint (iic,  LinkWizardMedium::AudioCable,  none).empty(),   L"an audio cable");
        Assert::IsTrue (LinkWizardAdtProPage::GetDsrHint (iie,  LinkWizardMedium::SerialCable, none).empty(),   L"the //e");
        Assert::IsTrue (LinkWizardAdtProPage::GetDsrHint (plus, LinkWizardMedium::SerialCable, none).empty(),   L"the //c Plus");
    }


    TEST_METHOD (AdtProPage_DsrHint_IsVisibleOnAnApple2cUntilSomethingArrives)
    {
        FakeLinkWizardHost      host;
        TestWizard              wizard (host, MakeAdtProIIc (LinkWizardChecklist::kMaxIIcPort));
        LinkWizardAdtProPage  * page = GoToAdtPro (wizard);

        Assert::AreEqual (Named (LinkWizardAdtProPage::kpszDsrHint, AppleModel::AppleIIc).c_str(), page->GetDsrHintText().c_str());

        host.offer.bytesReceived = 40;
        wizard.Poll (0);
        Assert::IsTrue (page->GetDsrHintText().empty());
    }


    TEST_METHOD (AdtProPage_DsrHint_HiddenOnAnApple2e)
    {
        FakeLinkWizardHost      host;
        TestWizard              wizard (host, MakeAdtProSerialChecklist());
        LinkWizardAdtProPage  * page = GoToAdtPro (wizard);

        Assert::IsTrue (page->GetDsrHintText().empty());
    }


    TEST_METHOD (AdtProPage_DsrHint_HiddenWithNoPort)
    {
        FakeLinkWizardHost      host;
        TestWizard              wizard (host, MakeAdtProIIc (LinkWizardChecklist::kMaxIIcPort));
        LinkWizardAdtProPage  * page = nullptr;

        host.comPorts = { L"COM3", L"COM4" };
        page          = GoToAdtPro (wizard);
        Assert::IsTrue (page->GetDsrHintText().empty());
    }


    //  The //c port chosen on the checklist page is saved as the user leaves
    //  the page, before Finish, Cancel, or the close box.
    TEST_METHOD (ChecklistPage_Next_SavesTheIIcPort)
    {
        FakeLinkWizardHost  host;
        TestWizard          wizard (host, MakeIIc (MakeSerialChecklist()));

        wizard.Build();
        wizard.GoNext();
        Assert::AreEqual ((int) Page::Checklist, wizard.GetActiveIndex());

        wizard.GetChecklist().iicPort = LinkWizardChecklist::kMinIIcPort;
        wizard.GoNext();

        Assert::AreEqual ((size_t) 1, host.savedChecklists.size(), L"saved as the page is left");
        Assert::AreEqual (LinkWizardChecklist::kMinIIcPort, host.savedChecklists.back().iicPort);
        Assert::IsTrue   (host.savedChecklists.back().model == AppleModel::AppleIIc);
    }


    TEST_METHOD (AdtProObserved_MatchesTheMedium)
    {
        LinkOfferProgress  bytes;
        LinkOfferProgress  none;

        bytes.bytesReceived = 12;

        Assert::AreEqual (LinkWizardAdtProPage::kpszNothingYet,      LinkWizardAdtProPage::DescribeObserved (LinkWizardMedium::SerialCable, none,  L"CASSOLINK.DSK").c_str());
        Assert::AreEqual (LinkWizardAdtProPage::kpszNotAdtProSerial, LinkWizardAdtProPage::DescribeObserved (LinkWizardMedium::SerialCable, bytes, L"CASSOLINK.DSK").c_str());
        Assert::AreEqual (LinkWizardAdtProPage::kpszNotAdtProAudio,  LinkWizardAdtProPage::DescribeObserved (LinkWizardMedium::AudioCable,  bytes, L"CASSOLINK.DSK").c_str());
        Assert::AreEqual (LinkWizardAdtProPage::kpszNothingYet,      LinkWizardAdtProPage::DescribeObserved (LinkWizardMedium::Uthernet2,   bytes, L"CASSOLINK.DSK").c_str());
        Assert::AreEqual (LinkWizardAdtProPage::kpszNothingYet,      LinkWizardAdtProPage::DescribeObserved (LinkWizardMedium::Uthernet,    bytes, L"CASSOLINK.DSK").c_str());
    }


    TEST_METHOD (AdtProIIgsDevice_IsTheModemPort)
    {
        LinkWizardChecklist  checklist;

        checklist.model = AppleModel::AppleIIgs;
        Assert::AreEqual (L"IIGS MODEM (the modem port)", LinkWizardAdtProPage::GetCommsDevice (checklist).c_str());

        checklist.model = AppleModel::Apple3;
        Assert::AreEqual (L"/// SERIAL", LinkWizardAdtProPage::GetCommsDevice (checklist).c_str());
    }


    TEST_METHOD (AdtProTimeoutHint_MatchesTheMedium)
    {
        Assert::AreEqual (LinkWizardAdtProPage::kpszTimeoutSerial,   LinkWizardAdtProPage::GetTimeoutHint (LinkWizardMedium::SerialCable).c_str());
        Assert::AreEqual (LinkWizardAdtProPage::kpszTimeoutEthernet, LinkWizardAdtProPage::GetTimeoutHint (LinkWizardMedium::Uthernet2).c_str());
        Assert::AreEqual (LinkWizardAdtProPage::kpszTimeoutEthernet, LinkWizardAdtProPage::GetTimeoutHint (LinkWizardMedium::Uthernet).c_str());
        Assert::IsTrue   (LinkWizardAdtProPage::GetTimeoutHint (LinkWizardMedium::AudioCable).empty());
    }
};





