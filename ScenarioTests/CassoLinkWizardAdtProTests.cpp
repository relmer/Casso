#include "Pch.h"

#include "EhmTestHelper.h"
#include "EmulatorLink.h"
#include "FakeDiskFileIo.h"
#include "FixtureProvider.h"
#include "KeystrokeInjector.h"
#include "MachineLoan.h"
#include "MachineTime.h"
#include "TestMachine.h"
#include "TextScreenScraper.h"
#include "CassoExplorer/Actions/ActionsLinkDisk.h"
#include "CassoExplorer/LinkWizard/LinkWizardAdtProPage.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/CassoLinkShimBuilder.h"
#include "CassoExplorer/Model/LinkWizardRoutes.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/EmulatedCassetteAudio.h"
#include "CassoLink/InMemoryCassoLinkFolder.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/SteppedByteStream.h"
#include "CassoLink/Audio/DualCassetteByteStream.h"
#include "Core/MachineConfig.h"
#include "Core/PathResolver.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Machines/Apple2/Common/BlockBootBuilder.h"
#include "Machines/Apple2/Common/Denibblizer.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/SuperSerialCard.h"
#include "NetworkTests/FakeHostNetwork.h"
#include "Seams/IByteStreamFactory.h"
#include "Seams/InProcessByteStream.h"
#include "Seams/UdpServerByteStream.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardAdtProTests
//
//  The CassoLink wizard's ADTPro route against ADTPro 2.1.0's client, booted
//  from ADTPro's disk in an emulated Apple. The PC's side is the wizard's
//  sequence: CassoLinkConnections starts the connection from
//  LinkWizardRoutes::MakeAdtProSettings for the checklist and offers the
//  CassoLink disk under the wizard's file name, made by the code the wizard's
//  disk image comes from. The guest follows the steps the ADTPro page lists:
//  the startup key, Configure with the comms device and baud rate the page
//  prints, Receive, the file name, and drive 2 to write it to.
//
//  The connection's session runs the machine through the stream it reads,
//  and the keys after the session starts are pressed from that stream's
//  reads, so the machine runs on one thread at a time.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkWizardAdtProTests)
{
public:

    static constexpr uint64_t      kClockHz        = 1'020'484;
    static constexpr int           kDiskSlot       = 6;
    static constexpr int           kSscSlot        = 2;
    static constexpr uint64_t      kBootCycles     = 25 * kClockHz;
    static constexpr uint64_t      kMenuCycles     = 6 * kClockHz;
    static constexpr uint64_t      kKeyCycles      = 300'000;
    static constexpr uint64_t      kStrobeCycles   = 2'000'000;
    static constexpr uint64_t      kScanCycles     = 6 * kClockHz;
    static constexpr int           kMaxKeyPresses  = 24;
    static constexpr DWORD         kTransferMs     = 8 * 60 * 1000;
    static constexpr DWORD         kDsrMs          = 15 * 1000;
    static constexpr uint64_t      kQuietMs        = 5 * 1000;
    static constexpr size_t        kFileNameStep   = 2;
    static constexpr DWORD         kAudioMs        = 3 * 60 * 1000;
    static constexpr DWORD         kEthernetMs     = 2 * 60 * 1000;
    static constexpr int           kUthernetSlot   = 3;
    static constexpr uint16_t      kAdtProUdpPort  = 6502;
    static constexpr const char *  kCardAddress    = "192.168.1.60:6502";
    static constexpr const char *  kServerAddress  = "192.168.1.50";
    static constexpr const char *  kEthernetSlot   = "ETHERNET SLOT";
    static constexpr const char *  kServerIp       = "SERVER IP ADDR";
    static constexpr const char *  kConfigureDhcp  = "CONFIGURE DHCP";
    static constexpr DWORD         kReadyMs        = 2 * 60 * 1000;
    static constexpr Byte          kKeyUp          = 0x0B;
    static constexpr Byte          kKeyDown        = 0x0A;
    static constexpr Byte          kKeyRight       = 0x15;
    static constexpr Byte          kKeyReturn      = 0x0D;
    static constexpr const char *  kComPort        = "COM9";
    static constexpr const char *  kCommsDevice    = "COMMS DEVICE";
    static constexpr const char *  kBaudRate       = "BAUD RATE";
    static constexpr const char *  kStartupMenu    = "PLEASE SELECT YOUR CONNECTION TYPE";
    static constexpr const char *  kMainMenu       = "(R)ECEIVE";
    static constexpr const char *  kWaitingForHost = "WAITING FOR HOST REPLY";
    static constexpr const char *  kVolumes        = "VOLUMES CURRENTLY ON-LINE";

    //  Communications mode at 9,600 baud, and the second bank as it ships.
    static constexpr const char *  kCommunicationsSw1 = "off off off on on on on";
    static constexpr const char *  kShippedSw2        = "on on off on off off off";



    static std::wstring  Widen (const std::string & text)
    {
        return TextEncoding::NarrowToWide (text);
    }


    //  The text screen's rows, with each inverse character as the character
    //  it displays. The scraper returns an inverse character as its screen
    //  code plus $40, and ADTPro's screens have no lowercase.
    static std::vector<std::string>  GetRows (TestMachine & machine)
    {
        std::vector<std::string>  rows = TextScreenScraper::Scrape40 (machine.GetMemoryBus(), 0x0400);



        for (std::string & row : rows)
        {
            for (char & ch : row)
            {
                if (ch >= 0x60 && ch <= 0x7F)
                {
                    ch = (char) (ch - 0x40);
                }
            }
        }

        return rows;
    }


    //  Whether a row has an inverse character: the selected entry on
    //  ADTPro's configuration screen.
    static bool  IsRowSelected (TestMachine & machine, int row)
    {
        std::vector<std::string>  rows = TextScreenScraper::Scrape40 (machine.GetMemoryBus(), 0x0400);
        const std::string       & text = rows[(size_t) row];



        return std::any_of (text.begin(), text.end(), [] (char ch) { return ch >= 0x60 && ch <= 0x7F; });
    }


    static std::string  GetScreen (TestMachine & machine)
    {
        std::string  text;



        for (const std::string & row : GetRows (machine))
        {
            text += row + "\n";
        }

        return text;
    }


    static bool  IsShown (TestMachine & machine, const std::string & needle)
    {
        return GetScreen (machine).find (needle) != std::string::npos;
    }


    //  The row with `label`, or -1.
    static int  FindRow (TestMachine & machine, const std::string & label)
    {
        std::vector<std::string>  rows = GetRows (machine);



        for (size_t row = 0; row < rows.size(); row++)
        {
            if (rows[row].find (label) != std::string::npos)
            {
                return (int) row;
            }
        }

        return -1;
    }


    //  The value after `label` on its row, trimmed.
    static std::string  GetValue (TestMachine & machine, const std::string & label)
    {
        int          row   = FindRow (machine, label);
        std::string  value;
        size_t       first = 0;
        size_t       last  = 0;



        if (row < 0)
        {
            return value;
        }

        value = GetRows (machine)[(size_t) row];
        value = value.substr (value.find (label) + label.size());
        first = value.find_first_not_of (' ');
        last  = value.find_last_not_of (' ');

        return (first == std::string::npos) ? std::string() : value.substr (first, last - first + 1);
    }


    static void  PressKey (TestMachine & machine, Byte key)
    {
        AssertSucceeded (KeystrokeInjector::InjectKey (machine, key, kStrobeCycles));
        machine.GetRunner().RunCycles (kKeyCycles);
    }


    static void  Type (TestMachine & machine, const std::string & text)
    {
        for (char ch : text)
        {
            PressKey (machine, (Byte) ch);
        }
    }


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
        int  row     = FindRow (machine, label);
        int  presses = 0;



        Assert::IsTrue (row >= 0, Widen (std::format ("{} is on the configuration screen:\n{}", label, GetScreen (machine))).c_str());

        for (presses = 0; !IsRowSelected (machine, row) && presses < kMaxKeyPresses; presses++)
        {
            PressKey (machine, kKeyDown);
        }

        SetSelectedValue (machine, label, wanted);
    }


    //  The selected entry with `label` on ADTPro's configuration screen
    //  changed with the right arrow until it has the value `wanted`.
    static void  SetSelectedValue (TestMachine & machine, const std::string & label, const std::string & wanted)
    {
        int  row     = FindRow (machine, label);
        int  presses = 0;



        Assert::IsTrue (row >= 0 && IsRowSelected (machine, row), Widen (std::format ("{} is selected:\n{}", label, GetScreen (machine))).c_str());

        for (presses = 0; GetValue (machine, label) != wanted && presses < kMaxKeyPresses; presses++)
        {
            PressKey (machine, kKeyRight);
        }

        Assert::AreEqual (wanted, GetValue (machine, label), Widen (std::format ("{} offers {}:\n{}", label, wanted, GetScreen (machine))).c_str());
    }


    //  An address entry on ADTPro's configuration screen, typed in. An
    //  address entry is drawn with no inverse when selected, so the entry
    //  above it is selected with the down arrow, and then the address entry
    //  with one more. The screen has each part right-aligned in three
    //  columns, so the spaces are removed before the comparison.
    static void  SetIpAddress (TestMachine & machine, const std::string & above, const std::string & label, const std::string & address)
    {
        int          row     = FindRow (machine, above);
        int          presses = 0;
        std::string  shown;



        Assert::IsTrue (row >= 0, Widen (std::format ("{} is on the configuration screen:\n{}", above, GetScreen (machine))).c_str());

        for (presses = 0; !IsRowSelected (machine, row) && presses < kMaxKeyPresses; presses++)
        {
            PressKey (machine, kKeyDown);
        }

        Assert::IsTrue (IsRowSelected (machine, row), Widen (std::format ("{} is selected:\n{}", above, GetScreen (machine))).c_str());

        PressKey (machine, kKeyDown);
        Type (machine, address);

        //  The cursor flashes on the entry's last digit until the next entry
        //  is selected.
        PressKey (machine, kKeyDown);

        shown = GetValue (machine, label);
        std::erase (shown, ' ');
        Assert::AreEqual (address, shown, Widen (std::format ("{} takes {}:\n{}", label, address, GetScreen (machine))).c_str());
    }


    //  The firmware of Apple's Super Serial Card, from the data folder.
    static std::filesystem::path  RequireSscFirmware()
    {
        std::filesystem::path  folder  = PathResolver::GetDataFolder();
        std::filesystem::path  path    = folder / L"Devices" / L"SuperSerialCard" / L"SSC.rom";
        std::error_code        ec;
        std::wstring           message = std::format (L"Apple's Super Serial Card firmware is REQUIRED and was not found in {}. Run scripts/FetchRoms.ps1", folder.wstring());



        Assert::AreEqual<uintmax_t> (2048, std::filesystem::file_size (path, ec), message.c_str());

        return path;
    }


    //  An enhanced //e with the card in slot 2, or a //c with a Disk IIc on
    //  its disk port.
    static std::unique_ptr<TestMachine>  MakeSerialMachine (AppleModel model)
    {
        std::filesystem::path         firmware;
        std::unique_ptr<TestMachine>  machine;



        if (model == AppleModel::AppleIIc)
        {
            machine = std::make_unique<TestMachine> ("Apple2c", [] (MachineConfig & config)
            {
                for (PortConfig & port : config.ports)
                {
                    if (port.name == "disk")
                    {
                        port.device = kpszDiskIicDevice;
                    }
                }
            });
        }
        else
        {
            firmware = RequireSscFirmware();
            machine  = std::make_unique<TestMachine> ("Apple2eEnhanced", [firmware] (MachineConfig & config)
            {
                for (SlotConfig & slot : config.slots)
                {
                    if (slot.device == kpszSuperSerialCardDevice)
                    {
                        slot.slot           = kSscSlot;
                        slot.enabled        = true;
                        slot.firmwarePath   = firmware.string();
                        slot.firmwareStatus = SlotFirmwareStatus::Present;
                        slot.switchesSw1    = kCommunicationsSw1;
                        slot.switchesSw2    = kShippedSw2;
                        slot.ports.clear();
                    }
                }
            });
        }

        machine->EnsureVideoTiming();

        return machine;
    }


    //  The checklist of a serial cable: an enhanced //e with the card in
    //  slot 2, or a //c on `iicPort`, a null-modem cable, ADTPro's disk and
    //  a blank disk.
    static LinkWizardChecklist  MakeSerialChecklist (AppleModel model, int iicPort)
    {
        LinkWizardChecklist  checklist;



        checklist.model              = model;
        checklist.hasSuperSerialCard = model == AppleModel::AppleIIe;
        checklist.sscSlot            = kSscSlot;
        checklist.iicPort            = iicPort;
        checklist.hasNullModemCable  = true;
        checklist.hasAdtProDisk      = true;
        checklist.hasBlank525        = true;

        LinkWizardRoutes::ApplyModel (checklist);
        return checklist;
    }


    //  The connection page with the PC's one COM port and Any chosen.
    static LinkWizardConnectionFields  MakeSerialFields()
    {
        LinkWizardConnectionFields  fields;



        fields.comPorts     = { Widen (kComPort) };
        fields.comPortIndex = 0;
        return fields;
    }


    //  The disk the wizard offers, as ActionsLinkDisk::MakeLinkDiskImage
    //  makes it for every model but the Apple ///: the universal boot disk
    //  for the link's settings, wrapped for the file's extension.
    static std::vector<Byte>  MakeOfferedDisk (const LinkWizardChecklist & checklist, const LinkWizardConnectionFields & fields, const std::wstring & fileName)
    {
        LinkDiskChoices::Size  size    = LinkWizardRoutes::GetDiskSize (checklist, LinkWizardRoute::AdtPro);
        LinkShimOptions        options = CassoLinkShimBuilder::MakeShimOptions (CassoLinkShimBuilder::GetPcName(), LinkWizardRoutes::MakeSettings (checklist, fields));
        std::vector<Byte>      disk;
        std::vector<Byte>      file;
        std::wstring           lower   = fileName;



        std::transform (lower.begin(), lower.end(), lower.begin(), [] (wchar_t c) { return (wchar_t) towlower (c); });

        if (size == LinkDiskChoices::Size::Disk35)
        {
            AssertSucceeded (LinkProgram::BuildUniversalBlockBootDisk (options, BlockBootBuilder::k800KBlocks, disk));
        }
        else
        {
            AssertSucceeded (LinkProgram::BuildUniversalBootDisk (options, disk));
        }

        AssertSucceeded (ActionsLinkDisk::WrapLinkDisk (disk, lower, file));
        return file;
    }


    //  The keys pressed from the session's reads: each step's keys once its
    //  text is on the screen. A step's failure text ends the script, since an
    //  assert off the test's thread would end the run. The screen, the
    //  screens each step acted on, and the failure are copied for the test's
    //  thread.
    struct GuestScript
    {
        struct Step
        {
            std::string                                    needle;
            std::function<std::string (TestMachine &)>     act;
        };

        TestMachine                * machine = nullptr;
        std::vector<Step>            steps;
        size_t                       next    = 0;
        mutable std::mutex           lock;
        std::string                  screen;
        std::string                  log;
        std::string                  failure;
        std::vector<uint64_t>        stepMs;            // the machine's time at the end of each step
        uint64_t                     readMs  = 0;       // the machine's time at the latest read

        void  OnRead()
        {
            std::string  now     = GetScreen (*machine);
            bool         acted   = failure.empty() && next < steps.size() && now.find (steps[next].needle) != std::string::npos;
            std::string  problem;



            if (acted)
            {
                problem = steps[next].act (*machine);
                next++;
            }

            std::lock_guard<std::mutex>  guard (lock);

            if (acted)
            {
                log += std::format ("---- step {}, at {}:\n{}", next, steps[next - 1].needle, now);
                stepMs.push_back (MachineTime::GetMs (*machine));
            }

            if (!problem.empty())
            {
                failure = problem;
            }

            screen = GetScreen (*machine);
            readMs = MachineTime::GetMs (*machine);
        }

        //  The machine's time from the end of step `count`, counted from one,
        //  to the latest read, or 0 before that step.
        uint64_t  GetMsSinceStep (size_t count) const
        {
            std::lock_guard<std::mutex>  guard (lock);

            return (stepMs.size() < count) ? 0 : readMs - stepMs[count - 1];
        }

        std::string  GetScreenCopy() const
        {
            std::lock_guard<std::mutex>  guard (lock);

            return screen;
        }

        std::string  GetLogCopy() const
        {
            std::lock_guard<std::mutex>  guard (lock);

            return log;
        }

        std::string  GetFailureCopy() const
        {
            std::lock_guard<std::mutex>  guard (lock);

            return failure;
        }

        //  The latest bytes the session read from the Apple and wrote to it.
        std::vector<Byte>  fromApple;
        std::vector<Byte>  toApple;

        static void  Append (std::vector<Byte> & latest, const Byte * data, size_t count)
        {
            static constexpr size_t  kLatest = 32;

            latest.insert (latest.end(), data, data + count);

            if (latest.size() > kLatest)
            {
                latest.erase (latest.begin(), latest.end() - (ptrdiff_t) kLatest);
            }
        }

        void  OnBytes (bool fromTheApple, const Byte * data, size_t count)
        {
            std::lock_guard<std::mutex>  guard (lock);

            Append (fromTheApple ? fromApple : toApple, data, count);
        }

        std::string  GetLineCopy() const
        {
            std::lock_guard<std::mutex>  guard (lock);
            std::string                  text = "from the Apple:";

            for (Byte b : fromApple)
            {
                text += std::format (" {:02X}", b);
            }

            text += "\nto the Apple:";

            for (Byte b : toApple)
            {
                text += std::format (" {:02X}", b);
            }

            return text + "\n";
        }
    };


    //  A stream that calls the script after each read and runs the machine
    //  for a pause, over the stream a connection opens. A close does not
    //  close the in-process line, as closing a COM port does not unplug the
    //  cable, so a port search that closes the port can open it again.
    struct ScriptedStream : IByteStream
    {
        std::shared_ptr<IByteStream>    inner;
        TestMachine                   * machine = nullptr;
        GuestScript                   * script  = nullptr;

        HRESULT  Write (const Byte * data, size_t count) override
        {
            if (script != nullptr)
            {
                script->OnBytes (false, data, count);
            }

            return inner->Write (data, count);
        }

        size_t    GetReadableCount() override                     { return inner->GetReadableCount(); }
        bool      IsClosed() const override                       { return inner->IsClosed(); }
        void      Close() override                                { }
        uint64_t  GetTickMs() override                            { return inner->GetTickMs(); }
        void      Pause (uint64_t microseconds) override          { machine->GetRunner().RunCycles (microseconds * kClockHz / 1'000'000); }

        HRESULT  Read (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override
        {
            HRESULT  hr = inner->Read (buffer, capacity, timeoutMs, outRead);



            if (script != nullptr)
            {
                script->OnBytes (true, buffer, outRead);
                script->OnRead();
            }

            return hr;
        }
    };


    //  ADTPro's server on Ethernet, as the session opens it: a real
    //  UdpServerByteStream bound to kAdtProUdpPort on the fake host network
    //  the emulated Uthernet II's NAT sends from. Each read and write runs a
    //  pump that moves the NAT's datagrams to that port into the listener,
    //  with the NAT socket's endpoint as the sender, and the listener's
    //  replies back into the NAT socket, from the address the guest sent to.
    //  A read with nothing waiting runs the machine a frame at a time until a
    //  datagram arrives or the timeout's cycles pass. Every datagram either
    //  way is listed in `trace`, one line each, as the capture fixtures are.
    struct PumpedUdpStream : IByteStream
    {
        TestMachine                           * machine  = nullptr;
        FakeHostNetwork                       * network  = nullptr;
        std::string                           * trace    = nullptr;
        std::unique_ptr<UdpServerByteStream>    listener;
        std::map<uint16_t, HostEndpoint>        servers;   // by NAT port, the address the guest sent to
        size_t                                  index    = 0;

        void  Note (char mark, const std::vector<Byte> & bytes)
        {
            *trace += std::format ("{} udp {}", index++, mark);

            for (Byte b : bytes)
            {
                *trace += std::format (" {:02X}", b);
            }

            *trace += "\n";
        }

        void  Pump()
        {
            std::shared_ptr<FakeSocketState>  bound = network->FindBound (HostSocketKind::Udp, kAdtProUdpPort);



            if (!bound)
            {
                return;
            }

            for (const std::shared_ptr<FakeSocketState> & state : network->GetSockets())
            {
                if (state == bound)
                {
                    continue;
                }

                for (const FakeSocketState::Datagram & datagram : state->sentDatagrams)
                {
                    if (datagram.peer.port == kAdtProUdpPort)
                    {
                        servers[state->local.port] = datagram.peer;
                        Note ('>', datagram.bytes);
                        bound->inboundDatagrams.push_back ({ state->local, datagram.bytes });
                    }
                }

                std::erase_if (state->sentDatagrams, [] (const FakeSocketState::Datagram & datagram) { return datagram.peer.port == kAdtProUdpPort; });
            }

            for (const FakeSocketState::Datagram & datagram : bound->sentDatagrams)
            {
                for (const std::shared_ptr<FakeSocketState> & state : network->GetSockets())
                {
                    if (state != bound && !state->destroyed && state->local.port == datagram.peer.port && servers.contains (datagram.peer.port))
                    {
                        Note ('<', datagram.bytes);
                        state->inboundDatagrams.push_back ({ servers[datagram.peer.port], datagram.bytes });
                    }
                }
            }

            bound->sentDatagrams.clear();
        }

        HRESULT  Read (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override
        {
            HRESULT   hr     = S_OK;
            uint64_t  budget = (uint64_t) ((double) timeoutMs * CassoLinkHost::kCpuCyclesPerMs);
            uint64_t  spent  = 0;



            Pump();
            hr = listener->Read (buffer, capacity, 0, outRead);

            while (SUCCEEDED (hr) && outRead == 0 && spent < budget)
            {
                machine->GetRunner().RunCycles (SteppedByteStream::kStepCycles);
                spent += SteppedByteStream::kStepCycles;
                Pump();
                hr = listener->Read (buffer, capacity, 0, outRead);
            }

            return hr;
        }

        HRESULT  Write (const Byte * data, size_t count) override
        {
            HRESULT  hr = listener->Write (data, count);



            Pump();
            return hr;
        }

        size_t  GetReadableCount() override { Pump(); return listener->GetReadableCount(); }
        bool    IsClosed() const override   { return listener->IsClosed(); }
        void    Close() override            { listener->Close(); }
    };


    //  The PC's COM port, sound devices and UDP: the machine's serial line
    //  through a SteppedByteStream, its cassette ports through the stream
    //  Win32ByteStreamFactory::OpenCassette opens, and its Uthernet II
    //  through a PumpedUdpStream.
    struct Factory : IByteStreamFactory
    {
        TestMachine                         * machine = nullptr;
        GuestScript                         * script  = nullptr;
        FakeHostNetwork                     * network = nullptr;
        std::shared_ptr<InProcessByteStream>  pcEnd;
        uint16_t                              udpPort = 0;
        std::string                           udpTrace;

        HRESULT  OpenUdpServer (uint16_t port, std::unique_ptr<IByteStream> & outStream) override
        {
            HRESULT  hr     = S_OK;
            auto     stream = std::make_shared<PumpedUdpStream>();



            MachineLoan::ClaimForThisThread (*machine);

            udpPort         = port;
            stream->machine = machine;
            stream->network = network;
            stream->trace   = &udpTrace;

            hr = UdpServerByteStream::Open (*network, nullptr, port, stream->listener);

            if (SUCCEEDED (hr))
            {
                outStream = Wrap (stream);
            }

            return hr;
        }

        HRESULT  ListComPorts (std::vector<std::wstring> & outPorts) override                                { outPorts = { Widen (kComPort) }; return S_OK; }
        HRESULT  ListenTcp    (uint16_t, LinkTransport, std::unique_ptr<IByteStream> &) override           { return E_NOTIMPL; }
        HRESULT  ConnectTcp   (const std::string &, uint16_t, std::unique_ptr<IByteStream> &) override     { return E_NOTIMPL; }

        std::unique_ptr<IByteStream>  Wrap (std::shared_ptr<IByteStream> inner)
        {
            auto  wrapped = std::make_unique<ScriptedStream>();



            wrapped->inner   = std::move (inner);
            wrapped->machine = machine;
            wrapped->script  = script;
            return wrapped;
        }

        HRESULT  OpenComPort (const std::wstring &, const ComSettings &, std::unique_ptr<IByteStream> & outStream) override
        {
            MachineLoan::ClaimForThisThread (*machine);
            outStream = Wrap (std::make_shared<SteppedByteStream> (*machine, pcEnd));
            return S_OK;
        }

        HRESULT  OpenCassette (const std::wstring &, const std::wstring &, std::unique_ptr<IByteStream> & outStream) override
        {
            MachineLoan::ClaimForThisThread (*machine);
            outStream = Wrap (std::make_shared<DualCassetteByteStream> (std::make_shared<EmulatedCassetteAudio> (*machine)));
            return S_OK;
        }
    };


    //  ADTPro's disk in drive 1 and a blank disk in drive 2, booted to the
    //  startup menu.
    static void  BootAdtPro (TestMachine & machine)
    {
        FixtureProvider       fixtures;
        std::vector<uint8_t>  bytes;
        std::vector<Byte>     adtPro;
        std::vector<Byte>     blank (NibbleFormat::kImageByteSize, 0);



        AssertSucceeded (fixtures.OpenFixture ("CassoLink/ADTPRO-2.1.0.DSK", bytes));
        adtPro.assign (bytes.begin(), bytes.end());

        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kDiskSlot, 0, "", DiskFormat::Dsk, adtPro));
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kDiskSlot, 1, "", DiskFormat::Dsk, blank));

        machine.PowerCycle();
        machine.GetRunner().RunCycles (kBootCycles);
    }


    //  The ADTPro page's steps for the checklist, as the page lists them.
    static std::vector<std::string>  GetPageSteps (const LinkWizardChecklist & checklist, DWORD baud, const std::vector<std::wstring> & addresses)
    {
        LinkDiskChoices::Size      size     = LinkWizardRoutes::GetDiskSize (checklist, LinkWizardRoute::AdtPro);
        std::wstring               fileName = (size == LinkDiskChoices::Size::Disk35) ? LinkWizardAdtProPage::kpszFile800 : LinkWizardAdtProPage::kpszFile140;
        std::vector<std::string>   steps;



        for (const std::wstring & step : LinkWizardAdtProPage::GetSteps (checklist, LinkWizardRoutes::GetAdtProMedium (checklist), baud, addresses, fileName))
        {
            steps.push_back (TextEncoding::WideToNarrow (step));
            Logger::WriteMessage (("the page's step: " + steps.back() + "\n").c_str());
        }

        return steps;
    }


    //  The next step with `text`, at or after `ioNext`, which moves past it:
    //  the steps are followed in the page's order.
    static std::string  TakeStep (const std::vector<std::string> & steps, size_t & ioNext, const std::string & text)
    {
        size_t  at = ioNext;



        while (at < steps.size() && steps[at].find (text) == std::string::npos)
        {
            at++;
        }

        Assert::IsTrue (at < steps.size(), Widen (std::format ("a step after step {} has \"{}\"", ioNext, text)).c_str());

        ioNext = at + 1;
        return steps[at];
    }


    //  The key a step presses: the letter after "press ".
    static std::string  GetStepKey (const std::string & step)
    {
        size_t  at = step.find ("ress ");



        Assert::IsTrue (at != std::string::npos && at + 5 < step.size(), Widen ("a key in the step: " + step).c_str());

        return step.substr (at + 5, 1);
    }


    //  The startup key the page's step lists, from ADTPro's startup menu to
    //  its main menu.
    static void  PressStartupKey (TestMachine & machine, const std::vector<std::string> & steps, size_t & ioNext)
    {
        std::string  key = GetStepKey (TakeStep (steps, ioNext, "At ADTPro's startup menu, press "));



        Assert::IsTrue (IsShown (machine, kStartupMenu), Widen ("ADTPro's startup menu:\n" + GetScreen (machine)).c_str());
        Type (machine, key);
        machine.GetRunner().RunCycles (kMenuCycles);
        Assert::IsTrue (IsShown (machine, kMainMenu), Widen ("ADTPro's main menu:\n" + GetScreen (machine)).c_str());
    }


    //  The Configure key the page's step lists, from the main menu to the
    //  configuration screen.
    static void  PressConfigureKey (TestMachine & machine, const std::vector<std::string> & steps, size_t & ioNext)
    {
        Type (machine, GetStepKey (TakeStep (steps, ioNext, "to choose Configure.")));
        Assert::IsTrue (IsShown (machine, "CONFIGURE ADTPRO PARAMETERS"), Widen ("the configuration screen:\n" + GetScreen (machine)).c_str());
    }


    //  Return, which the page's step lists for going back to the main menu.
    static void  PressBackToMenu (TestMachine & machine, const std::vector<std::string> & steps, size_t & ioNext)
    {
        TakeStep (steps, ioNext, "Press Return to go back to ADTPro's menu.");
        PressKey (machine, kKeyReturn);
        Assert::IsTrue (IsShown (machine, kMainMenu), Widen ("the main menu after Configure:\n" + GetScreen (machine)).c_str());
    }


    //  The page's serial steps up to Receive: the startup key, Configure,
    //  COMMS DEVICE and BAUD RATE as the steps list them, and Return.
    static void  ConfigureSerial (TestMachine & machine, const LinkWizardChecklist & checklist, DWORD baud)
    {
        std::vector<std::string>  steps  = GetPageSteps (checklist, baud, {});
        size_t                    next   = 0;
        std::string               device =TextEncoding::WideToNarrow (LinkWizardAdtProPage::GetCommsDevice (checklist));



        TakeStep (steps, next, "Boot your ADTPro disk");
        PressStartupKey   (machine, steps, next);
        PressConfigureKey (machine, steps, next);

        TakeStep (steps, next, "Use the arrow keys to set COMMS DEVICE to " + device + ".");
        SetConfigValue (machine, kCommsDevice, GetScreenDevice (checklist));

        TakeStep (steps, next, std::format ("Set BAUD RATE to {}.", baud));
        SetConfigValue (machine, kBaudRate, std::to_string (baud));

        PressBackToMenu (machine, steps, next);
    }


    //  The page's steps from Receive on: its key, the file name and Return,
    //  then drive 2 in ADTPro's volume list, which appears once the PC
    //  replies. The list is drawn as the drives are scanned, and keys are
    //  read once it is whole.
    static void  AddReceiveSteps (GuestScript & script, const std::vector<std::string> & steps, const std::string & fileName)
    {
        size_t       next    = 0;
        std::string  receive = GetStepKey (TakeStep (steps, next, "to choose Receive."));



        TakeStep (steps, next, "Type " + fileName + ", and press Return.");
        TakeStep (steps, next, "ADTPro lists your drives. Select the drive with your blank disk, and press Return.");

        script.steps.push_back ({ kMainMenu,   [receive] (TestMachine & m) { return TypeFromRead (m, receive); } });
        script.steps.push_back ({ "FILENAME:", [fileName] (TestMachine & m) { return TypeFromRead (m, fileName + "\r"); } });
        script.steps.push_back ({ kVolumes,    [] (TestMachine & m) { m.GetRunner().RunCycles (kScanCycles); return PickDrive2 (m); } });
    }


    //  Keys typed from a session's read, with the failure's text, or empty.
    static std::string  TypeFromRead (TestMachine & machine, const std::string & text)
    {
        HRESULT  hr = S_OK;



        for (char ch : text)
        {
            hr = KeystrokeInjector::InjectKey (machine, (Byte) ch, kStrobeCycles);

            if (FAILED (hr))
            {
                return std::format ("the key {:02X} was not read:\n{}", (Byte) ch, GetScreen (machine));
            }

            machine.GetRunner().RunCycles (kKeyCycles);
        }

        return std::string();
    }


    //  Slot 6, drive 2 in ADTPro's volume list, selected with the down arrow,
    //  and Return. Returns the failure's text, or empty.
    static std::string  PickDrive2 (TestMachine & machine)
    {
        int          row     = FindRow (machine, "  6     2  ");
        int          presses = 0;
        std::string  failure;



        if (row < 0)
        {
            return "slot 6, drive 2 is not in the volume list:\n" + GetScreen (machine);
        }

        for (presses = 0; failure.empty() && !IsRowSelected (machine, row) && presses < kMaxKeyPresses; presses++)
        {
            failure = TypeFromRead (machine, std::string (1, (char) kKeyDown));
        }

        if (failure.empty() && !IsRowSelected (machine, row))
        {
            failure = "slot 6, drive 2 could not be selected:\n" + GetScreen (machine);
        }

        if (failure.empty())
        {
            failure = TypeFromRead (machine, std::string (1, (char) kKeyReturn));
        }

        return failure;
    }


    static std::vector<Byte>  ReadDrive2 (TestMachine & machine)
    {
        std::vector<Byte>  image;



        AssertSucceeded (Denibblizer::Denibblize (*machine.GetDiskStore().GetImage (kDiskSlot, 1), DiskFormat::Dsk, image));
        return image;
    }



    //  An offer's outcome: the offered image, drive 2's disk, the progress
    //  and screen at the end, a script step's failure, the latest bytes each
    //  way on the line, and the machine's time after the file name was typed.
    struct OfferRun
    {
        std::vector<Byte>  offered;
        std::vector<Byte>  received;
        LinkOfferProgress  progress;
        std::string        screen;
        std::string        failure;
        std::string        line;
        size_t             stepsTaken = 0;
        uint64_t           quietMs    = 0;
        bool               isDone     = false;
    };

    //  The wizard's ADTPro page on a serial cable, with the connection's
    //  transport as MakeAdtProSettings returns it or, for `transport`, as
    //  given. With `isDsrReady` clear, the port's DSR input reads not ready
    //  after ADTPro boots, as on a real //c's port 1, and CTS and DCD read
    //  ready. `quietMs` is RunOffer's.
    static OfferRun  RunSerialOffer (AppleModel model, int iicPort, std::optional<LinkTransport> transport, DWORD timeoutMs, bool isDsrReady = true, uint64_t quietMs = 0)
    {
        LinkWizardChecklist                   checklist = MakeSerialChecklist (model, iicPort);
        LinkWizardConnectionFields            fields    = MakeSerialFields();
        CassoLinkSettings                     settings  = LinkWizardRoutes::MakeAdtProSettings (checklist, fields);
        int                                   port      = (model == AppleModel::AppleIIc) ? iicPort : kSscSlot;
        std::unique_ptr<TestMachine>          machine   = MakeSerialMachine (model);
        std::shared_ptr<InProcessByteStream>  machineEnd;
        Factory                               factory;



        Assert::IsTrue (settings.transport == LinkTransport::AdtProServer, L"MakeAdtProSettings returns an ADTPro-compatible server for a serial cable");
        Assert::AreEqual (std::string (kComPort), settings.port, L"the PC's one COM port");

        if (transport.has_value())
        {
            settings.transport = *transport;
        }

        InProcessByteStream::CreatePair (machineEnd, factory.pcEnd);
        AssertSucceeded (machine->GetConnectors().AttachSerialStream (port, machineEnd));

        BootAdtPro (*machine);

        if (!isDsrReady)
        {
            machine->GetRefs().serialChips[(size_t) (port - 1)]->SetModemInputs (true, false, true);
        }

        ConfigureSerial (*machine, checklist, settings.baud);

        return RunOffer (*machine, factory, checklist, fields, settings, timeoutMs, quietMs);
    }


    //  The ADTPro page's offer on the connection `settings` opens, and the
    //  guest's Receive of the wizard's file name to drive 2, from ADTPro's
    //  main menu. For a guest that sends nothing, `quietMs` is the machine's
    //  time after the file name is typed at which the run ends. With 0 the
    //  run ends at the transfer's end or the timeout.
    static OfferRun  RunOffer (
        TestMachine                       & machine,
        Factory                           & factory,
        const LinkWizardChecklist         & checklist,
        const LinkWizardConnectionFields  & fields,
        const CassoLinkSettings           & settings,
        DWORD                               timeoutMs,
        uint64_t                            quietMs = 0)
    {
        LinkDiskChoices::Size    size     = LinkWizardRoutes::GetDiskSize (checklist, LinkWizardRoute::AdtPro);
        std::wstring             fileName = (size == LinkDiskChoices::Size::Disk35) ? LinkWizardAdtProPage::kpszFile800 : LinkWizardAdtProPage::kpszFile140;
        GuestScript              script;
        InMemoryCassoLinkFolder  folder;
        FakeDiskFileIo           fileIo;
        OfferRun                 run;



        script.machine  = &machine;
        factory.machine = &machine;
        factory.script  = &script;
        AddReceiveSteps (script, GetPageSteps (checklist, settings.baud, {}), TextEncoding::WideToNarrow (fileName));

        run.offered = MakeOfferedDisk (checklist, fields, fileName);

        {
            MachineLoan           loan (machine);
            CassoLinkConnections  connections (factory, folder, fileIo);

            auto  isReceived = [&] ()
            {
                return connections.GetOfferProgress (settings.name).isDone && script.GetScreenCopy().find ("COMPLETE") != std::string::npos;
            };

            connections.SetWizardLink (&settings);
            AssertSucceeded (connections.Start (settings.name));
            AssertSucceeded (connections.OfferDisk (settings.name, TextEncoding::WideToNarrow (fileName), run.offered));

            MachineTime::WaitUntil (machine, [&] ()
            {
                bool  isQuietOver = quietMs > 0 && script.GetMsSinceStep (kFileNameStep) >= quietMs;

                return isReceived() || isQuietOver || !script.GetFailureCopy().empty();
            }, timeoutMs);

            run.failure  = script.GetFailureCopy();
            run.line     = script.GetLineCopy();
            run.quietMs  = script.GetMsSinceStep (kFileNameStep);
            run.isDone   = isReceived() && run.failure.empty();
            run.progress = connections.GetOfferProgress (settings.name);
            connections.SetWizardLink (nullptr);
        }

        run.stepsTaken = script.next;

        Logger::WriteMessage (script.GetLogCopy().c_str());
        run.screen   = GetScreen (machine);
        run.received = ReadDrive2 (machine);
        return run;
    }


    //  The received disk booted in a fresh machine of the model, with a
    //  serial session from MakeSettings, as the wizard's Boot page opens.
    static void  AssertReceivedDiskConnects (AppleModel model, int iicPort, const std::vector<Byte> & disk)
    {
        LinkWizardChecklist                   checklist = MakeSerialChecklist (model, iicPort);
        CassoLinkSettings                     settings  = LinkWizardRoutes::MakeSettings (checklist, MakeSerialFields());
        int                                   port      = (model == AppleModel::AppleIIc) ? iicPort : kSscSlot;
        std::unique_ptr<TestMachine>          machine   = MakeSerialMachine (model);
        std::shared_ptr<InProcessByteStream>  machineEnd;
        Factory                               factory;
        InMemoryCassoLinkFolder               folder;
        FakeDiskFileIo                        fileIo;
        EmulatorLink::Sink                    sink;
        bool                                  isReady   = false;



        Assert::IsTrue (settings.transport == LinkTransport::Serial, L"MakeSettings returns a serial connection");

        InProcessByteStream::CreatePair (machineEnd, factory.pcEnd);
        AssertSucceeded (machine->GetConnectors().AttachSerialStream (port, machineEnd));
        AssertSucceeded (machine->GetDiskStore().MountFromBytes (kDiskSlot, 0, "", DiskFormat::Dsk, disk));
        machine->PowerCycle();
        machine->GetRunner().RunCycles (kBootCycles);

        factory.machine = machine.get();

        {
            MachineLoan                        loan (*machine);
            std::unique_ptr<CassoLinkSession>  session = std::make_unique<CassoLinkSession> (factory, folder, fileIo, sink);

            AssertSucceeded (session->Start (settings));

            isReady = sink.WaitForState (LinkState::Ready, kReadyMs);
        }

        Assert::IsTrue (isReady, Widen ("the received disk boots and its link is ready:\n" + GetScreen (*machine)).c_str());
    }


    static void  AssertSerialRoute (AppleModel model, int iicPort)
    {
        OfferRun  run = RunSerialOffer (model, iicPort, std::nullopt, kTransferMs);



        Assert::IsTrue (run.failure.empty(), Widen (run.failure).c_str());
        Assert::IsTrue (run.isDone, Widen (std::format ("ADTPro receives the disk ({} of {} blocks):\n{}{}", run.progress.blocksSent, run.progress.totalBlocks, run.screen, run.line)).c_str());
        Assert::IsTrue (run.received == run.offered, L"drive 2 has the offered image");

        AssertReceivedDiskConnects (model, iicPort, run.received);
    }


    TEST_METHOD (TheSerialRoute_SendsTheDisk_ToAnApple2eWithASuperSerialCard)
    {
        AssertSerialRoute (AppleModel::AppleIIe, LinkWizardChecklist::kDefaultIIcPort);
    }


    TEST_METHOD (TheSerialRoute_SendsTheDisk_ToAnApple2cOnPort2)
    {
        AssertSerialRoute (AppleModel::AppleIIc, LinkWizardChecklist::kMaxIIcPort);
    }


    TEST_METHOD (TheSerialRoute_SendsTheDisk_ToAnApple2cOnPort1)
    {
        AssertSerialRoute (AppleModel::AppleIIc, LinkWizardChecklist::kMinIIcPort);
    }


    //  A real //c's port 1 reads DSR not ready whatever the PC does, and
    //  ADTPro's send routine waits for DSR, so ADTPro sends nothing after the
    //  file name. With DSR ready it sends its request right after the Return
    //  that ends the file name, so kQuietMs of the machine's time after that
    //  with no byte is a client that sends nothing. The ADTPro page then has
    //  the line for nothing arrived and the DSR hint.
    TEST_METHOD (TheSerialRoute_SendsNothing_ToAnApple2cOnPort1WithDsrNotReady)
    {
        LinkWizardChecklist  checklist = MakeSerialChecklist (AppleModel::AppleIIc, LinkWizardChecklist::kMinIIcPort);
        LinkWizardMedium     medium    = LinkWizardRoutes::GetAdtProMedium (checklist);
        OfferRun             run       = RunSerialOffer (AppleModel::AppleIIc, LinkWizardChecklist::kMinIIcPort, std::nullopt, kDsrMs, false, kQuietMs);



        Logger::WriteMessage (("the Apple's screen at the end:\n" + run.screen).c_str());
        Logger::WriteMessage (run.line.c_str());

        Assert::IsTrue (run.failure.empty(), Widen (run.failure).c_str());
        Assert::IsTrue (run.stepsTaken >= kFileNameStep, Widen (std::format ("the file name and Return are typed ({} steps):\n{}", run.stepsTaken, run.screen)).c_str());
        Assert::IsTrue (run.quietMs >= kQuietMs, std::format (L"the machine ran for {} ms after the file name", run.quietMs).c_str());
        Assert::IsTrue (run.screen.find (kWaitingForHost) != std::string::npos, Widen ("ADTPro is at its request to the PC:\n" + run.screen).c_str());
        Assert::IsFalse (run.isDone, L"no transfer");
        Assert::AreEqual<uint64_t> (0, (uint64_t) run.progress.bytesReceived, L"no byte from the Apple");
        Assert::AreEqual<uint64_t> (0, (uint64_t) run.progress.requestsReceived, L"no request from ADTPro");
        Assert::AreEqual (LinkWizardAdtProPage::kpszNothingYet, LinkWizardAdtProPage::DescribeObserved (medium, run.progress, LinkWizardAdtProPage::kpszFile140).c_str());
        Assert::AreEqual (LinkWizardAdtProPage::kpszDsrHint, LinkWizardAdtProPage::GetDsrHint (checklist, medium, run.progress).c_str());
    }


    //  An audio cable: ADTPro's audio client's Receive against the cassette
    //  connection MakeAdtProSettings returns, on the stream
    //  Win32ByteStreamFactory::OpenCassette opens. A cassette session serves
    //  both clients.
    TEST_METHOD (TheAudioRoute_SendsTheDisk_ToAnApple2e)
    {
        LinkWizardChecklist         checklist;
        LinkWizardConnectionFields  fields;
        CassoLinkSettings           settings;
        TestMachine                 machine ("Apple2e");
        Factory                     factory;
        OfferRun                    run;
        std::vector<std::string>    steps;
        size_t                      next = 0;



        checklist.model         = AppleModel::AppleIIe;
        checklist.hasAudioCable = true;
        checklist.hasAdtProDisk = true;
        checklist.hasBlank525   = true;
        LinkWizardRoutes::ApplyModel (checklist);

        settings = LinkWizardRoutes::MakeAdtProSettings (checklist, fields);
        Assert::IsTrue (settings.transport == LinkTransport::Cassette, L"MakeAdtProSettings returns a cassette connection for an audio cable");

        steps = GetPageSteps (checklist, settings.baud, {});
        Assert::IsFalse (std::any_of (steps.begin(), steps.end(), [] (const std::string & step) { return step.find ("Configure") != std::string::npos; }), L"nothing to configure for an audio cable");

        machine.EnsureVideoTiming();
        BootAdtPro (machine);

        TakeStep (steps, next, "Boot your ADTPro disk");
        PressStartupKey (machine, steps, next);

        run =RunOffer (machine, factory, checklist, fields, settings, kAudioMs);

        Assert::IsTrue (run.failure.empty(), Widen (run.failure).c_str());
        Assert::IsTrue (run.isDone, Widen (std::format ("ADTPro receives the disk ({} of {} blocks):\n{}{}", run.progress.blocksSent, run.progress.totalBlocks, run.screen, run.line)).c_str());
        Assert::IsTrue (run.received == run.offered, L"drive 2 has the offered image");
    }


    //  An Uthernet II: ADTPro's Ethernet client's Receive, on the emulated
    //  W5100 and the fake host network, against the ADTPro server on
    //  Ethernet that MakeAdtProSettings returns. The session binds UDP port
    //  6502 through the connections' listen gate, and the client's
    //  datagrams reach it through the pump in PumpedUdpStream.
    TEST_METHOD (TheEthernetRoute_SendsTheDisk_ToAnApple2eWithAnUthernet2)
    {
        FakeHostNetwork             network;
        LinkWizardChecklist         checklist;
        LinkWizardConnectionFields  fields;
        CassoLinkSettings           settings;
        Factory                     factory;
        OfferRun                    run;
        std::vector<std::string>    steps;
        size_t                      next = 0;



        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::AsShipped, [&network] (MachineConfig & config, MachineBuildServices & services)
        {
            for (SlotConfig & cardSlot : config.slots)
            {
                if (cardSlot.device == "uthernet2")
                {
                    cardSlot.slot    = kUthernetSlot;
                    cardSlot.enabled = true;
                }
            }

            services.hostNetwork = &network;
        });

        checklist.model         = AppleModel::AppleIIe;
        checklist.hasUthernet2  = true;
        checklist.uthernet2Slot = kUthernetSlot;
        checklist.hasAdtProDisk = true;
        checklist.hasBlank525   = true;
        LinkWizardRoutes::ApplyModel (checklist);

        fields.address = Widen (kCardAddress);
        settings       = LinkWizardRoutes::MakeAdtProSettings (checklist, fields);
        Assert::IsTrue (settings.transport == LinkTransport::AdtProUdp, L"MakeAdtProSettings returns an ADTPro server over Ethernet for an Uthernet II");

        steps = GetPageSteps (checklist, settings.baud, { Widen (kServerAddress) });

        machine.EnsureVideoTiming();
        BootAdtPro (machine);

        TakeStep (steps, next, "Boot your ADTPro disk");
        PressStartupKey   (machine, steps, next);
        PressConfigureKey (machine, steps, next);

        //  The steps as the page lists them: the right arrow on ETHERNET
        //  SLOT, which Configure starts on, then the down arrow to the line
        //  after CONFIGURE DHCP and the address typed for SERVER IP ADDR,
        //  then the down arrow, which SetIpAddress presses after the
        //  address, and Return.
        TakeStep (steps, next, std::format ("Use the right arrow to set ETHERNET SLOT to {}.", kUthernetSlot));
        SetSelectedValue (machine, kEthernetSlot, std::to_string (kUthernetSlot));

        TakeStep (steps, next, std::format ("Press the down arrow until you get to the line after CONFIGURE DHCP, and type {} for SERVER IP ADDR.", kServerAddress));
        TakeStep (steps, next, "Press the down arrow.");
        SetIpAddress (machine, kConfigureDhcp, kServerIp, kServerAddress);

        PressBackToMenu (machine, steps, next);

        factory.network = &network;
        run             = RunOffer (machine, factory, checklist, fields, settings, kEthernetMs);

        Logger::WriteMessage (std::format ("UDP server on port {}\n", factory.udpPort).c_str());
        EmulatorLink::WriteHostFile (std::filesystem::temp_directory_path() / "CassoAdtProUdpCapture.txt", std::vector<Byte> (factory.udpTrace.begin(), factory.udpTrace.end()));
        Assert::IsTrue (run.failure.empty(), Widen (run.failure).c_str());
        Assert::IsTrue (run.isDone, Widen (std::format ("ADTPro receives the disk ({} of {} blocks):\n{}{}", run.progress.blocksSent, run.progress.totalBlocks, run.screen, run.line)).c_str());
        Assert::IsTrue (run.received == run.offered, L"drive 2 has the offered image");
    }
};
