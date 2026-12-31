#include "Pch.h"
#include "Config/DiskSettings.h"
#include "Core/MachineConfig.h"
#include "Core/JsonParser.h"
#include "Machines/MachineDefinitions.h"
#include "HResultAssert.h"
#include "Machines/IMachine.h"
#include "Core/TextEncoding.h"
#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Ui/Settings/SettingsPanelState.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConfigTests
//
//  Validates the v2 machine config schema:
//    ram[], systemRom, characterRom, internalDevices[], slots[]
//
//  The loads that resolve a ROM write it to the system temp folder, so they
//  are in the scenario suite's MachineConfigTests.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MachineConfigTests)
{
public:

    //  Each drive is empty, on a slot's card, on a built-in port and in a
    //  //c disk port's chain, and its device stays.
    TEST_METHOD (RemoveDiskImages_EmptiesEveryDrive)
    {
        MachineConfig  config;
        SlotConfig     slot;
        PortConfig     drive;
        PortConfig     port;



        drive.device = "a-drive";
        drive.image  = "a.po";

        port       = drive;
        port.chain = { drive, drive };
        slot.ports = { drive, drive };

        config.slots = { slot };
        config.ports = { port };

        config.RemoveDiskImages();

        for (const PortConfig & entry : { config.slots[0].ports[0], config.slots[0].ports[1], config.ports[0], config.ports[0].chain[0], config.ports[0].chain[1] })
        {
            Assert::AreEqual (std::string(),           entry.image);
            Assert::AreEqual (std::string ("a-drive"), entry.device);
        }
    }


    TEST_METHOD (Load_ZRam_DefaultsToNone)
    {
        std::string            json  = MinimalJson();
        MachineConfig          config;
        std::string            error;
        std::vector<fs::path>  paths = { "/mock" };



        AssertSucceeded (MachineConfigLoader::Load (json, "Apple2Plus", paths, MockResolveNone, config, error, MissingRomPolicy::Allow),
                         TextEncoding::NarrowToWide (error).c_str());
        Assert::AreEqual (0, config.zramModel);
        Assert::AreEqual (0, config.zramKB);

        json.insert (json.find ('{') + 1, "\"zramModel\": 3, \"zramKB\": 768,");

        AssertSucceeded (MachineConfigLoader::Load (json, "Apple2Plus", paths, MockResolveNone, config, error, MissingRomPolicy::Allow),
                         TextEncoding::NarrowToWide (error).c_str());
        Assert::AreEqual (3,   config.zramModel);
        Assert::AreEqual (768, config.zramKB);
    }



    TEST_METHOD (Load_AuxCard_DefaultsToNone)
    {
        std::string            json  = MinimalJson();
        MachineConfig          config;
        std::string            error;
        std::vector<fs::path>  paths = { "/mock" };



        AssertSucceeded (MachineConfigLoader::Load (json, "Apple2Plus", paths, MockResolveNone, config, error, MissingRomPolicy::Allow),
                         TextEncoding::NarrowToWide (error).c_str());
        Assert::AreEqual (std::string(), config.auxCard);

        json.insert (json.find ('{') + 1, "\"auxCard\": \"premium-softcard\",");

        AssertSucceeded (MachineConfigLoader::Load (json, "Apple2Plus", paths, MockResolveNone, config, error, MissingRomPolicy::Allow),
                         TextEncoding::NarrowToWide (error).c_str());
        Assert::AreEqual (std::string (kpszPremiumSoftCard), config.auxCard);
    }


    TEST_METHOD (Load_MissingRom_ReturnsClearError)
    {
        std::string   json = MinimalJson();
        MachineConfig config;
        std::string   error;

        std::vector<fs::path> paths = { "/mock" };
        HRESULT hr = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveNone,
                                                config, error);

        AssertFailed (hr,
            L"Load should fail when ROM not found");
        Assert::IsTrue (error.find ("ROM file not found") != std::string::npos,
            L"Error message must mention 'ROM file not found'");
    }

    TEST_METHOD (Load_MissingRomAllowed_LeavesThePathEmpty)
    {
        std::string            json  = MinimalJson();
        MachineConfig          config;
        std::string            error;
        std::vector<fs::path>  paths = { "/mock" };



        AssertSucceeded (MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveNone, config, error, MissingRomPolicy::Allow),
                         TextEncoding::NarrowToWide (error).c_str());
        Assert::IsFalse (config.systemRom.file.empty());
        Assert::IsTrue  (config.systemRom.resolvedPath.empty());
    }

    TEST_METHOD (Load_MissingName_ReturnsError)
    {
        MachineConfig          config;
        std::string            error;
        std::vector<fs::path>  paths;



        std::string json = R"({ "cpu": "6502" })";

        HRESULT hr = MachineConfigLoader::Load (json, "TestMachine", paths, config, error);

        AssertFailed (hr,
            L"Missing 'name' field should cause failure");
        Assert::IsTrue (error.find ("name") != std::string::npos,
            L"Error should mention 'name'");
    }

    TEST_METHOD (Load_InvalidCpu_ReturnsError)
    {
        MachineConfig          config;
        std::string            error;
        std::vector<fs::path>  paths;



        std::string json = R"({
            "name": "Test",
            "cpu": "z80",
            "timing": {
                "videoStandard": "ntsc",
                "clockSpeed": 1023000,
                "cyclesPerScanline": 65
            },
            "ram": [],
            "systemRom": { "address": "0xD000", "file": "Apple2Plus.rom" },
            "internalDevices": [],
            "video": { "modes": [] },
            "keyboard": { "type": "test" }
        })";


        HRESULT hr = MachineConfigLoader::Load (json, "TestMachine", paths, config, error);

        AssertFailed (hr,
            L"Invalid CPU 'z80' should cause failure");
        Assert::IsTrue (error.find ("z80") != std::string::npos,
            L"Error should mention the invalid CPU type");
    }

    ////////////////////////////////////////////////////////////////////////////
    //
    //  CollectRomFiles
    //
    //  CollectRomFiles is the pre-flight pass AssetBootstrap uses to
    //  decide which ROM files (if any) need downloading. Lock down
    //  exactly which references it picks up so the in-app downloader
    //  can never silently miss a ROM the loader will later require.
    //
    ////////////////////////////////////////////////////////////////////////////

    TEST_METHOD (CollectRomFiles_SystemRomOnly_ReturnsOneFile)
    {
        std::string              json = MinimalJson();
        std::vector<std::string> files;
        std::string              error;

        HRESULT hr = MachineConfigLoader::CollectRomFiles (json, files, error);

        AssertSucceeded (hr,
            std::format (L"CollectRomFiles should succeed: {}",
                TextEncoding::NarrowToWide (error)).c_str());
        Assert::AreEqual (size_t (1), files.size(),
            L"Minimal config has only systemRom");
        Assert::AreEqual (std::string ("Apple2Plus.rom"), files[0],
            L"systemRom.file must be returned");
    }

    TEST_METHOD (CollectRomFiles_WithCharacterRom_ReturnsBoth)
    {
        std::string              json  = JsonWithCharRom();
        std::vector<std::string> files;
        std::string              error;

        HRESULT hr = MachineConfigLoader::CollectRomFiles (json, files, error);

        AssertSucceeded (hr);
        Assert::AreEqual (size_t (2), files.size(),
            L"systemRom + characterRom = 2 files");
        Assert::AreEqual (std::string ("Apple2.rom"),       files[0]);
        Assert::AreEqual (std::string ("Apple2_Video.rom"), files[1]);
    }

    TEST_METHOD (CollectRomFiles_WithSlotRoms_IncludesAll)
    {
        std::string              json  = JsonWithSlotRom();
        std::vector<std::string> files;
        std::string              error;

        HRESULT hr = MachineConfigLoader::CollectRomFiles (json, files, error);

        AssertSucceeded (hr);
        Assert::AreEqual (size_t (3), files.size(),
            L"system + character + 1 slot ROM = 3 files");
        Assert::AreEqual (std::string ("Apple2e.rom"),       files[0]);
        Assert::AreEqual (std::string ("Apple2e_Video.rom"), files[1]);
        Assert::AreEqual (std::string ("Disk2.rom"),         files[2]);
    }

    TEST_METHOD (CollectRomFiles_MalformedJson_ReturnsError)
    {
        std::vector<std::string>  files;
        std::string               error;
        HRESULT                   hr    = S_OK;



        std::string              json  = "{ not valid json";

        hr = MachineConfigLoader::CollectRomFiles (json, files, error);

        AssertFailed (hr,
            L"Malformed JSON must surface as an error");
        Assert::IsTrue (files.empty(),
            L"On parse failure no files should be reported");
    }


    static SlotConfig MakeSlot (int slot, const std::string & device, bool enabled)
    {
        SlotConfig  s;

        s.slot    = slot;
        s.device  = device;
        s.enabled = enabled;
        return s;
    }


    TEST_METHOD (HasEnabledSlotDevice_MatchesEnabledOnly)
    {
        MachineConfig  config;

        config.slots.push_back (MakeSlot (1, "parallel-printer", true));
        config.slots.push_back (MakeSlot (6, "disk-ii",          true));

        Assert::IsTrue  (config.HasEnabledSlotDevice ("parallel-printer"), L"an enabled slot matches");
        Assert::IsTrue  (config.HasEnabledSlotDevice ("disk-ii"),          L"other enabled slots match too");
        Assert::IsFalse (config.HasEnabledSlotDevice ("mockingboard"),     L"an absent device does not match");
    }


    TEST_METHOD (HasEnabledSlotDevice_IgnoresDisabledSlot)
    {
        MachineConfig  config;

        // A slot the user disabled in Machine configuration must not count.
        config.slots.push_back (MakeSlot (1, "parallel-printer", false));

        Assert::IsFalse (config.HasEnabledSlotDevice ("parallel-printer"),
                         L"a disabled slot does not count as connected");
    }


    //  A parallel card listing nothing has the printer. Every enabled
    //  connector that has it is listed: the cards by slot, then the //c's
    //  ports.
    TEST_METHOD (GetPrinterConnections_ListsEveryConnectorWithThePrinter)
    {
        using Kind = PrinterConnection::Kind;

        MachineConfig  config;
        SlotConfig     serial = MakeSlot (2, kpszSuperSerialCardDevice, true);
        PortConfig     port1;
        PortConfig     port2;



        serial.ports = { PortConfig { "", kpszImageWriterDevice, "" } };
        config.slots.push_back (serial);
        config.slots.push_back (MakeSlot (1, kpszParallelPrinterDevice, true));

        Assert::IsTrue (config.GetPrinterConnections() == std::vector<PrinterConnection> { { Kind::ParallelCard, 1 }, { Kind::SerialCard, 2 } }, L"both cards, by slot");

        config.slots[1].ports = { PortConfig {} };
        Assert::IsTrue (config.GetPrinterConnections() == std::vector<PrinterConnection> { { Kind::SerialCard, 2 } }, L"an empty parallel connector");

        config.slots[0].enabled = false;
        Assert::IsTrue (config.GetPrinterConnections().empty(), L"a turned-off card isn't listed");

        port1.name   = "serial1";
        port1.device = kpszImageWriterDevice;
        port2.name   = "serial2";
        port2.device = kpszImageWriterDevice;
        config.slots.clear();
        config.ports.push_back (port2);
        config.ports.push_back (port1);
        Assert::IsTrue (config.GetPrinterConnections() == std::vector<PrinterConnection> { { Kind::SerialPort, 1 }, { Kind::SerialPort, 2 } }, L"both of a //c's ports");
    }

    TEST_METHOD (HasEnabledSlotDevice_EmptyConfigHasNone)
    {
        MachineConfig  config;   // slotless (like the //c)

        Assert::IsFalse (config.HasEnabledSlotDevice ("parallel-printer"),
                         L"a slotless machine has no printer");
    }


    //
    //  The rule the whole feature rests on: a card that declares NO ports has
    //  not been described yet, not emptied. Reading an absent list as zero
    //  would take the drives away from every config written before the key
    //  existed -- which is all of them.
    //
    TEST_METHOD (AttachedDiskIiDriveCount_UndeclaredPortsMeanTheRealCardsTwo)
    {
        MachineConfig  config;
        SlotConfig     slot;

        slot.slot   = 6;
        slot.device = "disk-ii";
        config.slots.push_back (slot);

        Assert::AreEqual (2, config.AttachedDiskIiDriveCount(),
            L"A Disk ][ with no ports declared has the two drives it "
            L"has always behaved as having.");
    }


    TEST_METHOD (AttachedDiskIiDriveCount_CountsOnlyOccupiedConnectors)
    {
        MachineConfig  config;
        SlotConfig     slot;

        slot.slot   = 6;
        slot.device = "disk-ii";
        slot.ports.push_back ({ "", "disk-ii-drive" });
        slot.ports.push_back ({ "", "" });               // connector, no drive
        config.slots.push_back (slot);

        Assert::AreEqual (1, config.AttachedDiskIiDriveCount(),
            L"The card still has two connectors; only one has a drive.");
    }


    TEST_METHOD (AttachedDiskIiDriveCount_ADetachedPairReportsZero)
    {
        MachineConfig  config;
        SlotConfig     slot;

        slot.slot   = 6;
        slot.device = "disk-ii";
        slot.ports.push_back ({ "", "" });
        slot.ports.push_back ({ "", "" });
        config.slots.push_back (slot);

        Assert::AreEqual (0, config.AttachedDiskIiDriveCount(),
            L"A card with both connectors empty has no drives -- which is "
            L"the point of being able to detach one at all.");
    }


    TEST_METHOD (AttachedDiskIiDriveCount_IgnoresADisabledCard)
    {
        MachineConfig  config;
        SlotConfig     slot;

        slot.slot    = 6;
        slot.device  = "disk-ii";
        slot.enabled = false;
        config.slots.push_back (slot);

        Assert::AreEqual (0, config.AttachedDiskIiDriveCount(),
            L"A card the user turned off in Machine configuration is not "
            L"present, so neither are its drives.");
    }


    //  Slot 6's saved disks have the keys they had before a machine could have
    //  two Disk II cards.
    TEST_METHOD (GetDiskPathKey_HasTheSlotForASecondCard)
    {
        Assert::AreEqual (std::string ("disk1Path"),      DiskSettings::GetDiskPathKey (6, 0));
        Assert::AreEqual (std::string ("disk2Path"),      DiskSettings::GetDiskPathKey (6, 1));
        Assert::AreEqual (std::string ("slot5Disk1Path"), DiskSettings::GetDiskPathKey (5, 0));
        Assert::AreEqual (std::string ("slot5Disk2Path"), DiskSettings::GetDiskPathKey (5, 1));
    }


    //  The second drive that Settings connects is the main card's.
    TEST_METHOD (TwoDiskIiCards_TheMainCardsDrivesAreCountedAndConnected)
    {
        MachineConfig  config;
        SlotConfig     slot;

        slot.device = "disk-ii";
        slot.slot   = 5;
        config.slots.push_back (slot);
        slot.slot   = 6;
        config.slots.push_back (slot);

        Assert::AreEqual (2, config.AttachedDiskIiDriveCount());

        Assert::IsTrue   (config.SetDiskIiPortAttached (1, false));
        Assert::AreEqual (1, config.AttachedDiskIiDriveCount());
        Assert::IsTrue   (config.IsDiskDriveAttached (5, 1), L"slot 5's drive 2");
    }


    TEST_METHOD (SetSerialDevice_ChangesTheCardInTheSlotOrTheBuiltInPort)
    {
        MachineConfig  config;
        SlotConfig     slot;



        slot.device = kpszSuperSerialCardDevice;
        slot.slot   = 2;
        config.slots.push_back (slot);
        config.ports.push_back ({ "serial1", kpszImageWriterDevice });

        Assert::IsTrue   (config.SetSerialDevice (2, kpszSerialFileOut, "C:\\out.txt"));
        Assert::AreEqual ((size_t) 1, config.slots[0].ports.size());
        Assert::AreEqual (std::string (kpszSerialFileOut), config.slots[0].ports[0].device);
        Assert::AreEqual (std::string ("C:\\out.txt"),     config.slots[0].ports[0].path);

        Assert::IsTrue   (config.SetSerialDevice (1, "com:COM3", ""));
        Assert::AreEqual (std::string ("com:COM3"), config.ports[0].device);

        Assert::IsFalse  (config.SetSerialDevice (3, "com:COM3", ""), L"no port 3");
    }


    //  The Apple ///'s one port, "serial", is port 1.
    TEST_METHOD (SetSerialDevice_SetsTheApple3Port)
    {
        MachineConfig  config;



        config.ports = { PortConfig { "serial", "", "" } };

        Assert::IsTrue   (config.SetSerialDevice (1, kpszSerialFileOut, "C:\\out.txt"));
        Assert::AreEqual (std::string (kpszSerialFileOut), config.ports[0].device);
        Assert::AreEqual (std::string ("C:\\out.txt"),     config.ports[0].path);
        Assert::IsFalse  (config.SetSerialDevice (2, "com:COM3", ""), L"no port 2");
    }


    TEST_METHOD (SetSerialCardSwitches_IgnoresACardThatIsTurnedOff)
    {
        MachineConfig  config;
        SlotConfig     slot;



        slot.device  = kpszSuperSerialCardDevice;
        slot.slot    = 2;
        slot.enabled = false;
        config.slots.push_back (slot);

        Assert::IsFalse (config.SetSerialCardSwitches (2, "on", "off"));
        Assert::IsTrue  (config.slots[0].switchesSw1.empty());
    }


    TEST_METHOD (AttachedDiskIiDriveCount_SlotlessMachineHasNoCardedDrives)
    {
        MachineConfig  config;   // the //c: built-in drive, no slots

        Assert::AreEqual (0, config.AttachedDiskIiDriveCount(),
            L"The //c's drives are not on a card, so this query reports "
            L"nothing about them.");
    }


    TEST_METHOD (FindPort_NamesTheBackPanelConnectorOrNothing)
    {
        MachineConfig  config;

        config.ports.push_back ({ "disk",     "" });
        config.ports.push_back ({ "joystick", "apple2-joystick" });

        Assert::IsTrue (config.FindPort ("disk") != nullptr,
            L"A declared connector must be findable even when unoccupied.");
        Assert::IsTrue (config.FindPort ("disk")->device.empty());
        Assert::AreEqual (std::string ("apple2-joystick"),
                          config.FindPort ("joystick")->device);
        Assert::IsTrue (config.FindPort ("serial1") == nullptr,
            L"A connector the machine does not have is absent, which is a "
            L"different result from present-and-empty.");
    }


    //  A SIDER'S PORTS ARE SAVED AS THEY WERE LOADED.
    TEST_METHOD (SiderCard_LoadAndSave_RoundTrip)
    {
        SettingsPanelState   st;
        JsonValue            machine;
        JsonParseError       parseError;
        std::string          text;
        JsonWriter::Options  opts;
        const char         * json = R"JSON({
            "$cassoMachineVersion": 1,
            "name": "TestMachine",
            "internalDevices": [ { "type": "keyboard" } ],
            "slots": [ { "slot": 7, "device": "sider-card", "rom": "xebec-103684c.rom",
                         "ports": [ { "device": "sider-20mb", "image": "C:/Disks/Sider.sider" },
                                    { "device": "sider-10mb", "image": "C:/Disks/Sider2.sider" } ] } ]
        })JSON";



        AssertSucceeded (JsonParser::Parse (json, machine, parseError));
        AssertSucceeded (st.LoadFromMachine ("Apple2eEnhanced", machine, machine));

        opts.fPretty = false;
        AssertSucceeded (JsonWriter::Write (st.BuildCurrentJson(), opts, text));

        Assert::IsTrue (text.find (R"("device":"sider-card")") != std::string::npos, TextEncoding::NarrowToWide (text).c_str());
        Assert::IsTrue (text.find (R"({"device":"sider-20mb","image":"C:/Disks/Sider.sider"})") != std::string::npos, TextEncoding::NarrowToWide (text).c_str());
        Assert::IsTrue (text.find (R"({"device":"sider-10mb","image":"C:/Disks/Sider2.sider"})") != std::string::npos, TextEncoding::NarrowToWide (text).c_str());
    }


    ////////////////////////////////////////////////////////////////////////
    //
    //  Super Serial Card slot keys: `firmware`, `switches` and a port `path`.
    //
    //  The firmware is optional in a way `rom` is not: a missing or
    //  wrong-size file must load, with the reason in the slot. The
    //  present case resolves to a fixture that happens to be 2 KB (the ][
    //  character ROM), so no test writes a file.
    //
    ////////////////////////////////////////////////////////////////////////

    static std::string MakeSscJson()
    {
        return R"({
            "name": "Test",
            "cpu": "6502",
            "timing": { "videoStandard": "ntsc", "clockSpeed": 1023000, "cyclesPerScanline": 65 },
            "ram": [],
            "systemRom": { "address": "0xD000", "file": "Apple2Plus.rom" },
            "internalDevices": [],
            "slots": [
                { "slot": 2, "device": "super-serial-card", "firmware": "SSC.rom", "enabled": false,
                  "switches": { "sw1": "on on on on off on on", "sw2": "off off off off off on off" },
                  "ports": [ { "device": "serial-file-out", "path": "C:\\serial.txt" } ] }
            ],
            "video": { "modes": [] },
            "keyboard": { "type": "test" }
        })";
    }

    TEST_METHOD (Load_LegacySerialDevicesTakeTheirDefaults)
    {
        JsonValue       tcp;
        JsonValue       modem;
        JsonParseError  error;

        AssertSucceeded (JsonParser::Parse (R"({ "host": "peer.example.org" })", tcp, error));
        AssertSucceeded (JsonParser::Parse (R"({})", modem, error));

        Assert::AreEqual (std::string ("tcp:peer.example.org:1977"), MachineConfigLoader::ReadSerialDevice (tcp, "serial-tcp"));
        Assert::AreEqual (std::string ("modem"),                     MachineConfigLoader::ReadSerialDevice (modem, "serial-modem"));
        Assert::AreEqual (std::string ("serial-loopback"),           MachineConfigLoader::ReadSerialDevice (tcp, "serial-loopback"));
    }

    TEST_METHOD (CollectRomFiles_DoesNotListSlotFirmware)
    {
        std::vector<std::string>  files;
        std::string               error;
        HRESULT                   hr = MachineConfigLoader::CollectRomFiles (MakeSscJson(), files, error);

        AssertSucceeded (hr);
        Assert::IsTrue (std::find (files.begin(), files.end(), "SSC.rom") == files.end(),
            L"optional firmware is never listed by the startup download dialog");
        Assert::IsTrue (std::find (files.begin(), files.end(), "Apple2Plus.rom") != files.end(),
            L"the scan itself ran");
    }
private:

    static fs::path MockResolveNone (
        const std::vector<fs::path> &,
        const fs::path              &)
    {
        return {};
    }

    static std::string MinimalJson()
    {
        return R"({
            "name": "TestMachine",
            "cpu": "6502",
            "timing": {
                "videoStandard": "ntsc",
                "clockSpeed": 1023000,
                "cyclesPerScanline": 65
            },
            "ram": [
                { "address": "0x0000", "size": "0xC000" }
            ],
            "systemRom": { "address": "0xD000", "file": "Apple2Plus.rom" },
            "internalDevices": [
                { "type": "apple2-family-keyboard" },
                { "type": "apple2-family-speaker" },
                { "type": "apple2-family-softswitches" }
            ],
            "video": { "modes": ["apple2-text40", "apple2-lores", "apple2-hires"] },
            "keyboard": { "type": "apple2-family-layout" }
        })";
    }

    static std::string JsonWithCharRom()
    {
        return R"({
            "name": "TestII",
            "cpu": "6502",
            "timing": {
                "videoStandard": "ntsc",
                "clockSpeed": 1023000,
                "cyclesPerScanline": 65
            },
            "ram": [ { "address": "0x0000", "size": "0xC000" } ],
            "systemRom":    { "address": "0xD000", "file": "Apple2.rom" },
            "characterRom": {                      "file": "Apple2_Video.rom" },
            "internalDevices": [],
            "video": { "modes": [] },
            "keyboard": { "type": "apple2-family-layout" }
        })";
    }

    static std::string JsonWithSlotRom()
    {
        return R"({
            "name": "TestIIeWithDisk",
            "cpu": "6502",
            "timing": {
                "videoStandard": "ntsc",
                "clockSpeed": 1023000,
                "cyclesPerScanline": 65
            },
            "ram": [ { "address": "0x0000", "size": "0xC000" } ],
            "systemRom":    { "address": "0xC000", "file": "Apple2e.rom" },
            "characterRom": {                      "file": "Apple2e_Video.rom" },
            "internalDevices": [],
            "slots": [
                { "slot": 6, "device": "disk-ii", "rom": "Disk2.rom" }
            ],
            "video": { "modes": [] },
            "keyboard": { "type": "apple2e-family-layout" }
        })";
    }
};
