#include "Pch.h"

#include "EhmTestHelper.h"
#include "EmulatorLink.h"
#include "FakeDiskFileIo.h"
#include "FixtureProvider.h"
#include "GuestSession.h"
#include "CassoExplorer/Actions/ActionsLinkDisk.h"
#include "CassoExplorer/CassoExplorerLinkDialog.h"
#include "CassoExplorer/LinkWizard/LinkWizardAdtProPage.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/CassoLinkShimBuilder.h"
#include "CassoExplorer/Model/LinkBootstrapChoices.h"
#include "CassoExplorer/Model/LinkWizardChecklist.h"
#include "CassoExplorer/Model/LinkWizardRoutes.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/CassoLinkSosDisk.h"
#include "CassoLink/InMemoryCassoLinkFolder.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Session/CassoLinkBlockDevices.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/FilePath.h"
#include "Machines/Apple2/Common/BlockBootBuilder.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Seams/IByteStream.h"
#include "Seams/Win32ByteStreamFactory.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardExternalTests
//
//  The CassoLink wizard's routes on the models Casso does not emulate, in
//  other emulators: a checklist checked as a user checks it, the disk the
//  Save page makes for it, the steps the Setup page lists, and the
//  connection LinkWizardRoutes::MakeSettings returns.
//
//  Each test is run only when its emulator's setting is set, as the
//  emulator tests that run the same targets are:
//
//  - CASSO_IIGS_EMULATOR=mame: MAME's apple2gs, its modem port's socket
//    listening on kPort. A serial cable's COM port is that socket: the
//    factory's only COM port connects to it.
//  - CASSO_MAME_APPLE3: MAME's apple3, its serial port's socket listening as
//    the IIgs's does. CASSO_ADTPRO_SOS_DISK gives the path of ADTPro's SOS
//    disk, which is read and never written.
//  - CASSO_NET_EMULATOR=lancegs or uthernet: the network cards in the WSL
//    instance Ubuntu-CassoEmu, through scripts\EmuTargets\Wsl.ps1.
//
//  MAME runs headless, with a Lua script that types the steps, saves the
//  IIgs's text screen to a file each second, and takes a snapshot each five
//  seconds into the test's folder. MAME's null modem runs at 9,600 baud, so
//  the connection page's speed is set to 9,600, as a user chooses it.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkWizardExternalTests)
{
public:

    static constexpr uint16_t         kPort         = 19857;
    static constexpr uint16_t         kNetPort      = 6502;
    static constexpr DWORD            kBaud         = 9600;
    static constexpr size_t           kDiskBytes    = 143'360;
    static constexpr DWORD            kConnectMs    = 180'000;
    static constexpr DWORD            kBootstrapMs  = 600'000;
    static constexpr DWORD            kTypedMs      = 180'000;
    static constexpr DWORD            kRetryMs      = 500;
    static constexpr int              kFps          = 60;
    static constexpr int              kFirstFrame   = 15 * kFps;
    static constexpr int              kStepFrames   = 3 * kFps;
    static constexpr int              kCharFrames   = 6;
    static constexpr const wchar_t *  kComPort      = L"COM9";
    static constexpr const char *     kLanceGsApple = "10.0.3.2";
    static constexpr const char *     kSlirpApple   = "10.0.2.15";
    static constexpr const char *     kDownArrow    = "\xE2\x86\x93";
    static constexpr const char *     kRightArrow   = "\xE2\x86\x92";
    static constexpr DWORD  kAdtProFirst    = 115200;
    static constexpr DWORD  kTransferMs     = 4 * 60 * 1000;
    static constexpr int    kAdtProFrame    = 25 * kFps;

    //  The IIgs's ADTPro speed: the connection page's first, 115,200, or
    //  CASSO_ADTPRO_IIGS_BAUD for another.
    static DWORD  GetAdtProIIgsBaud()
    {
        std::string  setting = EmulatorLink::GetSetting ("CASSO_ADTPRO_IIGS_BAUD");



        return setting.empty() ? kAdtProFirst : (DWORD) std::stoul (setting);
    }

    //  On MAME's IIgs, ADTPro doesn't get the arrow keys tapped by field, so
    //  the arrows' codes are typed as Ctrl+J and Ctrl+U.
    static constexpr const char *     kCtrlDown     = "j  J";
    static constexpr const char *     kCtrlRight    = "u  U";

    //  The blank disk's row in ADTPro's volume list: slot 6, drive 2.
    static constexpr const char *     kBlankDriveRow = "6     2";



    //  One opening of the PC's COM port: closing it leaves the line it is
    //  on connected, as a COM port's cable is.
    struct PortStream : IByteStream
    {
        std::shared_ptr<IByteStream>  line;
        std::atomic<size_t>         * sent   = nullptr;
        bool                          closed = false;

        HRESULT  Write (const Byte * data, size_t count) override
        {
            HRESULT  hr = closed ? HRESULT_FROM_WIN32 (ERROR_INVALID_HANDLE) : line->Write (data, count);



            if (SUCCEEDED (hr) && sent != nullptr)
            {
                *sent += count;
            }

            return hr;
        }

        HRESULT  Read             (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override { outRead = 0; return closed ? HRESULT_FROM_WIN32 (ERROR_INVALID_HANDLE) : line->Read (buffer, capacity, timeoutMs, outRead); }
        size_t   GetReadableCount() override                                                            { return closed ? 0 : line->GetReadableCount(); }
        bool     IsClosed         () const override                                                      { return closed || line->IsClosed(); }
        void     Close            () override                                                            { closed = true; }
    };


    //  The PC's one COM port is the emulator's listening serial socket, so
    //  the wizard's serial settings are used as they are. MAME's socket
    //  takes one connection, so the port's line is connected once and each
    //  opening of the port reads and writes it.
    struct SocketFactory : Win32ByteStreamFactory
    {
        std::shared_ptr<IByteStream>  line;
        std::atomic<size_t>           sent { 0 };   // the bytes written to the line, for a failure's message

        HRESULT  ListComPorts (std::vector<std::wstring> & outPorts) override
        {
            outPorts = { kComPort };
            return S_OK;
        }

        HRESULT  OpenComPort (const std::wstring &, const ComSettings &, std::unique_ptr<IByteStream> & outStream) override
        {
            HRESULT                       hr       = S_OK;
            ULONGLONG                     deadline = GetTickCount64() + kConnectMs;
            std::unique_ptr<IByteStream>  connected;
            auto                          opening  = std::make_unique<PortStream>();



            while ((!line || line->IsClosed()) && GetTickCount64() < deadline)
            {
                hr = ConnectTcp ("127.0.0.1", kPort, connected);

                if (SUCCEEDED (hr))
                {
                    line = std::move (connected);
                }
                else
                {
                    std::this_thread::sleep_for (std::chrono::milliseconds (kRetryMs));
                }
            }

            if (!line || line->IsClosed())
            {
                return FAILED (hr) ? hr : HRESULT_FROM_WIN32 (ERROR_TIMEOUT);
            }

            opening->line = line;
            opening->sent = &sent;
            outStream     = std::move (opening);
            return S_OK;
        }
    };


    //  One thing the Lua script does at a frame: Ctrl+Reset, keys typed, a
    //  key with Control, or the file written that the steps are typed. On a
    //  IIgs, also a seek, Ctrl+U (the right arrow's code) typed each half
    //  second until the text screen contains the action's text, or a pick,
    //  Ctrl+J (the down arrow's code) typed until the row with the action's
    //  text is in inverse. Each key delays the later actions by as long.
    struct Action
    {
        int          frame = 0;
        std::string  kind;
        std::string  text;
    };


    static std::filesystem::path  GetMame()
    {
        return std::filesystem::path (EmulatorLink::GetSetting ("LOCALAPPDATA")) / "Programs" / "MAME" / "mame.exe";
    }


    static std::wstring  Widen (const std::string & text)
    {
        return TextEncoding::NarrowToWide (text);
    }


    static std::string  ReadText (const std::filesystem::path & path)
    {
        std::ifstream       in (path);
        std::stringstream   text;



        text << in.rdbuf();
        return text.str();
    }


    //  The Lua script: the actions at their frames, the text screen saved
    //  to `screen` each second on a IIgs, and a snapshot each five seconds.
    //
    //  On a IIgs, each write of the modem port's register 14 also sets bit
    //  0, which turns on the baud rate generator. MAME 0.289's 8530 passes
    //  received bits to a receiver clocked from RTxC only while the generator
    //  runs, so 115,200 baud, RTxC divided by 32 with the generator off,
    //  receives nothing; MAME fixed it after 0.289 (GitHub #16062). The
    //  receiver's clock stays RTxC, so the speed is the one the program sets.
    static void  WriteScript (const std::filesystem::path & path, const std::filesystem::path & screen, const std::filesystem::path & mark, const std::vector<Action> & actions, bool dumpsScreen)
    {
        std::ofstream  lua (path);



        lua << "local screenPath, markPath, dumps = [[" << screen.string() << "]], [[" << mark.string() << "]], " << (dumpsScreen ? "true" : "false") << "\n"
            << "local actions = {\n";

        for (const Action & action : actions)
        {
            std::string  text;

            for (char ch : action.text)
            {
                text += (ch == '\r') ? std::string ("\\r") : std::string (1, ch);
            }

            lua << "  { frame = " << action.frame << ", kind = '" << action.kind << "', text = \"" << text << "\" },\n";
        }

        lua << "}\n"
            << "if dumps then\n"
            << "  local space, phase, reg = manager.machine.devices[':maincpu'].spaces['program'], 0, 0\n"
            << "  local function onwrite (offset, data, mask)\n"
            << "    if phase == 0 then reg = data; phase = 1 else phase = 0; if reg == 14 then data = data | 1 end end\n"
            << "    return data\n"
            << "  end\n"
            << "  local function onread (offset, data, mask) phase = 0; return data end\n"
            << "  sccTaps = { space:install_write_tap (0x00C038, 0x00C038, 'sccw', onwrite), space:install_read_tap (0x00C038, 0x00C038, 'sccr', onread),\n"
            << "              space:install_write_tap (0xE0C038, 0xE0C038, 'sccwe', onwrite), space:install_read_tap (0xE0C038, 0xE0C038, 'sccre', onread) }\n"
            << "end\n"
            << "local function field (name)\n"
            << "  for tag, port in pairs (manager.machine.ioport.ports) do\n"
            << "    local found = port.fields[name]\n"
            << "    if found then return found end\n"
            << "  end\n"
            << "end\n"
            << "local function dump()\n"
            << "  local space = manager.machine.devices[':maincpu'].spaces['program']\n"
            << "  local out = io.open (screenPath, 'w')\n"
            << "  for row = 0, 23 do\n"
            << "    local base = 0xE00400 + (row % 8) * 0x80 + (row // 8) * 0x28\n"
            << "    local line = {}\n"
            << "    for col = 0, 39 do\n"
            << "      local c = space:read_u8 (base + col) & 0x7F\n"
            << "      if c < 0x20 then c = c + 0x40 end\n"
            << "      line[#line + 1] = string.char (c)\n"
            << "    end\n"
            << "    out:write (table.concat (line), '\\n')\n"
            << "  end\n"
            << "  out:close()\n"
            << "end\n"
            << "local function contains (text, inverse)\n"
            << "  local space = manager.machine.devices[':maincpu'].spaces['program']\n"
            << "  for row = 0, 23 do\n"
            << "    local base = 0xE00400 + (row % 8) * 0x80 + (row // 8) * 0x28\n"
            << "    local chars = {}\n"
            << "    for col = 0, 39 do\n"
            << "      local c = space:read_u8 (base + col) & 0x7F\n"
            << "      if c < 0x20 then c = c + 0x40 end\n"
            << "      chars[#chars + 1] = string.char (c)\n"
            << "    end\n"
            << "    local at = string.find (table.concat (chars), text, 1, true)\n"
            << "    if at and (not inverse or space:read_u8 (base + at - 1) < 0x80) then return true end\n"
            << "  end\n"
            << "  return false\n"
            << "end\n"
            << "local held, frames, nextAction, pending, seeks = {}, 0, 1, nil, 0\n"
            << "local function press (keys, frameCount)\n"
            << "  for i, key in ipairs (keys) do\n"
            << "    key:set_value (1)\n"
            << "    held[#held + 1] = { key = key, stop = frames + frameCount + (#keys - i) * 2 }\n"
            << "  end\n"
            << "end\n"
            << "driverHook = emu.add_machine_frame_notifier (function()\n"
            << "  frames = frames + 1\n"
            << "  for i = #held, 1, -1 do\n"
            << "    if frames >= held[i].stop then held[i].key:clear_value(); table.remove (held, i) end\n"
            << "  end\n"
            << "  if pending and frames >= pending.start then pending.key:set_value (1); held[#held + 1] = { key = pending.key, stop = pending.stop }; pending = nil end\n"
            << "  if dumps and frames % 60 == 0 then pcall (dump) end\n"
            << "  if frames % 300 == 0 then manager.machine.video:snapshot() end\n"
            << "  local action = actions[nextAction]\n"
            << "  if action == nil or frames < action.frame then return end\n"
            << "  local seeking = (action.kind == 'seek' and not contains (action.text, false)) or (action.kind == 'pick' and not contains (action.text, true))\n"
            << "  if seeking and seeks < 16 then\n"
            << "    seeks = seeks + 1; press ({ field ('Control'), field (action.kind == 'seek' and 'u  U' or 'j  J') }, 6)\n"
            << "    for i = nextAction, #actions do actions[i].frame = actions[i].frame + 30 end\n"
            << "    return\n"
            << "  end\n"
            << "  seeks = 0\n"
            << "  nextAction = nextAction + 1\n"
            << "  if action.kind == 'reset' then\n"
            << "    local control, reset = field ('Control'), field ('Reset / Power') or field ('RESET')\n"
            << "    control:set_value (1); held[#held + 1] = { key = control, stop = frames + 60 }\n"
            << "    pending = { key = reset, start = frames + 15, stop = frames + 45 }\n"
            << "  elseif action.kind == 'ctrl' then press ({ field ('Control'), field (action.text) }, 6)\n"
            << "  elseif action.kind == 'tap' then press ({ field (action.text) }, 6)\n"
            << "  elseif action.kind == 'snap' then manager.machine.video:snapshot()\n"
            << "  elseif action.kind == 'post' then manager.machine.natkeyboard:post (action.text)\n"
            << "  elseif action.kind == 'mark' then local out = io.open (markPath, 'w'); out:write ('typed'); out:close()\n"
            << "  end\n"
            << "end)\n";
    }


    //  The Setup page's steps as Lua actions, after Ctrl+Reset with no disk
    //  in the drive: each step done as its text instructs, and the file
    //  written at the step with the text Choose Bootstrap. Returns the
    //  failure's text, or empty.
    static std::string  MakeActions (const std::vector<LinkBootstrapSteps::Step> & steps, std::vector<Action> & outActions)
    {
        int          frame   = kFirstFrame;
        std::string  failure;



        outActions = { { frame, "reset", "" } };
        frame     += kStepFrames;

        for (size_t i = 0; i < steps.size() && failure.empty(); i++)
        {
            const std::wstring  & text    = steps[i].text;
            std::string           command = TextEncoding::WideToNarrow (steps[i].command);

            if (!command.empty() && text == LinkBootstrapSteps::kpszCtrlA)
            {
                outActions.push_back ({ frame, "ctrl", "a  A" });
                frame += kStepFrames;
                outActions.push_back ({ frame, "post", command + "\r" });
            }
            else if (!command.empty() && (text == LinkBootstrapSteps::kpszAtPrompt || text.find (L"type this and press Return") != std::wstring::npos))
            {
                outActions.push_back ({ frame, "post", command + "\r" });
            }
            else if (command.empty() && text.find (L"Choose Bootstrap") != std::wstring::npos)
            {
                outActions.push_back ({ frame, "mark", "" });
            }
            else if (command.empty() && text.find (L"with no disk in the drive, then press Ctrl+Reset") != std::wstring::npos)
            {
                outActions.push_back ({ frame, "reset", "" });
            }
            else
            {
                failure = std::format ("step {}: a step the test cannot follow: {}", i + 1, TextEncoding::WideToNarrow (text));
            }

            frame += kStepFrames + (int) command.size() * kCharFrames;
        }

        return failure;
    }


    //  The connection page with the PC's one COM port, Any chosen, and the
    //  serial speed at MAME's null modem's.
    static LinkWizardConnectionFields  MakeFields()
    {
        LinkWizardConnectionFields  fields;



        fields.comPorts     = { kComPort };
        fields.comPortIndex = 0;
        fields.speedIndex   = CassoExplorerLinkChoices::GetSpeedIndex (kBaud);
        return fields;
    }


    //  A serial cable on the model's built-in port.
    static LinkWizardChecklist  MakeCableChecklist (AppleModel model)
    {
        LinkWizardChecklist  checklist;



        checklist.model             = model;
        checklist.hasNullModemCable = true;
        checklist.hasBlank525       = true;
        LinkWizardRoutes::ApplyModel (checklist);
        return checklist;
    }


    static void  AssertRoute (const LinkWizardChecklist & checklist, LinkWizardRoute route)
    {
        std::vector<LinkWizardRoute>  routes = LinkWizardRoutes::GetRoutes (checklist);



        Assert::IsTrue (std::find (routes.begin(), routes.end(), route) != routes.end(), L"the checklist allows the route");
    }


    //  The disk the Save page saves for an Apple II checklist, as
    //  ActionsLinkDisk::SaveLinkDiskImage builds it.
    static std::vector<Byte>  MakeSavedDisk (const LinkWizardChecklist & checklist, const CassoLinkSettings & settings, LinkDiskChoices::Size & outSize)
    {
        LinkShimOptions    options = CassoLinkShimBuilder::MakeShimOptions (CassoLinkShimBuilder::GetPcName(), settings);
        std::vector<Byte>  disk;
        std::vector<Byte>  file;



        outSize = LinkWizardRoutes::GetDiskSize (checklist, LinkWizardRoute::SaveToDevice);
        Assert::IsTrue (LinkWizardRoutes::GetDiskKind (checklist) == LinkDiskChoices::Kind::AppleIIBoot, L"the Apple II boot disk");

        if (outSize == LinkDiskChoices::Size::Disk35)
        {
            AssertSucceeded (LinkProgram::BuildUniversalBlockBootDisk (options, BlockBootBuilder::k800KBlocks, disk));
        }
        else
        {
            AssertSucceeded (LinkProgram::BuildUniversalBootDisk (options, disk));
        }

        AssertSucceeded (ActionsLinkDisk::WrapLinkDisk (disk, (outSize == LinkDiskChoices::Size::Disk35) ? L"casso-link.po" : L"casso-link.dsk", file));
        return file;
    }


    //  MAME headless, with the serial socket listening on kPort, the script,
    //  and snapshots in `folder`.
    static void  StartMame (EmulatorLink::Process & emulator, const std::wstring & machine, const std::wstring & disks, const std::filesystem::path & folder, const std::filesystem::path & script)
    {
        std::filesystem::path  mame = GetMame();



        Assert::IsTrue (std::filesystem::exists (mame), L"MAME is installed");

        emulator.Start (std::format (L"\"{}\" {} -bitb socket.0.0.0.0:{} {} -video none -sound none -skip_gameinfo -seconds_to_run 3600 "
                                     L"-snapshot_directory \"{}\" -autoboot_script \"{}\"",
                                     mame.wstring(), machine, kPort, disks, folder.wstring(), script.wstring()),
                        mame.parent_path());
    }


    static std::string  DescribeScreen (const std::filesystem::path & folder)
    {
        return std::format ("the screen:\n{}\nsnapshots in {}", ReadText (folder / "screen.txt"), folder.string());
    }


    static void  PrepareFolder (const std::filesystem::path & folder)
    {
        std::error_code  ec;



        std::filesystem::remove_all (folder, ec);
        std::filesystem::create_directories (folder);
    }


    //  A. A IIgs on a serial cable on its modem port: the 800K disk the
    //  Save page saves for a floppy emulator boots, and the wizard's
    //  connection reaches Ready.
    TEST_METHOD (TheIIgsCableDisk_EndsReady)
    {
        std::filesystem::path              folder    = std::filesystem::temp_directory_path() / "CassoWizardIIgsDisk";
        LinkWizardChecklist                checklist = MakeCableChecklist (AppleModel::AppleIIgs);
        LinkWizardConnectionFields         fields    = MakeFields();
        CassoLinkSettings                  settings;
        LinkDiskChoices::Size              size      = LinkDiskChoices::Size::Disk525;
        std::vector<Byte>                  disk;
        EmulatorLink::Process              emulator;
        SocketFactory                      factory;
        InMemoryCassoLinkFolder            linkFolder;
        FakeDiskFileIo                     fileIo;
        EmulatorLink::Sink                 sink;
        std::unique_ptr<CassoLinkSession>  session;
        bool                               isReady   = false;



        if (EmulatorLink::GetSetting ("CASSO_IIGS_EMULATOR") != "mame")
        {
            Logger::WriteMessage ("NOT RUN: set CASSO_IIGS_EMULATOR to mame to run the wizard's IIgs disk\n");
            return;
        }

        checklist.hasFloppyEmulator = true;
        AssertRoute (checklist, LinkWizardRoute::SaveToDevice);

        settings = LinkWizardRoutes::MakeSettings (checklist, fields);
        disk     = MakeSavedDisk (checklist, settings, size);
        Assert::IsTrue (settings.transport == LinkTransport::Serial, L"MakeSettings returns a serial connection");
        Assert::IsTrue (size == LinkDiskChoices::Size::Disk35, L"an 800K disk for a IIgs");

        PrepareFolder (folder);
        EmulatorLink::WriteHostFile (folder / "casso-link.po", disk);
        WriteScript (folder / "driver.lua", folder / "screen.txt", folder / "typed.txt", {}, true);
        StartMame (emulator, L"apple2gs -modem null_modem", std::format (L"-flop3 \"{}\"", (folder / "casso-link.po").wstring()), folder, folder / "driver.lua");

        session = std::make_unique<CassoLinkSession> (factory, linkFolder, fileIo, sink);
        session->SetConnectTimeout (kConnectMs);
        AssertSucceeded (session->Start (settings));

        isReady = sink.WaitForState (LinkState::Ready, kConnectMs);
        session.reset();

        Assert::IsTrue (isReady, Widen ("the IIgs boots the wizard's disk and connects; " + DescribeScreen (folder)).c_str());
    }


    //  A sink that counts the NAKs in the packets, each one a packet sent
    //  again.
    struct NakCountingSink : EmulatorLink::Sink
    {
        std::atomic<int>  naks = 0;

        void  OnTrace (bool sent, const std::string & text) override
        {
            if (text.find ("NAK") != std::string::npos)
            {
                naks++;
                Logger::WriteMessage (std::format ("{} {}\n", sent ? ">" : "<", text).c_str());
            }
        }
    };


    //  A2. A IIgs at the connection page's first speed, 115,200 baud, or
    //  CASSO_IIGS_BAUD: the 800K disk the Save page saves at that speed
    //  boots, the link gets to Ready, and on ADTPro's ProDOS disk in slot 6,
    //  drive 2, the first file is copied from the Apple, a file is copied to
    //  it and read back, and the disk is read whole. The times and the NAKs
    //  are logged.
    TEST_METHOD (TheIIgsCableDisk_At115200_CopiesFiles)
    {
        static constexpr DWORD             kFileMs   = 180'000;
        static constexpr DWORD             kDiskMs   = 300'000;
        static constexpr const char *      kD2Image  = "C:\\gs\\d2.dsk";
        std::filesystem::path              folder    = std::filesystem::temp_directory_path() / "CassoWizardIIgsFast";
        LinkWizardChecklist                checklist = MakeCableChecklist (AppleModel::AppleIIgs);
        std::string                        speed     = EmulatorLink::GetSetting ("CASSO_IIGS_BAUD");
        DWORD                              baud      = speed.empty() ? kAdtProFirst : (DWORD) std::stoul (speed);
        LinkWizardConnectionFields         fields;
        CassoLinkSettings                  settings;
        LinkDiskChoices::Size              size      = LinkDiskChoices::Size::Disk525;
        std::vector<Byte>                  disk;
        std::vector<Byte>                  adtPro;
        FilePayload                        copied    = EmulatorLink::MakeBinary (3000, 5);
        FixtureProvider                    fixtures;
        EmulatorLink::Process              emulator;
        SocketFactory                      factory;
        InMemoryCassoLinkFolder            linkFolder;
        FakeDiskFileIo                     fileIo;
        NakCountingSink                    sink;
        std::unique_ptr<CassoLinkSession>  session;
        ULONGLONG                          start     = 0;
        int                                drive     = 2;



        if (EmulatorLink::GetSetting ("CASSO_IIGS_EMULATOR") != "mame")
        {
            Logger::WriteMessage ("NOT RUN: set CASSO_IIGS_EMULATOR to mame to run the IIgs at 115,200 baud\n");
            return;
        }

        if (speed.empty())
        {
            Assert::AreEqual (fields.speedIndex, CassoExplorerLinkChoices::GetSpeedIndex (baud), L"115,200 is the connection page's first speed");
        }

        checklist.hasFloppyEmulator = true;
        fields.speedIndex           = CassoExplorerLinkChoices::GetSpeedIndex (baud);
        settings                    = LinkWizardRoutes::MakeSettings (checklist, fields);
        Assert::AreEqual (baud, settings.baud, L"the IIgs's speed from the connection page");
        disk = MakeSavedDisk (checklist, settings, size);
        AssertSucceeded (fixtures.OpenFixture ("CassoLink/ADTPRO-2.1.0.DSK", adtPro));

        PrepareFolder (folder);
        EmulatorLink::WriteHostFile (folder / "casso-link.po", disk);
        EmulatorLink::WriteHostFile (folder / "d2.dsk", adtPro);
        WriteNullModemConfig (folder / "cfg", "apple2gs", ":modem:null_modem", settings.baud);
        WriteScript (folder / "driver.lua", folder / "screen.txt", folder / "typed.txt", {}, true);
        StartMame (emulator, std::format (L"apple2gs -cfg_directory \"{}\" -modem null_modem", (folder / "cfg").wstring()),
                   std::format (L"-flop2 \"{}\" -flop3 \"{}\"", (folder / "d2.dsk").wstring(), (folder / "casso-link.po").wstring()), folder, folder / "driver.lua");

        session = std::make_unique<CassoLinkSession> (factory, linkFolder, fileIo, sink);
        session->SetConnectTimeout (kConnectMs);
        AssertSucceeded (session->Start (settings));
        Assert::IsTrue (sink.WaitForState (LinkState::Ready, kConnectMs), Widen ("the IIgs connects at 115,200 baud; " + DescribeScreen (folder)).c_str());

        auto  listing = EmulatorLink::Finish (sink, session->Enumerate (drive, FilePath()), kFileMs);
        auto  first   = std::ranges::find_if (listing->listing.entries, [] (const FileEntry & entry) { return !entry.isDirectory; });

        Assert::IsTrue (first != listing->listing.entries.end(), L"drive 2 has a file");

        start = GetTickCount64();
        auto  read = EmulatorLink::Finish (sink, session->ReadFile (drive, FilePath::Parse (first->name)), kFileMs);
        Logger::WriteMessage (std::format ("{}, {} bytes, read in {} ms\n", first->name, read->file.bytes.size(), GetTickCount64() - start).c_str());
        Assert::IsFalse (read->file.bytes.empty(), L"the file copied from the Apple");

        EmulatorLink::Finish (sink, session->WriteFile (drive, FilePath::Parse ("COPIED"), copied), kFileMs);

        auto  back = EmulatorLink::Finish (sink, session->ReadFile (drive, FilePath::Parse ("COPIED")), kFileMs);
        Assert::IsTrue (back->file.bytes == copied.bytes, L"the file copied to the Apple is read back");

        start = GetTickCount64();
        EmulatorLink::Finish (sink, session->ReadDisk (drive, kD2Image, false), kDiskMs);
        Logger::WriteMessage (std::format ("Drive 2 read whole in {} ms, {} NAKs\n", GetTickCount64() - start, sink.naks.load()).c_str());
        Assert::AreEqual (kDiskBytes, fileIo.files[kD2Image].size(), L"drive 2's image");

        session.reset();
    }


    //  B. A IIgs's one-time setup: the Setup page's steps typed at BASIC's
    //  prompt after Ctrl+Reset with no disk, then the bootstrap, to Ready.
    //  MakeBootstrapChoices returns the modem port, so the steps are IN#2
    //  and Ctrl+A 14B, and the loader reads the shim from the port's 8530.
    TEST_METHOD (TheIIgsCableSetup_EndsReady)
    {
        std::filesystem::path                  folder    = std::filesystem::temp_directory_path() / "CassoWizardIIgsSetup";
        LinkWizardChecklist                    checklist = MakeCableChecklist (AppleModel::AppleIIgs);
        LinkWizardConnectionFields             fields    = MakeFields();
        CassoLinkSettings                      settings  = LinkWizardRoutes::MakeSettings (checklist, fields);
        std::vector<LinkBootstrapSteps::Step>  steps     = LinkBootstrapSteps::Build (LinkWizardRoutes::MakeBootstrapChoices (checklist), LinkBootstrapSteps::Cassette());
        std::vector<Action>                    actions;
        std::string                            failure;
        EmulatorLink::Process                  emulator;
        SocketFactory                          factory;
        InMemoryCassoLinkFolder                linkFolder;
        FakeDiskFileIo                         fileIo;
        EmulatorLink::Sink                     sink;
        std::unique_ptr<CassoLinkSession>      session;
        std::shared_ptr<LinkOperation>         bootstrap;
        ULONGLONG                              deadline  = 0;
        bool                                   isTyped   = false;
        bool                                   isDone    = false;
        bool                                   isReady   = false;
        std::string                            result;



        if (EmulatorLink::GetSetting ("CASSO_IIGS_EMULATOR") != "mame")
        {
            Logger::WriteMessage ("NOT RUN: set CASSO_IIGS_EMULATOR to mame to run the wizard's IIgs setup\n");
            return;
        }

        AssertRoute (checklist, LinkWizardRoute::Bootstrap);
        Assert::IsTrue (settings.transport == LinkTransport::Serial, L"MakeSettings returns a serial connection");

        for (const LinkBootstrapSteps::Step & step : steps)
        {
            Logger::WriteMessage (std::format ("{} [{}]\n", TextEncoding::WideToNarrow (step.text), TextEncoding::WideToNarrow (step.command)).c_str());
        }

        failure = MakeActions (steps, actions);
        Assert::IsTrue (failure.empty(), Widen (failure).c_str());

        PrepareFolder (folder);
        WriteScript (folder / "driver.lua", folder / "screen.txt", folder / "typed.txt", actions, true);
        StartMame (emulator, L"apple2gs -modem null_modem", std::wstring(), folder, folder / "driver.lua");

        deadline = GetTickCount64() + kTypedMs;

        while (!isTyped && GetTickCount64() < deadline)
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (kRetryMs));
            isTyped = std::filesystem::exists (folder / "typed.txt");
        }

        Assert::IsTrue (isTyped, Widen ("the steps are typed; " + DescribeScreen (folder)).c_str());
        Logger::WriteMessage (("After the steps:\n" + ReadText (folder / "screen.txt")).c_str());

        settings.bootstrapScc = LinkWizardRoutes::MakeBootstrapChoices (checklist).port == LinkBootstrapChoices::Port::AppleIIgsModem;
        Assert::IsTrue (settings.bootstrapScc, L"the IIgs's loader is the one for its modem port");

        session = std::make_unique<CassoLinkSession> (factory, linkFolder, fileIo, sink);
        session->SetConnectTimeout (kConnectMs);
        AssertSucceeded (session->StartWithBootstrap (settings, bootstrap));

        isDone  = sink.WaitForDone (bootstrap, kBootstrapMs);
        isReady = isDone && SUCCEEDED (bootstrap->result) && sink.WaitForState (LinkState::Ready, kConnectMs);
        result  = isDone ? std::format ("{:08X} {}", (uint32_t) bootstrap->result, bootstrap->message) : std::string ("not done");
        session.reset();

        Assert::IsTrue (isReady, Widen (std::format ("the link is Ready after the bootstrap ({}); {}", result, DescribeScreen (folder))).c_str());
    }


    //  The Apple /// checklist: a serial cable on the built-in port, a
    //  floppy emulator, and the SOS disk.
    static LinkWizardChecklist  MakeApple3Checklist()
    {
        LinkWizardChecklist  checklist = MakeCableChecklist (AppleModel::Apple3);



        checklist.hasFloppyEmulator = true;
        checklist.hasSosDisk        = true;
        checklist.sosDiskPath       = L"sos-demo.dsk";
        return checklist;
    }


    //  The SOS disk the Save page saves, as ActionsLinkDisk::MakeLinkSosDisk
    //  makes it from the user's SOS disk at the connection's speed.
    static HRESULT  MakeSosDisk (const CassoLinkSettings & settings, std::vector<Byte> & outDisk, std::string & outReason)
    {
        return CassoLinkSosDisk::Make (GuestSession::RequireSosDemoDisk(), "sos-demo.dsk", settings.baud, outDisk, outReason);
    }


    //  C. An Apple /// on a serial cable: the SOS disk the Save page makes
    //  boots in MAME, and the wizard's connection reaches Ready.
    TEST_METHOD (TheApple3SosDisk_EndsReady)
    {
        std::filesystem::path              folder    = std::filesystem::temp_directory_path() / "CassoWizardApple3";
        LinkWizardChecklist                checklist = MakeApple3Checklist();
        LinkWizardConnectionFields         fields    = MakeFields();
        CassoLinkSettings                  settings  = LinkWizardRoutes::MakeSettings (checklist, fields);
        std::vector<Byte>                  disk;
        std::string                        reason;
        EmulatorLink::Process              emulator;
        SocketFactory                      factory;
        InMemoryCassoLinkFolder            linkFolder;
        FakeDiskFileIo                     fileIo;
        EmulatorLink::Sink                 sink;
        std::unique_ptr<CassoLinkSession>  session;
        bool                               isReady   = false;



        if (EmulatorLink::GetSetting ("CASSO_MAME_APPLE3").empty())
        {
            Logger::WriteMessage ("NOT RUN: set CASSO_MAME_APPLE3 to run the wizard's Apple /// disk\n");
            return;
        }

        AssertRoute (checklist, LinkWizardRoute::SaveToDevice);
        Assert::IsTrue (LinkWizardRoutes::GetDiskKind (checklist) == LinkDiskChoices::Kind::Apple3Boot, L"the Apple /// boot disk");
        Assert::IsTrue (settings.transport == LinkTransport::Serial, L"MakeSettings returns a serial connection");
        AssertSucceeded (MakeSosDisk (settings, disk, reason));

        PrepareFolder (folder);
        EmulatorLink::WriteHostFile (folder / "casso-link-sos.dsk", disk);
        WriteScript (folder / "driver.lua", folder / "screen.txt", folder / "typed.txt", {}, false);
        StartMame (emulator, L"apple3 -rs232 null_modem", std::format (L"-flop1 \"{}\"", (folder / "casso-link-sos.dsk").wstring()), folder, folder / "driver.lua");

        session = std::make_unique<CassoLinkSession> (factory, linkFolder, fileIo, sink);
        session->SetConnectTimeout (kConnectMs);
        AssertSucceeded (session->Start (settings));

        isReady = sink.WaitForState (LinkState::Ready, kConnectMs);
        session.reset();

        Assert::IsTrue (isReady, Widen ("the Apple /// boots the wizard's SOS disk and connects; snapshots in " + folder.string()).c_str());
    }


    //  A sink that logs the packets and the activity, for a failure.
    struct TracingSink : EmulatorLink::Sink
    {
        void  OnActivity (const std::string & text) override              { Logger::WriteMessage (("activity: " + text + "\n").c_str()); }
        void  OnTrace    (bool sent, const std::string & text) override   { Logger::WriteMessage (std::format ("{} {}\n", sent ? ">" : "<", text).c_str()); }
    };


    //  C2. An Apple /// at the connection page's first speed, 115,200 baud,
    //  the 6551's external clock: the SOS disk made at it boots in MAME with
    //  the null modem at 115,200, the link reaches Ready, a file is copied
    //  from the Apple and one to it and read back, and the built-in drive is
    //  read whole. The times are logged.
    TEST_METHOD (TheApple3SosDisk_At115200_CopiesFiles)
    {
        static constexpr DWORD             kFileMs   = 180'000;
        static constexpr DWORD             kDiskMs   = 600'000;
        static constexpr const char *      kD1Image  = "C:\\a3\\d1.po";
        std::filesystem::path              folder    = std::filesystem::temp_directory_path() / "CassoWizardApple3Fast";
        LinkWizardChecklist                checklist = MakeApple3Checklist();
        std::string                        speed     = EmulatorLink::GetSetting ("CASSO_APPLE3_BAUD");
        DWORD                              baud      = speed.empty() ? 115200 : (DWORD) std::stoul (speed);
        LinkWizardConnectionFields         fields;
        CassoLinkSettings                  settings;
        std::vector<Byte>                  disk;
        std::string                        reason;
        FilePayload                        kernel;
        FilePayload                        copied    = EmulatorLink::MakeBinary (3000, 5);
        EmulatorLink::Process              emulator;
        SocketFactory                      factory;
        InMemoryCassoLinkFolder            linkFolder;
        FakeDiskFileIo                     fileIo;
        TracingSink                        sink;
        std::unique_ptr<CassoLinkSession>  session;
        ULONGLONG                          start     = 0;
        int                                d1        = CassoLinkBlockDevices::kFirstDrive;



        if (EmulatorLink::GetSetting ("CASSO_MAME_APPLE3").empty())
        {
            Logger::WriteMessage ("NOT RUN: set CASSO_MAME_APPLE3 to run the Apple /// at 115,200 baud\n");
            return;
        }

        if (speed.empty())
        {
            Assert::AreEqual (LinkWizardConnectionFields().speedIndex, CassoExplorerLinkChoices::GetSpeedIndex (baud), L"115,200 is the connection page's first speed");
        }

        fields.speedIndex = CassoExplorerLinkChoices::GetSpeedIndex (baud);
        settings          = LinkWizardRoutes::MakeSettings (checklist, fields);
        Assert::AreEqual (baud, settings.baud, L"the Apple ///'s speed from the connection page");
        AssertSucceeded (MakeSosDisk (settings, disk, reason));
        AssertSucceeded (ProDosVolume (disk).Read (FilePath::Parse ("SOS.KERNEL"), kernel));

        PrepareFolder (folder);
        EmulatorLink::WriteHostFile (folder / "casso-link-sos.dsk", disk);
        WriteNullModemConfig (folder / "cfg", "apple3", ":rs232:null_modem", settings.baud);
        WriteScript (folder / "driver.lua", folder / "screen.txt", folder / "typed.txt", {}, false);
        StartMame (emulator, std::format (L"apple3 -cfg_directory \"{}\" -rs232 null_modem", (folder / "cfg").wstring()),
                   std::format (L"-flop1 \"{}\"", (folder / "casso-link-sos.dsk").wstring()), folder, folder / "driver.lua");

        session = std::make_unique<CassoLinkSession> (factory, linkFolder, fileIo, sink);
        session->SetConnectTimeout (kConnectMs);
        AssertSucceeded (session->Start (settings));
        Assert::IsTrue (sink.WaitForState (LinkState::Ready, kConnectMs), Widen ("the Apple /// connects at 115,200 baud; snapshots in " + folder.string()).c_str());

        EmulatorLink::Finish (sink, session->ListBlockDevices(), kFileMs);

        start = GetTickCount64();
        auto  read = EmulatorLink::Finish (sink, session->ReadFile (d1, FilePath::Parse ("SOS.KERNEL")), kFileMs);
        Logger::WriteMessage (std::format ("SOS.KERNEL, {} bytes, read in {} ms\n", kernel.bytes.size(), GetTickCount64() - start).c_str());
        Assert::IsTrue (read->file.bytes == kernel.bytes, L"SOS.KERNEL copied from the Apple is the disk's");

        EmulatorLink::Finish (sink, session->WriteFile (d1, FilePath::Parse ("COPIED"), copied), kFileMs);

        auto  back = EmulatorLink::Finish (sink, session->ReadFile (d1, FilePath::Parse ("COPIED")), kFileMs);
        Assert::IsTrue (back->file.bytes == copied.bytes, L"the file copied to the Apple is read back");

        start = GetTickCount64();
        EmulatorLink::Finish (sink, session->ReadBlockDevice (d1, kD1Image, false), kDiskMs);
        Logger::WriteMessage (std::format ("The built-in drive read whole in {} ms\n", GetTickCount64() - start).c_str());
        Assert::AreEqual (kDiskBytes, fileIo.files[kD1Image].size(), L"the built-in drive's image");

        session.reset();
    }


    //  The connection page starts at 115,200 baud, and MakeSettings returns
    //  115,200 for an Apple ///, the fastest its serial port runs at, so the
    //  SOS disk is made at the page's first speed.
    TEST_METHOD (TheApple3SosDisk_IsMade_AtTheConnectionPagesSpeed)
    {
        LinkWizardChecklist  checklist = MakeApple3Checklist();
        CassoLinkSettings    settings  = LinkWizardRoutes::MakeSettings (checklist, LinkWizardConnectionFields());
        std::vector<Byte>    disk;
        std::string          reason;
        HRESULT              hr        = MakeSosDisk (settings, disk, reason);



        Assert::IsTrue (SUCCEEDED (hr), Widen (std::format ("the SOS disk at {} baud: {:08X} {}", settings.baud, (uint32_t) hr, reason)).c_str());
    }


    //  D. An original Uthernet or a LANceGS in slot 3 of an enhanced //e in
    //  WSL: the disk the Save page saves with the card's address, as the
    //  connection page requires one, reaches Ready over a UDP connection.
    //  The PC reaches the card through the WSL instance's forward of UDP
    //  6502, so the connection's address is the instance's, and the disk has
    //  the address the card has behind it.
    //
    //  With "uthernet" the test fails: the disk's gateway is the address's
    //  .1, as CassoLinkShimBuilder::MakeNetworkConfig derives it with no
    //  adapter on the card's subnet, and libslirp's gateway is 10.0.2.2.
    TEST_METHOD (TheEthernetCardDisk_EndsReady)
    {
        std::string                        run       = EmulatorLink::GetSetting ("CASSO_NET_EMULATOR");
        std::filesystem::path              folder    = std::filesystem::temp_directory_path() / "CassoWizardNet";
        LinkWizardChecklist                checklist;
        LinkWizardConnectionFields         fields;
        CassoLinkSettings                  settings;
        LinkDiskChoices::Size              size      = LinkDiskChoices::Size::Disk35;
        std::vector<Byte>                  disk;
        std::vector<Byte>                  blank (kDiskBytes, 0);
        std::string                        address;
        std::wstring                       error;
        EmulatorLink::Process              emulator;
        Win32ByteStreamFactory             factory;
        InMemoryCassoLinkFolder            linkFolder;
        FakeDiskFileIo                     fileIo;
        EmulatorLink::Sink                 sink;
        std::unique_ptr<CassoLinkSession>  session;
        bool                               isReady   = false;



        if (run != "lancegs" && run != "uthernet")
        {
            Logger::WriteMessage ("NOT RUN: set CASSO_NET_EMULATOR to lancegs or uthernet to run the wizard's network card disk\n");
            return;
        }

        address = EmulatorLink::ReadCommandLine (EmulatorLink::MakeTargetCommand (L"Wsl.ps1", L"-Address").c_str());
        Assert::IsFalse (address.empty(), L"the WSL instance has an address");

        checklist.model             = AppleModel::AppleIIe;
        checklist.hasUthernet       = true;
        checklist.hasFloppyEmulator = true;
        LinkWizardRoutes::ApplyModel (checklist);
        AssertRoute (checklist, LinkWizardRoute::SaveToDevice);

        fields.address = Widen (std::format ("{}:{}", (run == "lancegs") ? kLanceGsApple : kSlirpApple, kNetPort));
        error          = CassoExplorerLinkChoices::ValidateAddressFor (LinkTransport::Udp, fields.address);
        Assert::IsTrue (error.empty(), error.c_str());

        settings = LinkWizardRoutes::MakeSettings (checklist, fields);
        disk     = MakeSavedDisk (checklist, settings, size);
        Assert::IsTrue (settings.transport == LinkTransport::Udp, L"MakeSettings returns a UDP connection");
        Assert::IsTrue (size == LinkDiskChoices::Size::Disk525, L"a 140K disk for a //e");

        PrepareFolder (folder);
        EmulatorLink::WriteHostFile (folder / "casso-link.dsk", disk);
        EmulatorLink::WriteHostFile (folder / "d2.dsk", blank);

        emulator.stopCommand = EmulatorLink::MakeTargetCommand (L"Wsl.ps1", L"-Stop");
        emulator.Start (EmulatorLink::MakeTargetCommand (L"Wsl.ps1", std::format (L"-Target {} -Disk1 \"{}\" -Disk2 \"{}\"",
                                                                                  (run == "lancegs") ? L"LanceGs" : L"Uthernet",
                                                                                  (folder / "casso-link.dsk").wstring(), (folder / "d2.dsk").wstring())),
                        folder);

        settings.address = std::format ("{}:{}", address, kNetPort);

        session = std::make_unique<CassoLinkSession> (factory, linkFolder, fileIo, sink);
        session->SetConnectTimeout (kConnectMs);
        AssertSucceeded (session->Start (settings));

        isReady = sink.WaitForState (LinkState::Ready, kConnectMs);
        session.reset();

        Assert::IsTrue (isReady, Widen (std::format ("the //e boots the wizard's disk with the card at {} and connects", TextEncoding::WideToNarrow (fields.address))).c_str());
    }


    //  MAME's null modem at `baud`, in a configuration folder for the
    //  machine, since the speed is a machine setting.
    static void  WriteNullModemConfig (const std::filesystem::path & folder, const char * machine, const char * tag, DWORD baud)
    {
        constexpr int    kValue115200 = 13;
        constexpr int    kValue19200  = 9;
        constexpr int    kValue9600   = 7;
        constexpr DWORD  kBaud19200   = 19200;
        int              value        = (baud == kAdtProFirst) ? kValue115200 : (baud == kBaud19200) ? kValue19200 : kValue9600;
        std::ofstream    cfg;



        std::filesystem::create_directories (folder);
        cfg.open (folder / std::format ("{}.cfg", machine));
        cfg << "<?xml version=\"1.0\"?>\n<mameconfig version=\"10\">\n    <system name=\"" << machine << "\">\n        <input>\n";

        for (const char * which : { "TXBAUD", "RXBAUD" })
        {
            cfg << "            <port tag=\"" << tag << ":RS232_" << which << "\" type=\"CONFIG\" mask=\"255\" defvalue=\"7\" value=\"" << value << "\" />\n";
        }

        cfg << "        </input>\n    </system>\n</mameconfig>\n";
    }


    //  The ADTPro page's steps for an Apple /// as keys: no startup menu,
    //  Configure with the baud rate the page prints, Receive with the file
    //  name, and drive 2. ADTPro's BAUD RATE starts at 115,200 and the right
    //  arrow alternates it with 19,200.
    static std::vector<Action>  MakeAdtProActions (DWORD baud, const std::string & fileName)
    {
        int                  frame   = kAdtProFrame;
        std::vector<Action>  actions;



        actions.push_back ({ frame, "snap", "" });
        actions.push_back ({ frame += kFps, "post", "G" });
        actions.push_back ({ frame += kStepFrames, "tap", kDownArrow });

        if (baud != kAdtProFirst)
        {
            actions.push_back ({ frame += kFps, "tap", kRightArrow });
        }

        actions.push_back ({ frame += kFps, "snap", "" });
        actions.push_back ({ frame += kFps, "tap", "Return" });
        actions.push_back ({ frame += kStepFrames, "post", "R" });
        actions.push_back ({ frame += kStepFrames, "snap", "" });
        actions.push_back ({ frame += kFps, "post", fileName + "\r" });
        actions.push_back ({ frame += kStepFrames, "snap", "" });
        actions.push_back ({ frame += kFps, "tap", kDownArrow });
        actions.push_back ({ frame += kFps, "snap", "" });
        actions.push_back ({ frame += kFps, "tap", "Return" });
        actions.push_back ({ frame += kStepFrames, "snap", "" });
        return actions;
    }


    //  E. ADTPro on an Apple ///: ADTPro's SOS disk, from
    //  CASSO_ADTPRO_SOS_DISK and copied to the test's folder, boots in
    //  MAME's apple3, the ADTPro page's steps are typed, and the CassoLink
    //  SOS disk the wizard offers on MakeAdtProSettings's connection is
    //  received whole into drive 2. The offer is done once ADTPro
    //  acknowledges the last block, after it writes the blocks it buffered.
    TEST_METHOD (TheApple3AdtProRoute_SendsTheSosDisk)
    {
        std::string                  source    = EmulatorLink::GetSetting ("CASSO_ADTPRO_SOS_DISK");
        std::filesystem::path        folder    = std::filesystem::temp_directory_path() / "CassoWizardApple3AdtPro";
        LinkWizardChecklist          checklist = MakeApple3Checklist();
        LinkWizardConnectionFields   fields    = MakeFields();
        CassoLinkSettings            settings;
        std::vector<std::wstring>    steps;
        std::string                  fileName  = TextEncoding::WideToNarrow (LinkWizardAdtProPage::kpszFile140);
        std::vector<Byte>            disk;
        std::vector<Byte>            blank (kDiskBytes, 0);
        std::string                  reason;
        EmulatorLink::Process        emulator;
        SocketFactory                factory;
        InMemoryCassoLinkFolder      linkFolder;
        FakeDiskFileIo               fileIo;
        LinkOfferProgress            progress;
        ULONGLONG                    deadline  = 0;



        if (EmulatorLink::GetSetting ("CASSO_MAME_APPLE3").empty() || source.empty())
        {
            Logger::WriteMessage ("NOT RUN: set CASSO_MAME_APPLE3 and CASSO_ADTPRO_SOS_DISK to run the wizard's ADTPro route on the Apple ///\n");
            return;
        }

        checklist.hasAdtProDisk = true;
        AssertRoute (checklist, LinkWizardRoute::AdtPro);
        Assert::IsFalse (LinkWizardAdtProPage::HasStartupMenu (checklist), L"no startup menu on the Apple ///");

        settings = LinkWizardRoutes::MakeAdtProSettings (checklist, fields);
        steps    = LinkWizardAdtProPage::GetSteps (checklist, LinkWizardRoutes::GetAdtProMedium (checklist), settings.baud, {}, LinkWizardAdtProPage::kpszFile140);
        Assert::IsTrue (settings.transport == LinkTransport::AdtProServer, L"an ADTPro-compatible server");
        Assert::IsTrue (steps.size() > 2 && steps[1] == L"2. Press G to choose Configure.", L"Configure right after the boot, with no startup menu");
        Assert::IsTrue (std::find (steps.begin(), steps.end(), L"3. Use the arrow keys to set COMMS DEVICE to /// SERIAL.") != steps.end(), L"/// SERIAL");
        Assert::IsTrue (std::find (steps.begin(), steps.end(), L"6. Press R to choose Receive.") != steps.end(), L"R for Receive");
        AssertSucceeded (MakeSosDisk (LinkWizardRoutes::MakeSettings (checklist, fields), disk, reason));

        PrepareFolder (folder);
        std::filesystem::copy_file (source, folder / "adtpro-sos.dsk");
        EmulatorLink::WriteHostFile (folder / "blank.dsk", blank);
        WriteNullModemConfig (folder / "cfg", "apple3", ":rs232:null_modem", settings.baud);
        WriteScript (folder / "driver.lua", folder / "screen.txt", folder / "typed.txt", MakeAdtProActions (settings.baud, fileName), false);
        StartMame (emulator, std::format (L"apple3 -cfg_directory \"{}\" -rs232 null_modem", (folder / "cfg").wstring()),
                   std::format (L"-flop1 \"{}\" -flop2 \"{}\"", (folder / "adtpro-sos.dsk").wstring(), (folder / "blank.dsk").wstring()), folder, folder / "driver.lua");

        {
            CassoLinkConnections  connections (factory, linkFolder, fileIo);

            connections.SetLogFolder (folder / "log");
            connections.SetWizardLink (&settings);
            AssertSucceeded (connections.Start (settings.name));
            AssertSucceeded (connections.OfferDisk (settings.name, fileName, disk));

            deadline = GetTickCount64() + kTransferMs;

            do
            {
                std::this_thread::sleep_for (std::chrono::milliseconds (kRetryMs));
                progress = connections.GetOfferProgress (settings.name);
            }
            while (!progress.isDone && GetTickCount64() < deadline);

            for (const CassoLinkConnections::Activity & activity : connections.GetActivity())
            {
                Logger::WriteMessage ((TextEncoding::WideToNarrow (activity.text) + "\n").c_str());
            }

            connections.SetWizardLink (nullptr);
        }

        Assert::IsTrue (progress.isDone && progress.blocksSent == progress.totalBlocks,
                        Widen (std::format ("ADTPro receives the SOS disk at {} baud ({} of {} blocks); snapshots in {}", settings.baud, progress.blocksSent, progress.totalBlocks, folder.string())).c_str());
    }


    //  F. ADTPro on a IIgs: ADTPro's disk boots from MAME's apple2gs's
    //  5.25" drive 1, and the ADTPro page's serial steps for the checklist
    //  are typed: the startup menu key, Configure with COMMS DEVICE and BAUD
    //  RATE as the page prints them, Receive with the file name, and drive 2.
    //  The CassoLink disk the wizard offers on MakeAdtProSettings's
    //  connection is received whole.
    TEST_METHOD (TheIIgsAdtProRoute_SendsTheDisk)
    {
        std::filesystem::path        folder    = std::filesystem::temp_directory_path() / "CassoWizardIIgsAdtPro";
        LinkWizardChecklist          checklist = MakeCableChecklist (AppleModel::AppleIIgs);
        LinkWizardConnectionFields   fields    = MakeFields();
        LinkWizardMedium             medium    = LinkWizardMedium::SerialCable;
        CassoLinkSettings            settings;
        std::vector<std::wstring>    steps;
        std::string                  key;
        std::string                  device;
        std::string                  fileName  = TextEncoding::WideToNarrow (LinkWizardAdtProPage::kpszFile140);
        std::vector<Byte>            adtPro;
        std::vector<Byte>            disk;
        std::vector<Byte>            blank (kDiskBytes, 0);
        std::vector<Action>          actions;
        int                          frame     = kAdtProFrame;
        FixtureProvider              fixtures;
        EmulatorLink::Process        emulator;
        SocketFactory                factory;
        InMemoryCassoLinkFolder      linkFolder;
        FakeDiskFileIo               fileIo;
        LinkOfferProgress            progress;
        ULONGLONG                    deadline  = 0;



        if (EmulatorLink::GetSetting ("CASSO_IIGS_EMULATOR") != "mame")
        {
            Logger::WriteMessage ("NOT RUN: set CASSO_IIGS_EMULATOR to mame to run the wizard's ADTPro route on the IIgs\n");
            return;
        }

        checklist.hasAdtProDisk = true;
        fields.speedIndex       = CassoExplorerLinkChoices::GetSpeedIndex (GetAdtProIIgsBaud());
        AssertRoute (checklist, LinkWizardRoute::AdtPro);
        Assert::IsTrue (LinkWizardRoutes::GetAdtProMedium (checklist) == medium, L"a serial cable");
        Assert::IsTrue (LinkWizardAdtProPage::HasStartupMenu (checklist), L"ADTPro's startup menu on a IIgs");
        Assert::IsTrue (LinkWizardRoutes::GetDiskSize (checklist, LinkWizardRoute::AdtPro) == LinkDiskChoices::Size::Disk525, L"a 5.25 inch disk");

        settings = LinkWizardRoutes::MakeAdtProSettings (checklist, fields);
        key      = TextEncoding::WideToNarrow (LinkWizardAdtProPage::GetStartupKey (medium));
        device   = TextEncoding::WideToNarrow (LinkWizardAdtProPage::GetCommsDevice (checklist));
        steps    = LinkWizardAdtProPage::GetSteps (checklist, medium, settings.baud, {}, LinkWizardAdtProPage::kpszFile140);
        Assert::IsTrue   (settings.transport == LinkTransport::AdtProServer, L"an ADTPro-compatible server");
        Assert::IsTrue   (device.starts_with ("IIGS MODEM"), Widen (device).c_str());
        Assert::IsTrue   (steps.size() > 4, L"the page's steps");
        Assert::AreEqual (std::format (L"2. At ADTPro's startup menu, press {}.", Widen (key)), steps[1]);
        Assert::AreEqual (std::wstring (L"3. Press G to choose Configure."), steps[2]);
        Assert::AreEqual (std::format (L"4. Use the arrow keys to set COMMS DEVICE to {}.", Widen (device)), steps[3]);
        Assert::AreEqual (std::format (L"5. Set BAUD RATE to {}.", settings.baud), steps[4]);
        AssertSucceeded  (LinkProgram::BuildUniversalBootDisk (CassoLinkShimBuilder::MakeShimOptions (CassoLinkShimBuilder::GetPcName(), LinkWizardRoutes::MakeSettings (checklist, fields)), disk));
        AssertSucceeded  (fixtures.OpenFixture ("CassoLink/ADTPRO-2.1.0.DSK", adtPro));

        actions.push_back ({ frame, "snap", "" });
        actions.push_back ({ frame += kFps, "post", key });
        actions.push_back ({ frame += kStepFrames, "post", "G" });
        actions.push_back ({ frame += kStepFrames, "seek", "IIGS MODEM" });
        actions.push_back ({ frame += kFps, "ctrl", kCtrlDown });

        if (settings.baud != kAdtProFirst)
        {
            actions.push_back ({ frame += kFps, "ctrl", kCtrlRight });
        }

        actions.push_back ({ frame += kFps, "snap", "" });
        actions.push_back ({ frame += kFps, "tap", "Return" });
        actions.push_back ({ frame += kStepFrames, "post", "R" });
        actions.push_back ({ frame += kStepFrames, "post", fileName + "\r" });
        actions.push_back ({ frame += kStepFrames, "snap", "" });
        actions.push_back ({ frame += kFps, "pick", kBlankDriveRow });
        actions.push_back ({ frame += kFps, "snap", "" });
        actions.push_back ({ frame += kFps, "tap", "Return" });
        actions.push_back ({ frame += kStepFrames, "snap", "" });

        PrepareFolder (folder);
        EmulatorLink::WriteHostFile (folder / "adtpro.dsk", adtPro);
        EmulatorLink::WriteHostFile (folder / "blank.dsk", blank);
        WriteNullModemConfig (folder / "cfg", "apple2gs", ":modem:null_modem", settings.baud);
        WriteScript (folder / "driver.lua", folder / "screen.txt", folder / "typed.txt", actions, true);
        StartMame (emulator, std::format (L"apple2gs -cfg_directory \"{}\" -modem null_modem", (folder / "cfg").wstring()),
                   std::format (L"-flop1 \"{}\" -flop2 \"{}\"", (folder / "adtpro.dsk").wstring(), (folder / "blank.dsk").wstring()), folder, folder / "driver.lua");

        {
            CassoLinkConnections  connections (factory, linkFolder, fileIo);

            connections.SetLogFolder (folder / "log");
            connections.SetWizardLink (&settings);
            AssertSucceeded (connections.Start (settings.name));
            AssertSucceeded (connections.OfferDisk (settings.name, fileName, disk));

            deadline = GetTickCount64() + kTransferMs;

            do
            {
                std::this_thread::sleep_for (std::chrono::milliseconds (kRetryMs));
                progress = connections.GetOfferProgress (settings.name);
            }
            while (!progress.isDone && GetTickCount64() < deadline);

            for (const CassoLinkConnections::Activity & activity : connections.GetActivity())
            {
                Logger::WriteMessage ((TextEncoding::WideToNarrow (activity.text) + "\n").c_str());
            }

            connections.SetWizardLink (nullptr);
        }

        Assert::IsTrue (progress.isDone && progress.blocksSent == progress.totalBlocks,
                        Widen (std::format ("ADTPro receives the disk at {} baud ({} of {} blocks, {} bytes sent); {}", settings.baud, progress.blocksSent, progress.totalBlocks, factory.sent.load(), DescribeScreen (folder))).c_str());
    }
};
