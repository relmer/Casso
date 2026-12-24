#include "Pch.h"

#include "EhmTestHelper.h"
#include "EmulatorLink.h"
#include "FakeDiskFileIo.h"
#include "GuestSession.h"
#include "KeystrokeInjector.h"
#include "MachineTime.h"
#include "TestMachine.h"
#include "TextScreenScraper.h"
#include "CassoExplorer/Actions/ActionsLinkDisk.h"
#include "CassoExplorer/Model/CassoLinkShimBuilder.h"
#include "CassoExplorer/Model/LinkBootstrapChoices.h"
#include "CassoExplorer/Model/LinkWizardChecklist.h"
#include "CassoExplorer/Model/LinkWizardRoutes.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/EmulatedCassetteAudio.h"
#include "CassoLink/HayesModem.h"
#include "CassoLink/InMemoryCassoLinkFolder.h"
#include "CassoLink/LinkAudioBootstrap.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/SteppedByteStream.h"
#include "CassoLink/Audio/DualCassetteByteStream.h"
#include "Core/MachineConfig.h"
#include "Core/PathResolver.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Machines/Apple2/Common/SuperSerialCard.h"
#include "Seams/IByteStreamFactory.h"
#include "Seams/InProcessByteStream.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardSetupTests
//
//  The CassoLink wizard's one-time setup under Apple's DOS 3.3 and over an
//  audio cable, and its Wi-Fi modem disks, against emulated Apples, from a
//  checklist checked as a user checks it. The other setups and disks are in
//  CassoLinkWizardSetupMachineTests and CassoLinkWizardDiskMachineTests.
//
//  The PC's settings come from LinkWizardRoutes::MakeSettings, the bootstrap
//  choices from LinkWizardRoutes::MakeBootstrapChoices, and the steps from the
//  call the Setup page makes: LinkBootstrapSteps::Build with the cassette
//  details CassoLinkManager::MakeBootstrapAudio makes. Each step's command
//  is typed into the guest as the step's text instructs, and the step with
//  no command and the text Choose Bootstrap starts the bootstrap.
//
//  A saved disk is built as the Save page's SaveLinkDiskImage builds it,
//  booted in the closest emulated hardware, and the session started with
//  the checklist's settings.
//
//  The machine runs on the session's thread, through the stream the
//  session reads, so nothing depends on the PC's clock. A Wi-Fi modem is
//  emulated by the test on the Apple's serial line: each command byte is
//  echoed, CONNECT is sent after ATDT, and then bytes pass through.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkWizardSetupTests)
{
public:

    static constexpr uint64_t         kClockHz         = 1'020'484;
    static constexpr uint64_t         kKeyCycles       = 100'000;
    static constexpr uint64_t         kStrobeCycles    = 2'000'000;
    static constexpr uint64_t         kResetCycles     = 3 * kClockHz;
    static constexpr uint64_t         kConnectSteps    = 30 * kClockHz / SteppedByteStream::kStepCycles;
    static constexpr DWORD            kBootstrapMs     = 10 * 60 * 1000;
    static constexpr DWORD            kReadyMs         = 4 * 60 * 1000;
    static constexpr int              kDiskSlot        = 6;
    static constexpr int              kModemIicPort    = 2;
    static constexpr int              kOtherIicPort    = 1;
    static constexpr size_t           kLatest          = 32;
    static constexpr const char *     kComPort         = "COM9";
    static constexpr const wchar_t *  kFile140         = L"casso-link.dsk";
    static constexpr Byte             kCtrlA           = 0x01;
    static constexpr Byte             kReturn          = 0x0D;

    //  Communications mode at 9,600 baud, and the second bank as it ships.
    static constexpr const char *  kCommunicationsSw1 = "off off off on on on on";
    static constexpr const char *  kShippedSw2        = "on on off on off off off";



    static std::wstring  Widen (const std::string & text)
    {
        return TextEncoding::NarrowToWide (text);
    }


    //  The text screen's rows on one line, each after a bar, as a failure's
    //  message is listed one line long.
    static std::string  GetScreen (TestMachine & machine)
    {
        std::string  text;



        for (const std::string & row : TextScreenScraper::Scrape40 (machine.GetMemoryBus(), 0x0400))
        {
            text += "|" + row;
        }

        return text;
    }


    //  The latest bytes each way on a line, for a failure's message.
    struct LineLog
    {
        mutable std::mutex  lock;
        std::vector<Byte>   fromApple;
        std::vector<Byte>   toApple;

        void  Add (bool fromTheApple, const Byte * data, size_t count)
        {
            std::lock_guard<std::mutex>  guard (lock);
            std::vector<Byte>          & latest = fromTheApple ? fromApple : toApple;

            latest.insert (latest.end(), data, data + count);

            if (latest.size() > kLatest)
            {
                latest.erase (latest.begin(), latest.end() - (ptrdiff_t) kLatest);
            }
        }

        std::string  Format() const
        {
            std::lock_guard<std::mutex>  guard (lock);
            std::string                  text = "from the Apple:";

            for (Byte b : fromApple)
            {
                text += std::format (" {:02X}", b);
            }

            text += "; to the Apple:";

            for (Byte b : toApple)
            {
                text += std::format (" {:02X}", b);
            }

            return text + "; ";
        }
    };


    //  A stream a connection opens over a stream the test creates: a close has
    //  no effect, as closing a COM port does not unplug the cable, its time is
    //  the machine's, and a pause runs the machine for its length. Each byte
    //  is added to `log`.
    struct Paced : IByteStream
    {
        std::shared_ptr<IByteStream>    inner;
        TestMachine                   * machine = nullptr;
        LineLog                       * log     = nullptr;

        HRESULT  Write (const Byte * data, size_t count) override
        {
            log->Add (false, data, count);
            return inner->Write (data, count);
        }

        HRESULT  Read (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override
        {
            HRESULT  hr = inner->Read (buffer, capacity, timeoutMs, outRead);



            log->Add (true, buffer, outRead);
            return hr;
        }

        size_t    GetReadableCount() override             { return inner->GetReadableCount(); }
        bool      IsClosed() const override               { return inner->IsClosed(); }
        void      Close() override                        { }
        uint64_t  GetTickMs() override                    { return MachineTime::GetMs (*machine); }
        void      Pause (uint64_t microseconds) override  { machine->RunCycles (microseconds * kClockHz / 1'000'000); }
    };


    //  The PC's COM port, sound devices, and TCP listener: the machine's serial
    //  line, its cassette ports, and the modem's line once it connects. Its
    //  time is the machine's.
    struct Factory : IByteStreamFactory
    {
        TestMachine                         * machine    = nullptr;
        LineLog                               log;
        std::shared_ptr<SteppedByteStream>    serial;
        HayesModem                          * modem      = nullptr;


        std::unique_ptr<IByteStream>  Wrap (std::shared_ptr<IByteStream> inner)
        {
            auto  paced = std::make_unique<Paced>();



            paced->inner   = std::move (inner);
            paced->machine = machine;
            paced->log     = &log;
            return paced;
        }

        HRESULT  ListComPorts (std::vector<std::wstring> & outPorts) override
        {
            outPorts = { Widen (kComPort) };
            return S_OK;
        }

        HRESULT  OpenComPort (const std::wstring &, const ComSettings &, std::unique_ptr<IByteStream> & outStream) override
        {
            if (!serial)
            {
                return HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
            }

            outStream = Wrap (serial);
            return S_OK;
        }

        HRESULT  OpenCassette (const std::wstring &, const std::wstring &, std::unique_ptr<IByteStream> & outStream) override
        {
            outStream = std::make_unique<DualCassetteByteStream> (std::make_shared<EmulatedCassetteAudio> (*machine));
            return S_OK;
        }

        uint64_t  GetTickMs() override
        {
            return MachineTime::GetMs (*machine);
        }

        void  WaitIdle (std::condition_variable_any &, std::unique_lock<std::mutex> & lock, std::stop_token stop, DWORD ms, const std::function<bool()> & isReady) override
        {
            MachineTime::RunIdle (*machine, lock, stop, ms, isReady);
        }

        //  The connection from the modem once it connects, as a listening
        //  socket returns one.
        HRESULT  ListenTcp (uint16_t, LinkTransport, std::unique_ptr<IByteStream> & outStream) override
        {
            if (modem == nullptr)
            {
                return E_NOTIMPL;
            }

            modem->RunUntilConnected ([this] () { machine->RunCycles (SteppedByteStream::kStepCycles); }, kConnectSteps);

            if (!modem->isConnected)
            {
                return HRESULT_FROM_WIN32 (ERROR_TIMEOUT);
            }

            outStream = Wrap (std::make_shared<SteppedByteStream> (*machine, modem->line));
            return S_OK;
        }

        HRESULT  ConnectTcp (const std::string &, uint16_t, std::unique_ptr<IByteStream> &) override { return E_NOTIMPL; }
    };


    static std::filesystem::path  RequireSscFirmware()
    {
        std::filesystem::path  folder  = PathResolver::GetDataFolder();
        std::filesystem::path  path    = folder / L"Devices" / L"SuperSerialCard" / L"SSC.rom";
        std::error_code        ec;
        std::wstring           message = std::format (L"Apple's Super Serial Card firmware is REQUIRED and was not found in {}. Run scripts/FetchRoms.ps1", folder.wstring());



        Assert::AreEqual<uintmax_t> (2048, std::filesystem::file_size (path, ec), message.c_str());

        return path;
    }


    //  The Super Serial Card in `slot`, turned on, with Apple's firmware, in
    //  communications mode; any other card in that slot is removed.
    static void  PlaceCard (MachineConfig & config, int slot, const std::filesystem::path & firmware)
    {
        SlotConfig  card;



        card.slot           = slot;
        card.device         = kpszSuperSerialCardDevice;
        card.enabled        = true;
        card.firmwarePath   = firmware.string();
        card.firmwareStatus = SlotFirmwareStatus::Present;
        card.switchesSw1    = kCommunicationsSw1;
        card.switchesSw2    = kShippedSw2;

        std::erase_if (config.slots, [slot] (const SlotConfig & each) { return each.slot == slot || each.device == kpszSuperSerialCardDevice; });
        config.slots.push_back (card);
    }


    //  The model's machine with its video timed: an enhanced //e with the card
    //  in slot 2, or a //c as it ships.
    static std::unique_ptr<TestMachine>  MakeMachine (AppleModel model)
    {
        std::unique_ptr<TestMachine>  machine;
        std::filesystem::path         firmware;



        if (model == AppleModel::AppleIIc)
        {
            machine = std::make_unique<TestMachine> ("Apple2c");
        }
        else
        {
            firmware = RequireSscFirmware();
            machine  = std::make_unique<TestMachine> ("Apple2eEnhanced", [firmware] (MachineConfig & config) { PlaceCard (config, LinkWizardChecklist::kDefaultSscSlot, firmware); });
        }

        machine->SetVideoTiming (std::make_unique<VideoTiming>());
        machine->GetCpu()->SetVideoTiming (machine->GetVideoTiming());
        return machine;
    }


    //  The machine with no card at all, for the cassette ports.
    static std::unique_ptr<TestMachine>  MakeCassetteMachine (AppleModel model)
    {
        auto  machine = std::make_unique<TestMachine> (model == AppleModel::AppleII ? "Apple2Plus" : "Apple2e");



        machine->SetVideoTiming (std::make_unique<VideoTiming>());
        machine->GetCpu()->SetVideoTiming (machine->GetVideoTiming());
        return machine;
    }


    static bool  IsPromptShown (TestMachine & machine)
    {
        std::vector<std::string>  rows = TextScreenScraper::Scrape40 (machine.GetMemoryBus(), 0x0400);



        return std::any_of (rows.begin(), rows.end(), [] (const std::string & row) { return row.starts_with ("]"); });
    }


    //  Powered on with no disk, then Ctrl+Reset.
    static void  PowerOnWithNoDisk (TestMachine & machine)
    {
        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);
        machine.RunCycles (kResetCycles);
        machine.SoftReset();
        machine.RunCycles (kResetCycles);
    }


    static void  AssertPromptShown (TestMachine & machine)
    {
        Assert::IsTrue (IsPromptShown (machine), Widen ("BASIC's prompt before the steps:\n" + GetScreen (machine)).c_str());
    }


    //  The checklist of a serial cable to a Super Serial Card in slot 2 of a
    //  //e, and a blank disk.
    static LinkWizardChecklist  MakeCableChecklist()
    {
        LinkWizardChecklist  checklist;



        checklist.model              = AppleModel::AppleIIe;
        checklist.hasSuperSerialCard = true;
        checklist.hasNullModemCable  = true;
        checklist.hasBlank525        = true;

        LinkWizardRoutes::ApplyModel (checklist);
        return checklist;
    }


    //  The checklist of a Wi-Fi modem on a //e's card in slot 2 or a //c.
    static LinkWizardChecklist  MakeModemChecklist (AppleModel model)
    {
        LinkWizardChecklist  checklist;



        checklist.model              = model;
        checklist.hasSuperSerialCard = model != AppleModel::AppleIIc;
        checklist.hasWifiModem       = true;
        checklist.hasBlank525        = true;

        LinkWizardRoutes::ApplyModel (checklist);
        return checklist;
    }


    //  The connection page with the PC's one COM port and Any chosen, and
    //  the speeds as the page starts.
    static LinkWizardConnectionFields  MakeFields()
    {
        LinkWizardConnectionFields  fields;



        fields.comPorts     = { Widen (kComPort) };
        fields.comPortIndex = 0;
        return fields;
    }


    //  The cassette details CassoLinkManager::MakeBootstrapAudio makes for
    //  the connection.
    static LinkBootstrapSteps::Cassette  MakeCassette (const CassoLinkSettings & settings)
    {
        constexpr double              kUsPerSecond = 1000000.0;
        constexpr double              kMsPerSecond = 1000.0;
        LinkBootstrapSteps::Cassette  cassette;
        std::vector<double>           halves;
        std::vector<Byte>             wav;
        std::string                   command;
        double                        seconds      = 0.0;



        cassette.cassetteLink = settings.transport == LinkTransport::Cassette;

        if (cassette.cassetteLink)
        {
            AssertSucceeded (LinkAudioBootstrap::BuildCassetteLinkRecord (halves, command));

            for (double half : halves)
            {
                seconds += half / kUsPerSecond;
            }
        }
        else
        {
            AssertSucceeded (LinkAudioBootstrap::BuildWav (CassoLinkShimBuilder::MakeShimOptions (CassoLinkShimBuilder::GetPcName(), settings), wav, command));
            seconds = LinkAudioBootstrap::GetLengthMs (wav) / kMsPerSecond;
        }

        command.pop_back();

        cassette.readCommand = TextEncoding::NarrowToWide (command);
        cassette.seconds     = (int) ceil (seconds);
        return cassette;
    }


    //  The steps LinkWizardSetupPage::OnEnter lists for the checklist.
    static std::vector<LinkBootstrapSteps::Step>  GetWizardSteps (const LinkWizardChecklist & checklist, const LinkWizardConnectionFields & fields)
    {
        return LinkBootstrapSteps::Build (LinkWizardRoutes::MakeBootstrapChoices (checklist), MakeCassette (LinkWizardRoutes::MakeSettings (checklist, fields)));
    }


    static std::string  FormatSteps (const std::vector<LinkBootstrapSteps::Step> & steps)
    {
        std::string  text;



        for (size_t i = 0; i < steps.size(); i++)
        {
            text += std::format ("{}. {} [{}]\n", i + 1, TextEncoding::WideToNarrow (steps[i].text), TextEncoding::WideToNarrow (steps[i].command));
        }

        return text;
    }


    //  Keys typed, each read before the next. Returns the failure's text, or
    //  empty.
    static std::string  TypeKeys (TestMachine & machine, const std::string & keys)
    {
        HRESULT  hr = S_OK;



        for (char ch : keys)
        {
            hr = KeystrokeInjector::InjectKey (machine, (Byte) ch, kStrobeCycles);

            if (FAILED (hr))
            {
                return std::format ("the key {:02X} was not read: {}", (Byte) ch, GetScreen (machine));
            }

            machine.RunCycles (kKeyCycles);
        }

        return std::string();
    }


    //  Each step done on the Apple as its text instructs, up to the step
    //  with the text Choose Bootstrap, which must be the last. Returns the
    //  failure's text, or empty.
    static std::string  FollowSteps (TestMachine & machine, const std::vector<LinkBootstrapSteps::Step> & steps)
    {
        std::string  failure;
        bool         chose   = false;



        if (steps.empty())
        {
            return "the wizard has no steps";
        }

        for (size_t i = 0; i < steps.size() && failure.empty(); i++)
        {
            const std::wstring  & text    = steps[i].text;
            std::string           command = TextEncoding::WideToNarrow (steps[i].command);
            std::string           where   = std::format ("step {}: ", i + 1);

            if (chose)
            {
                failure = where + "a step follows Choose Bootstrap";
            }
            else if (!command.empty() && text == LinkBootstrapSteps::kpszCtrlA)
            {
                failure = TypeKeys (machine, std::string (1, (char) kCtrlA) + command + (char) kReturn);
            }
            else if (!command.empty() && text == LinkBootstrapSteps::kpszAtPrompt)
            {
                failure = IsPromptShown (machine) ? TypeKeys (machine, command + (char) kReturn) : where + "no ] prompt:\n" + GetScreen (machine);
            }
            else if (!command.empty() && text.find (L"type this and press Return") != std::wstring::npos)
            {
                failure = TypeKeys (machine, command + (char) kReturn);
            }
            else if (command.empty() && text.find (L"Choose Bootstrap") != std::wstring::npos)
            {
                chose = true;
            }
            else if (command.empty() && text.starts_with (L"Connect this PC's sound output"))
            {
                //  The cables, which the test's factory connects.
            }
            else
            {
                failure = where + "a step the test cannot follow: " + TextEncoding::WideToNarrow (text);
            }
        }

        if (failure.empty() && !chose)
        {
            failure = "no step has the text Choose Bootstrap";
        }

        return failure;
    }


    //  The bootstrap started with the wizard's settings, and the link at
    //  Ready. Asserts with the screen and the line's latest bytes.
    static void  AssertBootstrapReachesReady (TestMachine & machine, Factory & factory, const CassoLinkSettings & settings)
    {
        InMemoryCassoLinkFolder            folder;
        FakeDiskFileIo                     fileIo;
        EmulatorLink::Sink                 sink;
        std::unique_ptr<CassoLinkSession>  session;
        std::shared_ptr<LinkOperation>     bootstrap;
        bool                               isDone  = false;
        bool                               isReady = false;
        std::string                        result;



        session = std::make_unique<CassoLinkSession> (factory, folder, fileIo, sink);
        AssertSucceeded (session->StartWithBootstrap (settings, bootstrap));

        isDone  = sink.WaitForDone (bootstrap, kBootstrapMs);
        isReady = isDone && SUCCEEDED (bootstrap->result) && sink.WaitForState (LinkState::Ready, kReadyMs);
        result  = isDone ? std::format ("{:08X} {}", (uint32_t) bootstrap->result, bootstrap->message) : std::string ("not done");
        session.reset();

        Assert::IsTrue (isReady, Widen (std::format ("the link is Ready after the bootstrap ({}): {} {}", result, GetScreen (machine), factory.log.Format())).c_str());
    }


    //  The session started with `settings` on a booted saved disk, and the
    //  link at Ready.
    static void  AssertStartReachesReady (TestMachine & machine, Factory & factory, const CassoLinkSettings & settings)
    {
        InMemoryCassoLinkFolder            folder;
        FakeDiskFileIo                     fileIo;
        EmulatorLink::Sink                 sink;
        std::unique_ptr<CassoLinkSession>  session;
        bool                               isReady = false;



        session = std::make_unique<CassoLinkSession> (factory, folder, fileIo, sink);
        AssertSucceeded (session->Start (settings));

        isReady = sink.WaitForState (LinkState::Ready, kReadyMs);
        session.reset();

        Assert::IsTrue (isReady, Widen (std::format ("the saved disk's link is Ready: {} {}", GetScreen (machine), factory.log.Format())).c_str());
    }


    //  The one-time setup over a serial cable, with IN#2 typed at the prompt of
    //  Apple's DOS 3.3, booted from its master, then the bootstrap, to Ready.
    //  CassoLinkWizardSetupMachineTests has the other models, slots, and ports,
    //  at the ROM's prompt.
    TEST_METHOD (TheCableSetup_EndsReady_OnAnApple2eWithACardInSlot2)
    {
        LinkWizardChecklist                    checklist = MakeCableChecklist();
        LinkWizardConnectionFields             fields    = MakeFields();
        CassoLinkSettings                      settings  = LinkWizardRoutes::MakeSettings (checklist, fields);
        std::vector<LinkBootstrapSteps::Step>  steps     = GetWizardSteps (checklist, fields);
        std::unique_ptr<TestMachine>           machine   = MakeMachine (AppleModel::AppleIIe);
        std::shared_ptr<InProcessByteStream>   machineEnd;
        std::shared_ptr<InProcessByteStream>   pcEnd;
        Factory                                factory;
        std::string                            failure;



        Logger::WriteMessage (FormatSteps (steps).c_str());
        Assert::IsTrue (settings.transport == LinkTransport::Serial, L"MakeSettings returns a serial connection");

        InProcessByteStream::CreatePair (machineEnd, pcEnd);
        AssertSucceeded (machine->AttachSerialStream (LinkWizardChecklist::kDefaultSscSlot, machineEnd));

        GuestSession::BootToPrompt (*machine, GuestSession::RequireDos33Master());
        AssertPromptShown (*machine);
        failure = FollowSteps (*machine, steps);
        Assert::IsTrue (failure.empty(), Widen (failure).c_str());

        factory.machine = machine.get();
        factory.serial  = std::make_shared<SteppedByteStream> (*machine, pcEnd);
        AssertBootstrapReachesReady (*machine, factory, settings);
    }


    //  The one-time setup over an audio cable: the cassette steps typed
    //  at BASIC's prompt, after power on with no disk and Ctrl+Reset, then the
    //  bootstrap's audio into the cassette input, to Ready.
    static void  RunAudioSetup (AppleModel model)
    {
        LinkWizardChecklist                    checklist;
        LinkWizardConnectionFields             fields;
        CassoLinkSettings                      settings;
        std::vector<LinkBootstrapSteps::Step>  steps;
        std::unique_ptr<TestMachine>           machine = MakeCassetteMachine (model);
        Factory                                factory;
        std::string                            failure;



        checklist.model         = model;
        checklist.hasAudioCable = true;
        checklist.hasBlank525   = true;
        LinkWizardRoutes::ApplyModel (checklist);

        settings = LinkWizardRoutes::MakeSettings (checklist, fields);
        steps    = GetWizardSteps (checklist, fields);
        Logger::WriteMessage (FormatSteps (steps).c_str());
        Assert::IsTrue (settings.transport == LinkTransport::Cassette, L"MakeSettings returns a cassette connection for an audio cable");

        PowerOnWithNoDisk (*machine);
        AssertPromptShown (*machine);

        failure = FollowSteps (*machine, steps);
        Assert::IsTrue (failure.empty(), Widen (failure).c_str());

        factory.machine = machine.get();
        AssertBootstrapReachesReady (*machine, factory, settings);
    }


    TEST_METHOD (OnDemand_TheAudioSetup_EndsReady_OnAnApple2e)
    {
        RunAudioSetup (AppleModel::AppleIIe);
    }


    TEST_METHOD (OnDemand_TheAudioSetup_EndsReady_OnAnApple2Plus)
    {
        RunAudioSetup (AppleModel::AppleII);
    }


    //  The disk the Save page saves for the checklist, as
    //  ActionsLinkDisk::SaveLinkDiskImage builds it from MakeSettings, in
    //  the file type of a .dsk file name.
    static std::vector<Byte>  MakeSavedDisk (const LinkWizardChecklist & checklist, const LinkWizardConnectionFields & fields)
    {
        LinkDiskChoices::Kind         kind    = LinkWizardRoutes::GetDiskKind (checklist);
        LinkShimOptions               options = CassoLinkShimBuilder::MakeShimOptions (CassoLinkShimBuilder::GetPcName(), LinkWizardRoutes::MakeSettings (checklist, fields));
        std::vector<Byte>             disk;
        std::vector<Byte>             file;
        std::vector<LinkWizardRoute>  routes  = LinkWizardRoutes::GetRoutes (checklist);



        Assert::IsTrue (std::find (routes.begin(), routes.end(), LinkWizardRoute::SaveToDevice) != routes.end(), L"the checklist allows the saved disk's route");
        Assert::IsTrue (LinkWizardRoutes::GetDiskSize (checklist, LinkWizardRoute::SaveToDevice) == LinkDiskChoices::Size::Disk525, L"a 140K disk");
        Assert::IsTrue (kind == LinkDiskChoices::Kind::AppleIIBoot, L"the Apple II boot disk");

        AssertSucceeded (LinkProgram::BuildUniversalBootDisk (options, disk));
        AssertSucceeded (ActionsLinkDisk::WrapLinkDisk (disk, kFile140, file));
        return file;
    }


    //  The saved disk of a Wi-Fi modem: booted, it dials by itself, the test
    //  acts as the modem on the dial port, and the session listening for
    //  the modem is Ready. On a //c, port 1 has a line too, and
    //  nothing goes out on it.
    static void  RunModemDisk (AppleModel model)
    {
        LinkWizardChecklist                   checklist = MakeModemChecklist (model);
        LinkWizardConnectionFields            fields    = MakeFields();
        CassoLinkSettings                     settings;
        std::vector<Byte>                     disk;
        std::unique_ptr<TestMachine>          machine   = MakeMachine (model);
        std::shared_ptr<InProcessByteStream>  machineEnd;
        std::shared_ptr<InProcessByteStream>  port1End;
        std::shared_ptr<InProcessByteStream>  port1Line;
        HayesModem                            modem;
        Factory                               factory;
        bool                                  isIIc     = model == AppleModel::AppleIIc;



        checklist.hasFloppyEmulator = true;
        settings = LinkWizardRoutes::MakeSettings (checklist, fields);
        disk     = MakeSavedDisk (checklist, fields);

        InProcessByteStream::CreatePair (machineEnd, modem.line);
        AssertSucceeded (machine->AttachSerialStream (isIIc ? kModemIicPort : LinkWizardChecklist::kDefaultSscSlot, machineEnd));

        if (isIIc)
        {
            InProcessByteStream::CreatePair (port1End, port1Line);
            AssertSucceeded (machine->AttachSerialStream (kOtherIicPort, port1End));
        }

        AssertSucceeded (machine->GetDiskStore().MountFromBytes (kDiskSlot, 0, "", DiskFormat::Dsk, disk));
        machine->PowerCycle();

        factory.machine = machine.get();
        factory.modem   = &modem;
        AssertStartReachesReady (*machine, factory, settings);

        Logger::WriteMessage (("bytes the modem received: " + modem.received + "\n").c_str());
        Assert::AreEqual (CassoLinkShimBuilder::MakeDialCommand (CassoLinkShimBuilder::GetPcName(), settings), modem.dialed, L"the disk's program dials the PC");

        if (isIIc)
        {
            Assert::AreEqual<size_t> (0, port1Line->GetReadableCount(), L"nothing goes out on port 1");
        }
    }


    TEST_METHOD (TheModemDisk_DialsAndEndsReady_OnAnApple2eWithACard)
    {
        RunModemDisk (AppleModel::AppleIIe);
    }


    TEST_METHOD (TheModemDisk_DialsOnPort2AndEndsReady_OnAnApple2c)
    {
        RunModemDisk (AppleModel::AppleIIc);
    }
};
