#include "Pch.h"

#include "EhmTestHelper.h"
#include "EmulatorLink.h"
#include "FakeDiskFileIo.h"
#include "GuestSession.h"
#include "KeystrokeInjector.h"
#include "MachineLoan.h"
#include "MachineTime.h"
#include "CassoLink/MachineSocketStream.h"
#include "TestMachine.h"
#include "TextScreenScraper.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Actions/ActionsLinkDisk.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/CassoLinkConnectionText.h"
#include "CassoExplorer/Model/CassoLinkShimBuilder.h"
#include "CassoExplorer/Model/LinkBootstrapChoices.h"
#include "CassoExplorer/Model/LinkWizardChecklist.h"
#include "CassoExplorer/Model/LinkWizardRoutes.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/EmulatedCassetteAudio.h"
#include "CassoLink/InMemoryCassoLinkFolder.h"
#include "CassoLink/LinkAudioBootstrap.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/SteppedByteStream.h"
#include "CassoLink/Audio/DualCassetteByteStream.h"
#include "Core/MachineConfig.h"
#include "Core/PathResolver.h"
#include "Core/TextEncoding.h"
#include "Devices/Acia6551.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Machines/Apple2/Common/BlockBootBuilder.h"
#include "Machines/Apple2/Common/SuperSerialCard.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "NetworkTests/FakeHostNetwork.h"
#include "Seams/IByteStreamFactory.h"
#include "Seams/ILinkAnnouncements.h"
#include "Seams/InProcessByteStream.h"
#include "UiTests/InMemoryFileSystem.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardSetupTests
//
//  The CassoLink wizard's one-time setup and saved disks against emulated
//  Apples, from a checklist checked as a user checks it. The PC's settings
//  come from LinkWizardRoutes::MakeSettings, the bootstrap choices from
//  LinkWizardRoutes::MakeBootstrapChoices, and the steps from the calls the
//  Setup page makes: LinkBootstrapSteps::Build with the cassette details
//  CassoLinkManager::MakeBootstrapAudio makes, or
//  LinkBootstrapSteps::BuildForModem for a Wi-Fi modem. Each step's command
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
    static constexpr uint64_t         kBootCycles      = 25 * kClockHz;
    static constexpr uint64_t         kBlockBootCycles = 60'000'000;
    static constexpr uint64_t         kConnectCycles   = 30 * kClockHz;
    static constexpr uint64_t         kListenCycles    = 60 * kClockHz;
    static constexpr DWORD            kBootstrapMs     = 10 * 60 * 1000;
    static constexpr DWORD            kReadyMs         = 4 * 60 * 1000;
    static constexpr DWORD            kPollMs          = 100;
    static constexpr int              kDiskSlot        = 6;
    static constexpr int              kLironSlot       = 5;
    static constexpr int              kOtherSscSlot    = 4;
    static constexpr int              kModemIicPort    = 2;
    static constexpr int              kOtherIicPort    = 1;
    static constexpr size_t           kLatest          = 32;
    static constexpr size_t           kDiskBytes       = 143'360;
    static constexpr uint16_t         kUthernetPeer    = 50000;
    static constexpr const char *     kComPort         = "COM9";
    static constexpr const char *     kBlockPath       = "C:\\Wizard\\casso-link.po";
    static constexpr const wchar_t *  kFile140         = L"casso-link.dsk";
    static constexpr const wchar_t *  kFile800         = L"casso-link.po";
    static constexpr const wchar_t *  kPcAddress       = L"192.168.1.50";
    static constexpr const wchar_t *  kCardAddress     = L"192.168.1.60:6502";
    static constexpr const char *     kConnect         = "\r\nCONNECT 9600\r\n";
    static constexpr const char *     kOk              = "\r\nOK\r\n";
    static constexpr Byte             kCtrlA           = 0x01;
    static constexpr Byte             kBackspace       = 0x08;
    static constexpr Byte             kReturn          = 0x0D;
    static constexpr Byte             kAsciiMask       = 0x7F;
    static constexpr Byte             kFirstPrintable  = 0x20;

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
        void      Pause (uint64_t microseconds) override  { machine->GetRunner().RunCycles (microseconds * kClockHz / 1'000'000); }
    };


    //  A Hayes modem on the Apple's serial line. In command state each byte
    //  from the Apple is echoed and added to the command, Return ends the
    //  command, a command that starts with ATDT is the dial and CONNECT is
    //  sent, and any other AT command is sent OK. After CONNECT the line is
    //  the PC's stream.
    struct Modem
    {
        std::shared_ptr<InProcessByteStream>  line;
        std::string                           command;
        std::string                           dialed;
        std::string                           received;
        bool                                  isConnected = false;

        void  Send (const char * text)
        {
            line->Write (reinterpret_cast<const Byte *> (text), strlen (text));
        }

        void  OnByte (Byte b)
        {
            char  ch = (char) (b & kAsciiMask);



            received += ch;
            line->Write (&b, 1);

            if (ch == (char) kReturn)
            {
                if (command.starts_with ("ATDT"))
                {
                    dialed      = command;
                    isConnected = true;
                    Send (kConnect);
                }
                else if (command.starts_with ("AT"))
                {
                    Send (kOk);
                }

                command.clear();
            }
            else if (ch == (char) kBackspace && !command.empty())
            {
                command.pop_back();
            }
            else if (ch >= (char) kFirstPrintable)
            {
                command += ch;
            }
        }

        //  Takes each byte the Apple sent, a byte at a time, until CONNECT.
        void  Pump()
        {
            Byte     b   = 0;
            size_t   got = 0;
            HRESULT  hr  = S_OK;



            while (!isConnected && line->GetReadableCount() > 0)
            {
                hr = line->Read (&b, 1, 0, got);

                if (SUCCEEDED (hr) && got == 1)
                {
                    OnByte (b);
                }
            }
        }

        //  Runs the machine a frame at a time until CONNECT or `cap` cycles.
        void  RunUntilConnected (TestMachine & machine, uint64_t cap)
        {
            uint64_t  spent = 0;



            Pump();

            while (!isConnected && spent < cap)
            {
                machine.GetRunner().RunCycles (SteppedByteStream::kStepCycles);
                spent += SteppedByteStream::kStepCycles;
                Pump();
            }
        }
    };


    //  The PC's COM port, sound devices, TCP listener and TCP connection: the
    //  machine's serial line, its cassette ports, the modem's line once it
    //  connects, and an Uthernet II's listening socket on the fake host
    //  network. Its time is the machine's.
    struct Factory : IByteStreamFactory
    {
        TestMachine                         * machine    = nullptr;
        LineLog                               log;
        std::shared_ptr<SteppedByteStream>    serial;
        Modem                               * modem      = nullptr;
        FakeHostNetwork                     * network    = nullptr;
        std::string                           connectedTo;
        uint16_t                              listenPort = 0;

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

            MachineLoan::ClaimForThisThread (*machine);
            outStream = Wrap (serial);
            return S_OK;
        }

        HRESULT  OpenCassette (const std::wstring &, const std::wstring &, std::unique_ptr<IByteStream> & outStream) override
        {
            MachineLoan::ClaimForThisThread (*machine);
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
        HRESULT  ListenTcp (uint16_t port, LinkTransport, std::unique_ptr<IByteStream> & outStream) override
        {
            listenPort = port;

            if (modem == nullptr)
            {
                return E_NOTIMPL;
            }

            MachineLoan::ClaimForThisThread (*machine);
            modem->RunUntilConnected (*machine, kConnectCycles);

            if (!modem->isConnected)
            {
                return HRESULT_FROM_WIN32 (ERROR_TIMEOUT);
            }

            outStream = Wrap (std::make_shared<SteppedByteStream> (*machine, modem->line));
            return S_OK;
        }

        //  The Uthernet II's listening socket on `port`, connected to once
        //  the card listens.
        HRESULT  ConnectTcp (const std::string & host, uint16_t port, std::unique_ptr<IByteStream> & outStream) override
        {
            std::shared_ptr<FakeSocketState>  listener;
            uint64_t                          spent = 0;



            connectedTo = std::format ("{}:{}", host, port);

            if (network == nullptr)
            {
                return E_NOTIMPL;
            }

            MachineLoan::ClaimForThisThread (*machine);

            for (listener = network->FindBound (HostSocketKind::Tcp, port);
                 !(listener && listener->listening && !listener->destroyed) && spent < kListenCycles;
                 listener = network->FindBound (HostSocketKind::Tcp, port))
            {
                machine->GetRunner().RunCycles (MachineSocketStream::kStepCycles);
                spent += MachineSocketStream::kStepCycles;
            }

            if (!(listener && listener->listening))
            {
                return HRESULT_FROM_WIN32 (ERROR_CONNECTION_REFUSED);
            }

            outStream = Wrap (std::make_shared<MachineSocketStream> (*machine, network->OfferConnection (listener, HostEndpoint { FakeHostNetwork::kLoopback, kUthernetPeer })));
            return S_OK;
        }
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


    static bool  IsIIcFamily (AppleModel model)
    {
        return model == AppleModel::AppleIIc || model == AppleModel::AppleIIcPlus;
    }


    static std::string  GetMachineId (AppleModel model)
    {
        switch (model)
        {
            case AppleModel::AppleII:       return "Apple2Plus";
            case AppleModel::AppleIIc:      return "Apple2c";
            case AppleModel::AppleIIcPlus:  return "Apple2cPlus";
            default:                        break;
        }

        return "Apple2eEnhanced";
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


    //  The model's machine with its video timed: a ][ plus or an enhanced
    //  //e with the card in `sscSlot`, or a //c or //c Plus as it ships.
    static std::unique_ptr<TestMachine>  MakeMachine (AppleModel model, int sscSlot)
    {
        std::unique_ptr<TestMachine>  machine;
        std::filesystem::path         firmware;



        if (IsIIcFamily (model))
        {
            machine = std::make_unique<TestMachine> (GetMachineId (model));
        }
        else
        {
            firmware = RequireSscFirmware();
            machine  = std::make_unique<TestMachine> (GetMachineId (model), [firmware, sscSlot] (MachineConfig & config) { PlaceCard (config, sscSlot, firmware); });
        }

        machine->EnsureVideoTiming();
        return machine;
    }


    //  The machine with no card at all, for the cassette ports.
    static std::unique_ptr<TestMachine>  MakeCassetteMachine (AppleModel model)
    {
        auto  machine = std::make_unique<TestMachine> (model == AppleModel::AppleII ? "Apple2Plus" : "Apple2e");



        machine->EnsureVideoTiming();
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
        machine.GetRunner().RunCycles (kResetCycles);
        machine.SoftReset();
        machine.GetRunner().RunCycles (kResetCycles);
    }


    //  At BASIC's ] prompt: DOS 3.3 booted from its master, or, with
    //  `withDos` clear, powered on with no disk and Ctrl+Reset.
    static void  ReachPrompt (TestMachine & machine, bool withDos)
    {
        if (withDos)
        {
            GuestSession::BootToPrompt (machine, GuestSession::RequireDos33Master());
        }
        else
        {
            PowerOnWithNoDisk (machine);
        }

        Assert::IsTrue (IsPromptShown (machine), Widen ("BASIC's prompt before the steps:\n" + GetScreen (machine)).c_str());
    }


    //  The checklist of a serial cable on the model: a Super Serial Card in
    //  `sscSlot` on a ][ or //e, the //c's port `iicPort`, and a blank disk.
    static LinkWizardChecklist  MakeCableChecklist (AppleModel model, int sscSlot, int iicPort)
    {
        LinkWizardChecklist  checklist;



        checklist.model              = model;
        checklist.hasSuperSerialCard = !IsIIcFamily (model);
        checklist.sscSlot            = sscSlot;
        checklist.iicPort            = iicPort;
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
        checklist.hasSuperSerialCard = !IsIIcFamily (model);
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


    //  The steps LinkWizardSetupPage::OnEnter lists for the checklist: the
    //  modem's steps dialing kPcAddress, or the host's bootstrap steps.
    static std::vector<LinkBootstrapSteps::Step>  GetWizardSteps (const LinkWizardChecklist & checklist, const LinkWizardConnectionFields & fields)
    {
        CassoLinkSettings     settings = LinkWizardRoutes::MakeSettings (checklist, fields);
        LinkBootstrapChoices  choices  = LinkWizardRoutes::MakeBootstrapChoices (checklist);
        bool                  isModem  = LinkWizardRoutes::GetMedium (checklist) == LinkWizardMedium::WifiModem;



        if (isModem)
        {
            return LinkBootstrapSteps::BuildForModem (choices, settings.baud, kPcAddress, CassoLinkSettings::kModemPort);
        }

        return LinkBootstrapSteps::Build (choices, MakeCassette (settings));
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


    //  Keys typed, each read before the next; the modem, when given, takes
    //  what the Apple sends after each. Returns the failure's text, or empty.
    static std::string  TypeKeys (TestMachine & machine, const std::string & keys, Modem * modem)
    {
        HRESULT  hr = S_OK;



        for (char ch : keys)
        {
            hr = KeystrokeInjector::InjectKey (machine, (Byte) ch, kStrobeCycles);

            if (FAILED (hr))
            {
                return std::format ("the key {:02X} was not read: {}", (Byte) ch, GetScreen (machine));
            }

            machine.GetRunner().RunCycles (kKeyCycles);

            if (modem != nullptr)
            {
                modem->Pump();
            }
        }

        return std::string();
    }


    //  Each step done on the Apple as its text instructs, up to the step
    //  with the text Choose Bootstrap, which must be the last. Returns the
    //  failure's text, or empty.
    static std::string  FollowSteps (TestMachine & machine, const std::vector<LinkBootstrapSteps::Step> & steps, Modem * modem)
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
                failure = TypeKeys (machine, std::string (1, (char) kCtrlA) + command + (char) kReturn, modem);
            }
            else if (!command.empty() && text == LinkBootstrapSteps::kpszAtPrompt)
            {
                failure = IsPromptShown (machine) ? TypeKeys (machine, command + (char) kReturn, modem) : where + "no ] prompt:\n" + GetScreen (machine);
            }
            else if (!command.empty() && text.find (L"type this and press Return") != std::wstring::npos)
            {
                failure = TypeKeys (machine, command + (char) kReturn, modem);
            }
            else if (!command.empty() && text == LinkBootstrapSteps::kpszDial)
            {
                failure = TypeKeys (machine, command + (char) kReturn, modem);

                if (failure.empty() && modem != nullptr)
                {
                    modem->RunUntilConnected (machine, kConnectCycles);
                }

                if (failure.empty() && (modem == nullptr || !modem->isConnected))
                {
                    failure = where + "the modem did not connect:\n" + GetScreen (machine);
                }
            }
            else if (command.empty() && text.find (L"Choose Bootstrap") != std::wstring::npos)
            {
                chose = true;
            }
            else if (command.empty() && text.find (L"Ctrl+Reset") != std::wstring::npos)
            {
                PowerOnWithNoDisk (machine);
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
        MachineLoan                        loan (machine);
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
        MachineLoan                        loan (machine);
        std::unique_ptr<CassoLinkSession>  session;
        bool                               isReady = false;



        session = std::make_unique<CassoLinkSession> (factory, folder, fileIo, sink);
        AssertSucceeded (session->Start (settings));

        isReady = sink.WaitForState (LinkState::Ready, kReadyMs);
        session.reset();

        Assert::IsTrue (isReady, Widen (std::format ("the saved disk's link is Ready (connected to '{}'): {} {}", factory.connectedTo, GetScreen (machine), factory.log.Format())).c_str());
    }


    //  The one-time setup over a serial cable: the checklist's steps typed
    //  on the model at BASIC's prompt (DOS 3.3 booted when `withDos` is set),
    //  then the bootstrap, to Ready. The line is on the card's slot or the
    //  //c port the checklist has. With `isDsrReady` clear, a //c's DSR input
    //  reads not ready, as on a real //c's port 1.
    static void  RunCableSetup (AppleModel model, int sscSlot, int iicPort, bool withDos, bool isDsrReady = true)
    {
        LinkWizardChecklist                    checklist = MakeCableChecklist (model, sscSlot, iicPort);
        LinkWizardConnectionFields             fields    = MakeFields();
        CassoLinkSettings                      settings  = LinkWizardRoutes::MakeSettings (checklist, fields);
        std::vector<LinkBootstrapSteps::Step>  steps     = GetWizardSteps (checklist, fields);
        int                                    port      = IsIIcFamily (model) ? iicPort : sscSlot;
        std::unique_ptr<TestMachine>           machine   = MakeMachine (model, sscSlot);
        std::shared_ptr<InProcessByteStream>   machineEnd;
        std::shared_ptr<InProcessByteStream>   pcEnd;
        Factory                                factory;
        std::string                            failure;
        bool                                   powersOn  = !steps.empty() && steps[0].command.empty() && steps[0].text.find (L"Ctrl+Reset") != std::wstring::npos;



        Logger::WriteMessage (FormatSteps (steps).c_str());
        Assert::IsTrue (settings.transport == LinkTransport::Serial, L"MakeSettings returns a serial connection");

        InProcessByteStream::CreatePair (machineEnd, pcEnd);
        AssertSucceeded (machine->GetConnectors().AttachSerialStream (port, machineEnd));

        //  The Setup page opens the PC's COM port before the steps are
        //  typed, and a null-modem cable turns on the //c's clear to send,
        //  data set ready and carrier detect from the PC's handshake lines.
        if (IsIIcFamily (model))
        {
            machine->GetRefs().serialChips[(size_t) (port - 1)]->SetModemInputs (true, isDsrReady, true);
        }

        if (!powersOn)
        {
            ReachPrompt (*machine, withDos);
        }

        failure = FollowSteps (*machine, steps, nullptr);
        Assert::IsTrue (failure.empty(), Widen (failure).c_str());

        //  Set again after the power cycle in the steps, so DSR reads not
        //  ready whatever a reset restores.
        if (!isDsrReady)
        {
            machine->GetRefs().serialChips[(size_t) (port - 1)]->SetModemInputs (true, false, true);
        }

        factory.machine = machine.get();
        factory.serial  = std::make_shared<SteppedByteStream> (*machine, pcEnd);
        AssertBootstrapReachesReady (*machine, factory, settings);
    }


    //  A. The one-time setup over a serial cable.
    TEST_METHOD (TheCableSetup_EndsReady_OnAnApple2eWithACardInSlot2)
    {
        RunCableSetup (AppleModel::AppleIIe, LinkWizardChecklist::kDefaultSscSlot, LinkWizardChecklist::kDefaultIIcPort, true);
    }


    TEST_METHOD (TheCableSetup_EndsReady_OnAnApple2eWithACardInSlot4)
    {
        RunCableSetup (AppleModel::AppleIIe, kOtherSscSlot, LinkWizardChecklist::kDefaultIIcPort, true);
    }


    TEST_METHOD (TheCableSetup_EndsReady_OnAnApple2PlusWithACard)
    {
        RunCableSetup (AppleModel::AppleII, LinkWizardChecklist::kDefaultSscSlot, LinkWizardChecklist::kDefaultIIcPort, true);
    }


    TEST_METHOD (TheCableSetup_EndsReady_OnAnApple2cPort2)
    {
        RunCableSetup (AppleModel::AppleIIc, LinkWizardChecklist::kDefaultSscSlot, LinkWizardChecklist::kMaxIIcPort, true);
    }


    //  The wizard's choices for port 1 always have Os::None, so the first
    //  step is to turn the Apple on with no disk, and the DOS 3.3 and ProDOS
    //  variants of the POKE line are never listed.
    TEST_METHOD (TheCableSetup_EndsReady_OnAnApple2cPort1)
    {
        RunCableSetup (AppleModel::AppleIIc, LinkWizardChecklist::kDefaultSscSlot, LinkWizardChecklist::kMinIIcPort, false);
    }


    //  A real //c's port 1 reads DSR not ready whatever the PC does. The
    //  one-time setup, which the wizard lists first for port 1, ignores DSR.
    TEST_METHOD (TheCableSetup_EndsReady_OnAnApple2cPort1WithDsrNotReady)
    {
        RunCableSetup (AppleModel::AppleIIc, LinkWizardChecklist::kDefaultSscSlot, LinkWizardChecklist::kMinIIcPort, false, false);
    }


    TEST_METHOD (TheCableSetup_EndsReady_OnAnApple2cPlusPort2)
    {
        RunCableSetup (AppleModel::AppleIIcPlus, LinkWizardChecklist::kDefaultSscSlot, LinkWizardChecklist::kMaxIIcPort, false);
    }


    TEST_METHOD (TheCableSetup_EndsReady_OnAnApple2cPlusPort1)
    {
        RunCableSetup (AppleModel::AppleIIcPlus, LinkWizardChecklist::kDefaultSscSlot, LinkWizardChecklist::kMinIIcPort, false);
    }


    //  B. The one-time setup over an audio cable: the cassette steps typed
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

        ReachPrompt (*machine, false);

        failure = FollowSteps (*machine, steps, nullptr);
        Assert::IsTrue (failure.empty(), Widen (failure).c_str());

        factory.machine = machine.get();
        AssertBootstrapReachesReady (*machine, factory, settings);
    }


    TEST_METHOD (TheAudioSetup_EndsReady_OnAnApple2e)
    {
        RunAudioSetup (AppleModel::AppleIIe);
    }


    TEST_METHOD (TheAudioSetup_EndsReady_OnAnApple2Plus)
    {
        RunAudioSetup (AppleModel::AppleII);
    }


    //  C. A Wi-Fi modem: the modem's steps typed on the Apple, the dial
    //  through the firmware's terminal mode to the test's modem, then the
    //  bootstrap over the modem's connection at the wizard's Wi-Fi speed.
    static void  RunModemSetup (AppleModel model)
    {
        LinkWizardChecklist                    checklist = MakeModemChecklist (model);
        LinkWizardConnectionFields             fields    = MakeFields();
        CassoLinkSettings                      settings  = LinkWizardRoutes::MakeSettings (checklist, fields);
        std::vector<LinkBootstrapSteps::Step>  steps     = GetWizardSteps (checklist, fields);
        std::unique_ptr<TestMachine>           machine   = MakeMachine (model, LinkWizardChecklist::kDefaultSscSlot);
        std::shared_ptr<InProcessByteStream>   machineEnd;
        Modem                                  modem;
        Factory                                factory;
        std::string                            failure;
        std::string                            printed;



        Logger::WriteMessage (FormatSteps (steps).c_str());
        Assert::IsTrue (settings.transport == LinkTransport::WifiModem, L"MakeSettings returns a Wi-Fi modem connection");
        Assert::AreEqual<DWORD> (LinkBootstrapSteps::kModemBaud, settings.baud, L"the wizard's Wi-Fi speed");

        for (const LinkBootstrapSteps::Step & step : steps)
        {
            printed = (step.text == LinkBootstrapSteps::kpszDial) ? TextEncoding::WideToNarrow (step.command) : printed;
        }

        InProcessByteStream::CreatePair (machineEnd, modem.line);
        AssertSucceeded (machine->GetConnectors().AttachSerialStream (IsIIcFamily (model) ? kModemIicPort : LinkWizardChecklist::kDefaultSscSlot, machineEnd));

        ReachPrompt (*machine, true);

        failure = FollowSteps (*machine, steps, &modem);
        Logger::WriteMessage (("bytes the modem received: " + modem.received + "\n").c_str());
        Assert::IsTrue (failure.empty(), Widen (failure).c_str());
        Assert::AreEqual (printed, modem.dialed, L"the modem dials what the wizard prints");

        factory.machine = machine.get();
        factory.modem   = &modem;
        AssertBootstrapReachesReady (*machine, factory, settings);
        Assert::AreEqual<uint16_t> (CassoLinkSettings::kModemPort, factory.listenPort, L"the session listens on the port the wizard dials");
    }


    TEST_METHOD (TheModemSetup_EndsReady_OnAnApple2eWithACard)
    {
        RunModemSetup (AppleModel::AppleIIe);
    }


    TEST_METHOD (TheModemSetup_EndsReady_OnAnApple2cPort2)
    {
        RunModemSetup (AppleModel::AppleIIc);
    }


    //  D. The disk the Save page saves for the checklist, as
    //  ActionsLinkDisk::SaveLinkDiskImage builds it from MakeSettings, in
    //  the file type of a file name with the size's usual extension.
    static std::vector<Byte>  MakeSavedDisk (const LinkWizardChecklist & checklist, const LinkWizardConnectionFields & fields)
    {
        LinkDiskChoices::Size         size    = LinkWizardRoutes::GetDiskSize (checklist, LinkWizardRoute::SaveToDevice);
        LinkDiskChoices::Kind         kind    = LinkWizardRoutes::GetDiskKind (checklist);
        LinkShimOptions               options = CassoLinkShimBuilder::MakeShimOptions (CassoLinkShimBuilder::GetPcName(), LinkWizardRoutes::MakeSettings (checklist, fields));
        std::vector<Byte>             disk;
        std::vector<Byte>             file;
        std::vector<LinkWizardRoute>  routes  = LinkWizardRoutes::GetRoutes (checklist);



        Assert::IsTrue (std::find (routes.begin(), routes.end(), LinkWizardRoute::SaveToDevice) != routes.end(), L"the checklist allows the saved disk's route");
        Assert::IsTrue (kind == LinkDiskChoices::Kind::AppleIIBoot, L"the Apple II boot disk");

        if (size == LinkDiskChoices::Size::Disk35)
        {
            AssertSucceeded (LinkProgram::BuildUniversalBlockBootDisk (options, BlockBootBuilder::k800KBlocks, disk));
        }
        else
        {
            AssertSucceeded (LinkProgram::BuildUniversalBootDisk (options, disk));
        }

        AssertSucceeded (ActionsLinkDisk::WrapLinkDisk (disk, (size == LinkDiskChoices::Size::Disk35) ? kFile800 : kFile140, file));
        return file;
    }


    //  A 140K saved disk in slot 6, drive 1, booted.
    static void  BootFloppy (TestMachine & machine, const std::vector<Byte> & disk)
    {
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kDiskSlot, 0, "", DiskFormat::Dsk, disk));
        machine.PowerCycle();
        machine.GetRunner().RunCycles (kBootCycles);
    }


    //  The saved disk of a floppy emulator and a serial cable, on a Disk II
    //  or the //c's internal drive, to Ready.
    static void  RunFloppyEmulatorDisk (AppleModel model)
    {
        LinkWizardChecklist                   checklist = MakeCableChecklist (model, LinkWizardChecklist::kDefaultSscSlot, LinkWizardChecklist::kDefaultIIcPort);
        LinkWizardConnectionFields            fields    = MakeFields();
        CassoLinkSettings                     settings;
        std::vector<Byte>                     disk;
        std::unique_ptr<TestMachine>          machine   = MakeMachine (model, LinkWizardChecklist::kDefaultSscSlot);
        std::shared_ptr<InProcessByteStream>  machineEnd;
        std::shared_ptr<InProcessByteStream>  pcEnd;
        Factory                               factory;



        checklist.hasFloppyEmulator = true;
        settings = LinkWizardRoutes::MakeSettings (checklist, fields);
        disk     = MakeSavedDisk (checklist, fields);
        Assert::IsTrue (LinkWizardRoutes::GetDiskSize (checklist, LinkWizardRoute::SaveToDevice) == LinkDiskChoices::Size::Disk525, L"a 140K disk");

        InProcessByteStream::CreatePair (machineEnd, pcEnd);
        AssertSucceeded (machine->GetConnectors().AttachSerialStream (LinkWizardChecklist::kDefaultSscSlot, machineEnd));
        BootFloppy (*machine, disk);

        factory.machine = machine.get();
        factory.serial  = std::make_shared<SteppedByteStream> (*machine, pcEnd);
        AssertStartReachesReady (*machine, factory, settings);
    }


    TEST_METHOD (TheFloppyEmulatorDisk_EndsReady_OnAnApple2eWithACard)
    {
        RunFloppyEmulatorDisk (AppleModel::AppleIIe);
    }


    TEST_METHOD (TheFloppyEmulatorDisk_EndsReady_OnAnApple2c)
    {
        RunFloppyEmulatorDisk (AppleModel::AppleIIc);
    }


    //  The 800K saved disk in a fake file for a block device, booted from
    //  the machine `make` builds with it, then the session over a serial
    //  cable on `port`, to Ready.
    static void  RunBlockDisk (const LinkWizardChecklist & checklist, int port, const std::function<std::unique_ptr<TestMachine> (FakeDiskFileIo &)> & make)
    {
        LinkWizardConnectionFields            fields   = MakeFields();
        CassoLinkSettings                     settings = LinkWizardRoutes::MakeSettings (checklist, fields);
        std::vector<Byte>                     disk     = MakeSavedDisk (checklist, fields);
        FakeDiskFileIo                        io;
        std::unique_ptr<TestMachine>          machine;
        std::shared_ptr<InProcessByteStream>  machineEnd;
        std::shared_ptr<InProcessByteStream>  pcEnd;
        Factory                               factory;



        Assert::IsTrue (LinkWizardRoutes::GetDiskSize (checklist, LinkWizardRoute::SaveToDevice) == LinkDiskChoices::Size::Disk35, L"an 800K disk");
        Assert::AreEqual (BlockBootBuilder::k800KBlocks * BlockBootBuilder::kBlockSize, disk.size(), L"the disk is 800K, in block order");

        io.files[kBlockPath]  = disk;
        io.stamps[kBlockPath] = FileStamp { disk.size(), 1 };

        machine = make (io);
        machine->EnsureVideoTiming();

        InProcessByteStream::CreatePair (machineEnd, pcEnd);
        AssertSucceeded (machine->GetConnectors().AttachSerialStream (port, machineEnd));

        machine->PowerCycle();
        GuestSession::StartFromPowerOn (*machine);
        machine->GetRunner().RunCycles (kBlockBootCycles);

        factory.machine = machine.get();
        factory.serial  = std::make_shared<SteppedByteStream> (*machine, pcEnd);
        AssertStartReachesReady (*machine, factory, settings);
    }


    //  A storage card's 800K block image, booted from a UniDisk 3.5 on a
    //  UniDisk 3.5 interface card in slot 5: no storage card is emulated,
    //  and this is the nearest block device that boots on a //e.
    TEST_METHOD (TheStorageCardDisk_EndsReady_OnAnApple2eWithACard)
    {
        LinkWizardChecklist    checklist = MakeCableChecklist (AppleModel::AppleIIe, LinkWizardChecklist::kDefaultSscSlot, LinkWizardChecklist::kDefaultIIcPort);
        std::filesystem::path  firmware  = RequireSscFirmware();



        checklist.hasStorageCard = true;
        Assert::IsTrue (LinkWizardRoutes::UsesStorageCard (checklist), L"the disk goes to the storage card");

        RunBlockDisk (checklist, LinkWizardChecklist::kDefaultSscSlot, [&firmware] (FakeDiskFileIo & io)
        {
            std::vector<PortConfig>  ports (1);



            ports[0].device = kpszUniDisk35Device;
            ports[0].image  = kBlockPath;

            return std::make_unique<TestMachine> ("Apple2eEnhanced", TestMachine::Slots::Empty, std::vector<TestMachine::BlockCard> { { kLironSlot, kpszLironCardDevice, ports } }, io,
                                                  [&firmware] (MachineConfig & config, MachineBuildServices &) { PlaceCard (config, LinkWizardChecklist::kDefaultSscSlot, firmware); });
        });
    }


    //  A //c Plus with a floppy emulator and only 3.5-inch disks: the 800K
    //  disk in its internal drive.
    TEST_METHOD (TheFloppyEmulatorDisk_EndsReady_OnAnApple2cPlus)
    {
        LinkWizardChecklist  checklist = MakeCableChecklist (AppleModel::AppleIIcPlus, LinkWizardChecklist::kDefaultSscSlot, LinkWizardChecklist::kMaxIIcPort);



        checklist.hasBlank525       = false;
        checklist.hasBlank35        = true;
        checklist.hasFloppyEmulator = true;

        RunBlockDisk (checklist, LinkWizardChecklist::kMaxIIcPort, [] (FakeDiskFileIo & io)
        {
            std::vector<PortConfig>  ports (1);



            ports[0].name   = "internal";
            ports[0].device = kpszApple35DriveDevice;
            ports[0].image  = kBlockPath;

            return std::make_unique<TestMachine> ("Apple2cPlus", ports, io);
        });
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
        std::unique_ptr<TestMachine>          machine   = MakeMachine (model, LinkWizardChecklist::kDefaultSscSlot);
        std::shared_ptr<InProcessByteStream>  machineEnd;
        std::shared_ptr<InProcessByteStream>  port1End;
        std::shared_ptr<InProcessByteStream>  port1Line;
        Modem                                 modem;
        Factory                               factory;
        bool                                  isIIc     = IsIIcFamily (model);



        checklist.hasFloppyEmulator = true;
        settings = LinkWizardRoutes::MakeSettings (checklist, fields);
        disk     = MakeSavedDisk (checklist, fields);

        InProcessByteStream::CreatePair (machineEnd, modem.line);
        AssertSucceeded (machine->GetConnectors().AttachSerialStream (isIIc ? kModemIicPort : LinkWizardChecklist::kDefaultSscSlot, machineEnd));

        if (isIIc)
        {
            InProcessByteStream::CreatePair (port1End, port1Line);
            AssertSucceeded (machine->GetConnectors().AttachSerialStream (kOtherIicPort, port1End));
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


    //  An Uthernet II with a floppy emulator: the saved disk on an enhanced
    //  //e with the card in the checklist's slot, on the fake host network.
    //  The connection is started as the wizard starts it:
    //  CassoLinkConnections::SetWizardLink with MakeSettings, then Start, and
    //  the Boot page's test of the link's session for Ready or Busy.
    static void  RunUthernetDisk (const std::wstring & address, int slot)
    {
        LinkWizardChecklist           checklist;
        LinkWizardConnectionFields    fields;
        CassoLinkSettings             settings;
        std::vector<Byte>             disk;
        FakeHostNetwork               network;
        Factory                       factory;
        InMemoryCassoLinkFolder       folder;
        FakeDiskFileIo                fileIo;
        NetworkAnnouncements          announcements;
        bool                          isReady = false;
        HRESULT                       started = S_OK;



        checklist.model             = AppleModel::AppleIIe;
        checklist.hasUthernet2      = true;
        checklist.uthernet2Slot     = slot;
        checklist.hasFloppyEmulator = true;
        LinkWizardRoutes::ApplyModel (checklist);

        fields.address = address;
        settings       = LinkWizardRoutes::MakeSettings (checklist, fields);
        disk           = MakeSavedDisk (checklist, fields);
        Logger::WriteMessage (std::format ("the connection's address: '{}'\n", settings.address).c_str());
        Assert::IsTrue (settings.transport == LinkTransport::Uthernet, L"MakeSettings returns an Uthernet II connection");

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::AsShipped, [&network, slot] (MachineConfig & config, MachineBuildServices & services)
        {
            std::erase_if (config.slots, [slot] (const SlotConfig & card) { return card.slot == slot && card.device != "uthernet2"; });

            for (SlotConfig & card : config.slots)
            {
                if (card.device == "uthernet2")
                {
                    card.slot    = slot;
                    card.enabled = true;
                }
            }

            services.hostNetwork = &network;
        });

        Assert::IsNotNull (machine.GetRefs().uthernet, L"the card must be installed");
        machine.EnsureVideoTiming();
        BootFloppy (machine, disk);

        factory.machine       = &machine;
        factory.network       = &network;
        announcements.network = &network;

        {
            MachineLoan           loan (machine);
            CassoLinkConnections  connections (factory, folder, fileIo);

            connections.SetAnnouncements (&announcements);
            connections.SetWizardLink (&settings);
            started = connections.Start (settings.name);

            //  A search connects to nothing until an Apple announces itself.
            if (settings.IsSearch())
            {
                Assert::IsTrue (announcements.listening, L"the wizard's search opens the announcement listener");
                DeliverAnnouncements (machine, announcements, connections);
                Assert::IsFalse (announcements.GetAnnounced().empty(), Widen (std::format ("the card announces itself: {}", GetScreen (machine))).c_str());
            }

            isReady = SUCCEEDED (started) && WaitUntil ([&] ()
            {
                CassoLinkSession  * session = connections.GetSession (settings.name);
                LinkState           state   = (session != nullptr) ? session->GetState() : LinkState::Closed;

                return state == LinkState::Ready || state == LinkState::Busy;
            }, kReadyMs);

            connections.SetWizardLink (nullptr);
        }

        Assert::IsTrue (isReady, Widen (std::format ("the wizard's link is Ready ({:08X}, connected to '{}'): {} {}", (uint32_t) started, factory.connectedTo, GetScreen (machine), factory.log.Format())).c_str());
    }


    //  The PC's announcement listener on the fake host network: each
    //  datagram the card sent to the announcement port, read only while the
    //  listener is open. The card's datagrams come from this PC, so each
    //  Apple's address is 127.0.0.1, as Win32LinkAnnouncements stores it.
    struct NetworkAnnouncements : ILinkAnnouncements
    {
        FakeHostNetwork  * network   = nullptr;
        bool               listening = false;
        bool               opened    = false;

        HRESULT  SetListening (bool listen) override
        {
            opened    = opened || listen;
            listening = listen;
            return S_OK;
        }

        std::vector<LinkAnnouncement>  GetAnnounced() const override
        {
            std::vector<LinkAnnouncement>  announced;
            LinkAnnouncement               apple;



            for (const std::shared_ptr<FakeSocketState> & socket : listening ? network->GetSockets() : std::vector<std::shared_ptr<FakeSocketState>>())
            {
                for (const FakeSocketState::Datagram & datagram : socket->sentDatagrams)
                {
                    bool  parsed = datagram.peer.port == LinkProgram::kAnnouncePort && LinkAnnouncement::Parse (datagram.bytes, apple);

                    if (parsed && std::find (announced.begin(), announced.end(), apple) == announced.end())
                    {
                        apple.address = { 127, 0, 0, 1 };
                        announced.push_back (apple);
                    }
                }
            }

            return announced;
        }

        uint32_t  GetChangeCount() const override
        {
            return (uint32_t) GetAnnounced().size();
        }
    };


    //  Runs the machine until the PC's listener has an announcement, as the
    //  explorer's drive poll reads it, and passes the announcements to the
    //  connections. Runs before the session starts, so only this thread runs
    //  the machine, and this thread claims the disk store's token for the run.
    static void  DeliverAnnouncements (TestMachine & machine, NetworkAnnouncements & announcements, CassoLinkConnections & connections)
    {
        ThreadOwnership & ownership = machine.GetDiskStore().GetThreadOwnership();
        uint64_t          spent     = 0;



        ownership.Claim();

        while (announcements.GetAnnounced().empty() && spent < kListenCycles)
        {
            machine.GetRunner().RunCycles (MachineSocketStream::kStepCycles);
            spent += MachineSocketStream::kStepCycles;
        }

        ownership.Release();
        connections.SetAnnounced (announcements.GetAnnounced());
    }


    //  Polls until `done` or `timeoutMs` pass.
    static bool  WaitUntil (const std::function<bool()> & done, DWORD timeoutMs)
    {
        auto  deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds (timeoutMs);



        while (!done() && std::chrono::steady_clock::now() < deadline)
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (kPollMs));
        }

        return done();
    }


    TEST_METHOD (TheUthernetDisk_EndsReady_WithAnAddress)
    {
        RunUthernetDisk (kCardAddress, LinkWizardChecklist::kDefaultUthernetSlot);
    }


    TEST_METHOD (TheUthernetDisk_EndsReady_WithAnAddress_InSlot4)
    {
        RunUthernetDisk (kCardAddress, kOtherSscSlot);
    }


    //  With the address empty, MakeSettings returns a search, and the wizard's
    //  connection reaches the Apple from its announcement.
    TEST_METHOD (TheUthernetDisk_EndsReady_WithNoAddress)
    {
        RunUthernetDisk (std::wstring(), LinkWizardChecklist::kDefaultUthernetSlot);
    }


    //  The connection's drive in slot 6, drive 2, from the tree's entries
    //  the Write page lists, or -1 before the drives are listed.
    static int  FindSecondDrive (const CassoLinkConnections & connections, const std::string & link)
    {
        std::wstring  name  = TextEncoding::NarrowToWide (link);
        int           found = -1;



        for (const LinkTreeEntry & entry : connections.BuildTreeEntries (true))
        {
            for (const LinkTreeEntry::Drive & drive : entry.name == name ? entry.drives : std::vector<LinkTreeEntry::Drive>())
            {
                if (!drive.isBlockDevice && drive.slot == kDiskSlot && drive.drive == 2)
                {
                    found = drive.drive;
                }
            }
        }

        return found;
    }


    //  G. The Write page after the one-time setup on an enhanced //e with a
    //  Super Serial Card: the Setup page's steps typed at DOS 3.3's prompt,
    //  the bootstrap started as CassoLinkManager::StartBootstrap starts it,
    //  the drives probed as the explorer's poll probes them, then the Write
    //  page's write to a blank disk in drive 2, as
    //  CassoLinkDriveManager::StartLinkDiskWrite makes it for the wizard. The
    //  written disk then boots from drive 1 and the wizard's connection
    //  gets to Ready.
    TEST_METHOD (TheWritePage_WritesADiskThatEndsReady_OnAnApple2eWithACard)
    {
        LinkWizardChecklist                    checklist = MakeCableChecklist (AppleModel::AppleIIe, LinkWizardChecklist::kDefaultSscSlot, LinkWizardChecklist::kDefaultIIcPort);
        LinkWizardConnectionFields             fields    = MakeFields();
        CassoLinkSettings                      settings  = LinkWizardRoutes::MakeSettings (checklist, fields);
        std::vector<LinkBootstrapSteps::Step>  steps     = GetWizardSteps (checklist, fields);
        std::unique_ptr<TestMachine>           machine   = MakeMachine (AppleModel::AppleIIe, LinkWizardChecklist::kDefaultSscSlot);
        std::shared_ptr<InProcessByteStream>   machineEnd;
        std::shared_ptr<InProcessByteStream>   pcEnd;
        std::vector<Byte>                      blank (kDiskBytes, 0);
        std::vector<Byte>                      written;
        Factory                                factory;
        InMemoryCassoLinkFolder                folder;
        FakeDiskFileIo                         fileIo;
        InMemoryFileSystem                     fs;
        CassoExplorerBrowser                   browser (fs, fileIo);
        ActionsLinkDisk                        disks (browser);
        ActionsTypes::Outcome                  outcome;
        LinkWriteProgress                      progress;
        std::wstring                           setupError;
        std::atomic<bool>                      noDisk    = false;
        int                                    drive     = -1;
        int                                    lastState = -2;
        bool                                   isReady   = false;
        bool                                   isWritten = false;
        HRESULT                                hr        = S_OK;



        Assert::IsTrue (LinkWizardRoutes::GetDiskKind (checklist) == LinkDiskChoices::Kind::AppleIIBoot, L"the Apple II boot disk");

        InProcessByteStream::CreatePair (machineEnd, pcEnd);
        AssertSucceeded (machine->GetConnectors().AttachSerialStream (LinkWizardChecklist::kDefaultSscSlot, machineEnd));
        ReachPrompt (*machine, true);
        AssertSucceeded (machine->GetDiskStore().MountFromBytes (kDiskSlot, 1, "", DiskFormat::Dsk, blank));

        setupError = TextEncoding::NarrowToWide (FollowSteps (*machine, steps, nullptr));
        Assert::IsTrue (setupError.empty(), setupError.c_str());

        factory.machine = machine.get();
        factory.serial  = std::make_shared<SteppedByteStream> (*machine, pcEnd);

        {
            MachineLoan           loan (*machine);
            CassoLinkConnections  connections (factory, folder, fileIo);

            browser.SetLinks (&connections);
            connections.SetWizardLink (&settings);

            hr = connections.Bootstrap (settings.name, false, [&setupError] (const LinkOperation & operation) -> std::wstring
            {
                setupError = FAILED (operation.result) ? CassoLinkConnectionText::DescribeFailure (operation) : std::wstring();
                return std::wstring();
            });
            AssertSucceeded (hr);

            isReady = WaitUntil ([&] ()
            {
                CassoLinkSession  * session = connections.GetSession (settings.name);

                connections.ProbeDrives();
                connections.RunCompletions();
                drive = FindSecondDrive (connections, settings.name);
                lastState = session != nullptr ? (int) session->GetState() : -1;
                return session != nullptr && session->GetState() == LinkState::Ready && drive > 0;
            }, kReadyMs);

            Assert::IsTrue (isReady, Widen (std::format ("the setup's link is Ready with drive 2 listed ({} state {} drive {}): {} {}", TextEncoding::WideToNarrow (setupError), lastState, drive, GetScreen (*machine), factory.log.Format())).c_str());

            connections.SetQuietWrite (settings.name);
            outcome = disks.SaveLinkToDisk (settings.name, drive, [&noDisk] () { noDisk = true; });
            Assert::IsTrue (outcome.Succeeded(), outcome.message.c_str());

            isWritten = WaitUntil ([&] ()
            {
                connections.RunCompletions();
                progress = connections.GetWriteProgress (settings.name);
                return noDisk || progress.state == LinkWriteProgress::State::Done || progress.state == LinkWriteProgress::State::Failed;
            }, kBootstrapMs);

            connections.SetWizardLink (nullptr);
            browser.SetLinks (nullptr);
        }

        Assert::IsFalse (noDisk.load(), L"the blank disk is in drive 2");
        Assert::IsTrue  (isWritten && progress.state == LinkWriteProgress::State::Done, Widen (std::format ("the Write page's write is done: {}", TextEncoding::WideToNarrow (progress.message))).c_str());

        AssertSucceeded (WozLoader::Serialize (*machine->GetDiskStore().GetImage (kDiskSlot, 1), written));
        machine->GetDiskStore().Eject (kDiskSlot, 1);
        AssertSucceeded (machine->GetDiskStore().MountFromBytes (kDiskSlot, 0, "", DiskFormat::Woz, written));
        machine->PowerCycle();
        machine->GetRunner().RunCycles (kBootCycles);

        AssertStartReachesReady (*machine, factory, settings);
    }
};
