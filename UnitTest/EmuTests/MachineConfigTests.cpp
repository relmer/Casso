#include "Pch.h"
#include "Config/DiskSettings.h"
#include "Core/MachineConfig.h"
#include "Core/JsonParser.h"
#include "Machines/MachineDefinitions.h"
#include "HResultAssert.h"
#include "Machines/IMachine.h"
#include "Core/TextEncoding.h"
#include "FixtureProvider.h"
#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Ui/Settings/SettingsPanelState.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConfigTests
//
//  Validates the v2 machine config schema:
//    ram[], systemRom, characterRom, internalDevices[], slots[]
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


    //  Fast floppies are on unless the document turns them off.
    TEST_METHOD (Load_FastFloppiesKey_DefaultsOnAndTurnsOff)
    {
        std::string            json  = MinimalJson();
        MachineConfig          config;
        std::string            error;
        std::vector<fs::path>  paths = { "/mock" };



        AssertSucceeded (MachineConfigLoader::Load (json, "Apple2Plus", paths, MockResolveAll, config, error),
                         TextEncoding::NarrowToWide (error).c_str());
        Assert::IsTrue (config.fastFloppies, L"absent means on");

        json.insert (json.find ('{') + 1, "\"fastFloppies\": false,");

        AssertSucceeded (MachineConfigLoader::Load (json, "Apple2Plus", paths, MockResolveAll, config, error),
                         TextEncoding::NarrowToWide (error).c_str());
        Assert::IsFalse (config.fastFloppies);
    }


    //  A ][+ whose document has "languageCard" gets the card in slot 0, and
    //  with it 64K.
    TEST_METHOD (Load_LanguageCardKey_AddsTheCardToAPlus)
    {
        std::string            json  = MinimalJson();
        MachineConfig          config;
        std::string            error;
        std::vector<fs::path>  paths = { "/mock" };



        json.insert (json.find ('{') + 1, "\"languageCard\": true,");

        AssertSucceeded (MachineConfigLoader::Load (json, "Apple2Plus", paths, MockResolveAll, config, error),
                         TextEncoding::NarrowToWide (error).c_str());
        Assert::IsTrue   (config.languageCard);
        Assert::AreEqual (64u, config.GetTotalRamK());
    }



    //  The no-slot clock is on unless the document turns it off.
    TEST_METHOD (Load_NoSlotClockKeyAbsent_DefaultsToOn)
    {
        std::string            json  = MinimalJson();
        MachineConfig          config;
        std::string            error;
        std::vector<fs::path>  paths = { "/mock" };



        AssertSucceeded (MachineConfigLoader::Load (json, "Apple2Plus", paths, MockResolveAll, config, error),
                         TextEncoding::NarrowToWide (error).c_str());
        Assert::IsTrue (config.noSlotClock);
    }



    TEST_METHOD (Load_MemoryExpansionKB_DefaultsToNone)
    {
        std::string            json  = MinimalJson();
        MachineConfig          config;
        std::string            error;
        std::vector<fs::path>  paths = { "/mock" };



        AssertSucceeded (MachineConfigLoader::Load (json, "Apple2Plus", paths, MockResolveAll, config, error),
                         TextEncoding::NarrowToWide (error).c_str());
        Assert::AreEqual (0, config.memoryExpansionKB);

        json.insert (json.find ('{') + 1, "\"memoryExpansionKB\": 512,");

        AssertSucceeded (MachineConfigLoader::Load (json, "Apple2Plus", paths, MockResolveAll, config, error),
                         TextEncoding::NarrowToWide (error).c_str());
        Assert::AreEqual (512, config.memoryExpansionKB);
    }



    TEST_METHOD (Load_NoSlotClockKeyFalse_TurnsTheClockOff)
    {
        std::string            json  = MinimalJson();
        MachineConfig          config;
        std::string            error;
        std::vector<fs::path>  paths = { "/mock" };



        json.insert (json.find ('{') + 1, "\"noSlotClock\": false,");

        AssertSucceeded (MachineConfigLoader::Load (json, "Apple2Plus", paths, MockResolveAll, config, error),
                         TextEncoding::NarrowToWide (error).c_str());
        Assert::IsFalse (config.noSlotClock);
    }


    TEST_METHOD (Load_ValidJson_ParsesAllFields)
    {
        std::string   json = MinimalJson();
        MachineConfig config;
        std::string   error;

        std::vector<fs::path> paths = { "/mock" };
        HRESULT hr = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveAll,
                                                config, error);

        AssertSucceeded (hr,
            std::format (L"Load should succeed: {}",
                TextEncoding::NarrowToWide (error)).c_str());
        Assert::AreEqual (std::string ("TestMachine"), config.name,
            L"Name must be 'TestMachine'");
        Assert::AreEqual (std::string ("6502"), config.cpu,
            L"CPU must be '6502'");
        Assert::AreEqual (1023000u, config.clockSpeed,
            L"Clock speed must be 1023000");
        Assert::AreEqual (size_t (1), config.ram.size(),
            L"Should have 1 RAM region");
        Assert::AreEqual (Word (0x0000), config.ram[0].address,
            L"First RAM address must be 0x0000");
        Assert::AreEqual (Word (0xC000), config.ram[0].size,
            L"First RAM size must be 0xC000");
    }

    TEST_METHOD (Load_SystemRomResolved)
    {
        std::string   json = MinimalJson();
        MachineConfig config;
        std::string   error;

        std::vector<fs::path> paths = { "/mock" };
        HRESULT hr = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveAll,
                                                config, error);

        AssertSucceeded (hr,
            L"Load should succeed with valid ROM");

        Assert::IsFalse (config.systemRom.resolvedPath.empty(),
            L"systemRom resolvedPath must be populated");
        Assert::AreEqual (Word (0xD000), config.systemRom.address,
            L"systemRom address must be 0xD000");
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

    //  The CPU's clock is the machine's unless the timing section has a
    //  separate one.
    TEST_METHOD (Load_CpuClockSpeed)
    {
        const std::string      kClockKey = "\"clockSpeed\"";
        std::string            json      = MinimalJson();
        MachineConfig          config;
        std::string            error;
        std::vector<fs::path>  paths     = { "/mock" };



        AssertSucceeded (MachineConfigLoader::Load (json, "Apple2Plus", paths, MockResolveAll, config, error),
                         TextEncoding::NarrowToWide (error).c_str());
        Assert::AreEqual (1023000u, config.GetCpuClockHz());

        json.insert (json.find (kClockKey), "\"cpuClockSpeed\": 4000000, ");

        AssertSucceeded (MachineConfigLoader::Load (json, "Apple2Plus", paths, MockResolveAll, config, error),
                         TextEncoding::NarrowToWide (error).c_str());
        Assert::AreEqual (4000000u, config.GetCpuClockHz());
        Assert::AreEqual (1023000u, config.clockSpeed);
    }

    TEST_METHOD (Load_Cpu65C02_Accepted)
    {
        MachineConfig config;
        std::string   error;



        std::string json = R"({
            "name": "Test",
            "cpu": "65C02",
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


        std::vector<fs::path> paths = { "/mock" };
        HRESULT hr = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveAll,
                                                config, error);

        AssertSucceeded (hr,
            std::format (L"65C02 profile should load: {}",
                TextEncoding::NarrowToWide (error)).c_str());
        Assert::AreEqual (std::string ("65C02"), config.cpu,
            L"CPU must be preserved as '65C02'");
    }

    TEST_METHOD (Load_BankedSystemRom_Parsed)
    {
        MachineConfig config;
        std::string   error;



        // Apple //c: a 32K ROM mapped as two 16K banks at $C000, toggled by
        // $C028. Each bank (not the whole file) must fit in 64K.
        std::string json = R"({
            "name": "Test //c",
            "cpu": "65C02",
            "timing": { "videoStandard": "ntsc", "clockSpeed": 1023000, "cyclesPerScanline": 65 },
            "ram": [],
            "systemRom": {
                "address": "0xC000",
                "file": "Apple2c.rom",
                "romBankSize": "0x4000",
                "romBankSelect": "0xC028"
            },
            "internalDevices": [],
            "video": { "modes": [] },
            "keyboard": { "type": "test" }
        })";


        std::vector<fs::path> paths = { "/mock" };
        HRESULT hr = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveAll,
                                                config, error);

        AssertSucceeded (hr,
            std::format (L"Banked //c ROM should load: {}",
                TextEncoding::NarrowToWide (error)).c_str());
        Assert::AreEqual (Word (0x4000), config.systemRom.romBankSize,
            L"romBankSize must parse to 0x4000");
        Assert::AreEqual (Word (0xC028), config.systemRom.romBankSelect,
            L"romBankSelect must parse to 0xC028");
        Assert::AreEqual (size_t (32768), config.systemRom.fileSize,
            L"32K file spans two 16K banks");
    }

    TEST_METHOD (Load_BankedSystemRom_RequiresSelect)
    {
        MachineConfig config;
        std::string   error;



        // romBankSize without romBankSelect is a config error.
        std::string json = R"({
            "name": "Test //c",
            "cpu": "65C02",
            "timing": { "videoStandard": "ntsc", "clockSpeed": 1023000, "cyclesPerScanline": 65 },
            "ram": [],
            "systemRom": { "address": "0xC000", "file": "Apple2c.rom", "romBankSize": "0x4000" },
            "internalDevices": [],
            "video": { "modes": [] },
            "keyboard": { "type": "test" }
        })";


        std::vector<fs::path> paths = { "/mock" };
        HRESULT hr = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveAll,
                                                config, error);

        AssertFailed (hr,
            L"romBankSize without romBankSelect must fail");
        Assert::IsTrue (error.find ("romBankSelect") != std::string::npos,
            L"Error must identify the missing romBankSelect field");
    }

    TEST_METHOD (Load_AuxRamRegion_Preserved)
    {
        std::string   json = JsonWithAuxRam();
        MachineConfig config;
        std::string   error;

        std::vector<fs::path> paths = { "/mock" };
        HRESULT hr = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveAll,
                                                config, error);

        AssertSucceeded (hr,
            std::format (L"aux ram config should load: {}",
                TextEncoding::NarrowToWide (error)).c_str());

        Assert::AreEqual (size_t (2), config.ram.size(),
            L"Should have 2 RAM regions");
        Assert::AreEqual (std::string ("aux"), config.ram[1].bank,
            L"Second RAM bank must be 'aux'");
    }

    TEST_METHOD (Load_InternalDevices_Parsed)
    {
        std::string   json = MinimalJson();
        MachineConfig config;
        std::string   error;

        std::vector<fs::path> paths = { "/mock" };
        HRESULT hr = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveAll,
                                                config, error);

        AssertSucceeded (hr);
        Assert::AreEqual (size_t (3), config.internalDevices.size(),
            L"Should have 3 internal devices");
        Assert::AreEqual (std::string ("apple2-family-keyboard"), config.internalDevices[0].type,
            L"First internal device should be apple2-keyboard");
    }

    TEST_METHOD (Load_Slot_RangeValidation)
    {
        MachineConfig config;
        std::string   error;



        std::string json = R"({
            "name": "Test",
            "cpu": "6502",
            "timing": {
                "videoStandard": "ntsc",
                "clockSpeed": 1023000,
                "cyclesPerScanline": 65
            },
            "ram": [],
            "systemRom": { "address": "0xD000", "file": "Apple2Plus.rom" },
            "internalDevices": [],
            "slots": [
                { "slot": 8, "device": "disk-ii" }
            ],
            "video": { "modes": [] },
            "keyboard": { "type": "test" }
        })";


        std::vector<fs::path> paths = { "/mock" };
        HRESULT hr = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveAll,
                                                config, error);

        AssertFailed (hr,
            L"Slot 8 should fail validation (must be 1-7)");
        Assert::IsTrue (error.find ("slot must be") != std::string::npos,
            L"Error should mention slot range constraint");
    }

    TEST_METHOD (Load_Slot_MissingDeviceAndRom_Fails)
    {
        MachineConfig config;
        std::string   error;



        std::string json = R"({
            "name": "Test",
            "cpu": "6502",
            "timing": {
                "videoStandard": "ntsc",
                "clockSpeed": 1023000,
                "cyclesPerScanline": 65
            },
            "ram": [],
            "systemRom": { "address": "0xD000", "file": "Apple2Plus.rom" },
            "internalDevices": [],
            "slots": [
                { "slot": 6 }
            ],
            "video": { "modes": [] },
            "keyboard": { "type": "test" }
        })";


        std::vector<fs::path> paths = { "/mock" };
        HRESULT hr = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveAll,
                                                config, error);

        AssertFailed (hr,
            L"Slot with neither device nor rom should fail");
    }

    TEST_METHOD (Load_KeyboardType_Parsed)
    {
        std::string   json = MinimalJson();
        MachineConfig config;
        std::string   error;

        std::vector<fs::path> paths = { "/mock" };
        HRESULT hr = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveAll,
                                                config, error);

        AssertSucceeded (hr);
        Assert::AreEqual (std::string ("apple2-family-layout"), config.keyboardType,
            L"Keyboard type should be 'apple2-uppercase'");
    }

    TEST_METHOD (Load_IsTemporaryKey_Ignored)
    {
        std::string            json  = MinimalJson();
        MachineConfig          config;
        std::string            error;
        std::vector<fs::path>  paths = { "/mock" };
        size_t                 brace = json.find ('{');
        HRESULT                hr    = S_OK;



        json.insert (brace + 1, R"( "isTemporary": true,)");

        hr = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveAll, config, error);

        AssertSucceeded (hr);
        Assert::IsFalse (config.isTemporary, L"a config file can't mark a machine temporary");
    }

    TEST_METHOD (Load_VideoConfig_Parsed)
    {
        std::string   json = MinimalJson();
        MachineConfig config;
        std::string   error;

        std::vector<fs::path> paths = { "/mock" };
        HRESULT hr = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveAll,
                                                config, error);

        AssertSucceeded (hr);
        //  Video modes left MachineConfig with the rest of a machine's
        //  invariant hardware; a document does not get to declare them.
        Assert::AreEqual (size_t (3),
            MachineDefinitions::FindMachine ("Apple2")->GetVideoModes().size(),
            L"an Apple ][ offers 3 video modes");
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


    ////////////////////////////////////////////////////////////////////////////
    //
    //  007-ui-overhaul / FR-015 — capabilityFlag default inversion
    //
    //  Internal devices default to CapabilityFlag::Required; slot entries
    //  default to CapabilityFlag::Optional. The asymmetry is asserted in
    //  both directions in a single test method to guard against an
    //  accidental swap during refactor.
    //
    ////////////////////////////////////////////////////////////////////////////

    TEST_METHOD (Load_CapabilityFlag_DefaultInversion)
    {
        MachineConfig config;
        std::string   error;



        std::string json = R"({
            "name": "Test",
            "cpu": "6502",
            "timing": {
                "videoStandard": "ntsc",
                "clockSpeed": 1023000,
                "cyclesPerScanline": 65
            },
            "ram": [],
            "systemRom": { "address": "0xD000", "file": "Apple2Plus.rom" },
            "internalDevices": [
                { "type": "apple2-family-keyboard" }
            ],
            "slots": [
                { "slot": 6, "device": "disk-ii", "rom": "Disk2.rom" }
            ],
            "video": { "modes": [] },
            "keyboard": { "type": "test" }
        })";


        std::vector<fs::path> paths = { "/mock" };
        HRESULT hr = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveAll,
                                                config, error);

        AssertSucceeded (hr,
            std::format (L"Load should succeed: {}",
                TextEncoding::NarrowToWide (error)).c_str());

        Assert::AreEqual (size_t (1), config.internalDevices.size());
        Assert::IsTrue (config.internalDevices[0].capabilityFlag == CapabilityFlag::Required,
            L"Internal device without explicit capabilityFlag must default to Required.");

        Assert::AreEqual (size_t (1), config.slots.size());
        Assert::IsTrue (config.slots[0].capabilityFlag == CapabilityFlag::Optional,
            L"Slot entry without explicit capabilityFlag must default to Optional.");
    }

    TEST_METHOD (Load_CapabilityFlag_ExplicitPlatformLocked_Preserved)
    {
        MachineConfig config;
        std::string   error;



        std::string json = R"({
            "name": "Test",
            "cpu": "6502",
            "timing": {
                "videoStandard": "ntsc",
                "clockSpeed": 1023000,
                "cyclesPerScanline": 65
            },
            "ram": [],
            "systemRom": { "address": "0xD000", "file": "Apple2Plus.rom" },
            "internalDevices": [
                { "type": "apple2c-80col", "capabilityFlag": "platform-locked",
                  "lockReason": "Integrated on motherboard" }
            ],
            "slots": [],
            "video": { "modes": [] },
            "keyboard": { "type": "test" }
        })";


        std::vector<fs::path> paths = { "/mock" };
        HRESULT hr = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveAll,
                                                config, error);

        AssertSucceeded (hr);
        Assert::IsTrue (config.internalDevices[0].capabilityFlag == CapabilityFlag::PlatformLocked,
            L"Explicit capabilityFlag must round-trip.");
        Assert::AreEqual (std::string ("Integrated on motherboard"),
                          config.internalDevices[0].lockReason);
    }

    TEST_METHOD (Load_CapabilityFlag_InvalidValue_Rejected)
    {
        MachineConfig config;
        std::string   error;



        std::string json = R"({
            "name": "Test",
            "cpu": "6502",
            "timing": {
                "videoStandard": "ntsc",
                "clockSpeed": 1023000,
                "cyclesPerScanline": 65
            },
            "ram": [],
            "systemRom": { "address": "0xD000", "file": "Apple2Plus.rom" },
            "internalDevices": [
                { "type": "apple2-family-keyboard", "capabilityFlag": "bogus" }
            ],
            "slots": [],
            "video": { "modes": [] },
            "keyboard": { "type": "test" }
        })";


        std::vector<fs::path> paths = { "/mock" };
        HRESULT hr = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveAll,
                                                config, error);

        AssertFailed (hr,
            L"Unknown capabilityFlag value must surface as an error.");
        Assert::IsTrue (error.find ("capabilityFlag") != std::string::npos,
            L"Error message must mention the bad field.");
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

        // A slot the user disabled in Settings > Hardware must not count.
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
            L"A card the user turned off in Settings > Hardware is not "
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


    //  The startup picker loads its second choice into the config it loaded
    //  the first one into. The //c Plus's internal 3.5-inch port must not
    //  survive into the //c, or the //c's 5.25-inch drive is missing.
    TEST_METHOD (Load_SecondMachineReplacesTheFirstsPorts)
    {
        MachineConfig          config;
        std::string            error;
        std::string            first  = MinimalJson();
        std::string            second = MinimalJson();
        std::vector<fs::path>  paths  = { "/mock" };
        HRESULT                hr     = S_OK;



        first.insert  (first.rfind ('}'),  R"(, "ports": [ { "name": "internal", "device": "apple35-drive" }, { "name": "disk", "device": "" } ])");
        second.insert (second.rfind ('}'), R"(, "ports": [ { "name": "disk", "device": "" } ])");

        hr = MachineConfigLoader::Load (first, "TestMachine", paths, MockResolveAll, config, error);
        AssertSucceeded (hr, TextEncoding::NarrowToWide (error).c_str());

        hr = MachineConfigLoader::Load (second, "TestMachine", paths, MockResolveAll, config, error);
        AssertSucceeded (hr, TextEncoding::NarrowToWide (error).c_str());

        Assert::AreEqual (size_t (1), config.ports.size());
        Assert::IsTrue   (config.FindPort ("internal") == nullptr);
    }


    //
    //  A card's ports are numbered rather than named, so they are written as
    //  bare strings and read positionally. An empty string is a connector
    //  with nothing on it, which is a different state from the connector not
    //  existing -- the whole reason this is a list and not a drive count.
    //
    TEST_METHOD (Load_SlotPorts_BareStringsReadPositionally)
    {
        MachineConfig config;
        std::string   error;



        std::string json = R"({
            "name": "Test",
            "cpu": "6502",
            "timing": {
                "videoStandard": "ntsc",
                "clockSpeed": 1023000,
                "cyclesPerScanline": 65
            },
            "ram": [],
            "systemRom": { "address": "0xD000", "file": "Apple2Plus.rom" },
            "internalDevices": [],
            "slots": [
                { "slot": 6, "device": "disk-ii", "rom": "Disk2.rom",
                  "ports": ["disk-ii-drive", ""] }
            ],
            "video": { "modes": [] },
            "keyboard": { "type": "test" }
        })";


        std::vector<fs::path> paths = { "/mock" };
        HRESULT hr = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveAll,
                                                config, error);

        AssertSucceeded (hr,
            std::format (L"Load should succeed: {}",
                TextEncoding::NarrowToWide (error)).c_str());

        Assert::AreEqual (size_t (1), config.slots.size());
        Assert::AreEqual (size_t (2), config.slots[0].ports.size(),
            L"The card declares two connectors whether or not both are used.");
        Assert::AreEqual (std::string ("disk-ii-drive"), config.slots[0].ports[0].device);
        Assert::IsTrue (config.slots[0].ports[1].device.empty(),
            L"An empty string is a present-but-unoccupied connector.");
        Assert::IsTrue (config.slots[0].ports[0].name.empty(),
            L"A card's connectors are numbered, not named.");
    }


    //  Machine JSON with one slot entry after the minimal fields.
    static std::string JsonWithSlot (const std::string & slotEntry)
    {
        std::string  json = MinimalJson();
        size_t       at   = json.rfind ('}');



        json.insert (at, ", \"slots\": [ " + slotEntry + " ]");

        return json;
    }


    //  A SCSI CARD'S PORTS ARE ITS IDS, each an image, a free ID, or real
    //  timing; its ROM resolves under Devices/AppleScsiCard and is its whole
    //  firmware, not a slot page.
    TEST_METHOD (Load_ScsiCard_PortsImagesAndFirmware)
    {
        MachineConfig          config;
        std::string            error;
        std::vector<fs::path>  paths = { "/mock" };
        std::string            json  = JsonWithSlot (R"({ "slot": 7, "device": "apple-scsi-card", "rom": "341-0437-A.rom",
            "ports": [ "", "", "", "", "", { "device": "hd20sc", "image": "C:/a.hdv", "realTiming": true },
                       { "device": "hd20sc", "image": "stock" } ] })");
        HRESULT                hr    = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveAll, config, error);



        AssertSucceeded (hr, TextEncoding::NarrowToWide (error).c_str());
        Assert::AreEqual (size_t (7), config.slots[0].ports.size());
        Assert::IsTrue   (config.slots[0].ports[0].device.empty());
        Assert::AreEqual (std::string ("C:/a.hdv"), config.slots[0].ports[5].image);
        Assert::IsTrue   (config.slots[0].ports[5].realTiming);
        Assert::IsFalse  (config.slots[0].ports[6].realTiming, L"real timing is off unless the entry turns it on");
        Assert::AreEqual (std::string ("stock"), config.slots[0].ports[6].image);
        Assert::IsTrue   (config.slots[0].rom.empty(), L"the card's ROM is not a 256-byte slot page");
        Assert::AreEqual ((int) SlotFirmwareStatus::Present, (int) config.slots[0].firmwareStatus);
        Assert::IsTrue   (config.slots[0].firmwarePath.find ("341-0437-A.rom") != std::string::npos);
    }


    //  A SIDER CARD HAS ONE OR TWO PORTS, each a drive model and an image,
    //  and its ROM resolves under Devices/SiderCard.
    TEST_METHOD (Load_SiderCard_OneAndTwoPorts)
    {
        MachineConfig          one;
        MachineConfig          two;
        std::string            error;
        std::vector<fs::path>  paths = { "/mock" };



        AssertSucceeded (MachineConfigLoader::Load (JsonWithSlot (R"({ "slot": 7, "device": "sider-card", "rom": "xebec-103684c.rom",
            "ports": [ { "device": "sider-20mb", "image": "C:/Disks/Sider.sider" } ] })"), "TestMachine", paths, MockResolveAll, one, error));
        AssertSucceeded (MachineConfigLoader::Load (JsonWithSlot (R"({ "slot": 7, "device": "sider-card", "rom": "xebec-103684c.rom",
            "ports": [ { "device": "sider-20mb", "image": "C:/Disks/Sider.sider" },
                       { "device": "sider-10mb", "image": "" } ] })"), "TestMachine", paths, MockResolveAll, two, error));

        Assert::AreEqual (size_t (1), one.slots[0].ports.size(), L"one port");
        Assert::AreEqual (std::string (kpszSider20Device),      one.slots[0].ports[0].device);
        Assert::AreEqual (std::string ("C:/Disks/Sider.sider"), one.slots[0].ports[0].image);
        Assert::IsTrue   (one.slots[0].firmwarePath.find ("xebec-103684c.rom") != std::string::npos, TextEncoding::NarrowToWide (one.slots[0].firmwarePath).c_str());

        Assert::AreEqual (size_t (2), two.slots[0].ports.size(), L"two ports");
        Assert::AreEqual (std::string (kpszSider10Device), two.slots[0].ports[1].device);
        Assert::IsTrue   (two.slots[0].ports[1].image.empty(), L"the second drive is attached and empty");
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


    //  A CARD WITH NO `rom` USES ITS DEFAULT FIRMWARE, and a missing file
    //  leaves the load working, with the folder searched in the status.
    TEST_METHOD (Load_BlockCard_MissingFirmwareDoesNotFailTheLoad)
    {
        MachineConfig          config;
        std::string            error;
        std::vector<fs::path>  paths = { "/mock" };
        std::string            json  = JsonWithSlot (R"({ "slot": 5, "device": "liron-card" })");
        HRESULT                hr    = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveSystemRomOnly, config, error);



        AssertSucceeded (hr, TextEncoding::NarrowToWide (error).c_str());
        Assert::AreEqual (std::string ("Liron.rom"), config.slots[0].firmware);
        Assert::AreEqual ((int) SlotFirmwareStatus::Missing, (int) config.slots[0].firmwareStatus);
        Assert::IsTrue   (config.slots[0].firmwarePath.find ("LironCard") != std::string::npos);
    }


    //  A CARD THE MACHINE CANNOT HOST IS LEFT OUT, with the machines that
    //  accept it in the problem text, and the rest of the machine loads.
    TEST_METHOD (Load_BlockCard_OnAMachineThatCannotHostIt)
    {
        MachineConfig          config;
        std::string            error;
        std::vector<fs::path>  paths = { "/mock" };
        std::string            json  = JsonWithSlot (R"({ "slot": 5, "device": "apple35-card" })");
        HRESULT                hr    = MachineConfigLoader::Load (json, "Apple2Plus", paths, MockResolveAll, config, error);



        AssertSucceeded (hr, TextEncoding::NarrowToWide (error).c_str());
        Assert::IsTrue (config.slots[0].device.empty(), L"the slot is empty");
        Assert::IsTrue (config.slots[0].deviceProblem.find ("Apple //e") != std::string::npos,
                        L"the problem lists the machines that accept the card");
    }


    //  A DRIVE THE CARD DOES NOT ACCEPT IS REMOVED FROM ITS PORT.
    TEST_METHOD (Load_BlockCard_RejectsADriveItDoesNotAccept)
    {
        MachineConfig          config;
        std::string            error;
        std::vector<fs::path>  paths = { "/mock" };
        std::string            json  = JsonWithSlot (R"({ "slot": 7, "device": "apple-scsi-card",
            "ports": [ { "device": "unidisk35", "image": "x.po" } ] })");
        HRESULT                hr    = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveAll, config, error);



        AssertSucceeded (hr, TextEncoding::NarrowToWide (error).c_str());
        Assert::IsTrue (config.slots[0].ports[0].device.empty());
        Assert::IsTrue (config.slots[0].ports[0].image.empty());
        Assert::IsFalse (config.slots[0].deviceProblem.empty());
    }


    //  A //C DISK PORT HAS A CHAIN of drives, each with its image.
    TEST_METHOD (Load_DiskPortChain_Parsed)
    {
        MachineConfig          config;
        std::string            error;
        std::vector<fs::path>  paths = { "/mock" };
        std::string            json  = MinimalJson();
        HRESULT                hr    = S_OK;



        json.insert (json.rfind ('}'), R"(, "ports": [ { "name": "disk", "chain": [
            { "device": "unidisk35", "image": "a.po" }, "disk-iic" ] } ])");

        hr = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveAll, config, error);

        AssertSucceeded (hr, TextEncoding::NarrowToWide (error).c_str());
        Assert::AreEqual (size_t (2), config.ports[0].chain.size());
        Assert::AreEqual (std::string ("a.po"),     config.ports[0].chain[0].image);
        Assert::AreEqual (std::string ("disk-iic"), config.ports[0].chain[1].device);
    }


    //
    //  A missing `ports` key must leave the vector EMPTY, which callers read
    //  as "this machine's default" -- never as "no connectors". Every config
    //  written before the key existed depends on that reading.
    //
    TEST_METHOD (Load_SlotPorts_AbsentKeyLeavesPortsEmpty)
    {
        MachineConfig config;
        std::string   error;



        std::string json = R"({
            "name": "Test",
            "cpu": "6502",
            "timing": {
                "videoStandard": "ntsc",
                "clockSpeed": 1023000,
                "cyclesPerScanline": 65
            },
            "ram": [],
            "systemRom": { "address": "0xD000", "file": "Apple2Plus.rom" },
            "internalDevices": [],
            "slots": [
                { "slot": 6, "device": "disk-ii", "rom": "Disk2.rom" }
            ],
            "video": { "modes": [] },
            "keyboard": { "type": "test" }
        })";


        std::vector<fs::path> paths = { "/mock" };
        HRESULT hr = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveAll,
                                                config, error);

        AssertSucceeded (hr);
        Assert::AreEqual (size_t (1), config.slots.size());
        Assert::IsTrue (config.slots[0].ports.empty(),
            L"No ports key means the machine's default, not a portless card.");
    }


    //
    //  A slotless machine still has connectors. The //c's hardware is built
    //  in, so its back panel belongs to the machine rather than to a card,
    //  and those connectors are NAMED because a disk port and a joystick port
    //  are not interchangeable.
    //
    TEST_METHOD (Load_MachinePorts_NamedBackPanelOnASlotlessMachine)
    {
        MachineConfig config;
        std::string   error;



        std::string json = R"({
            "name": "Test //c",
            "cpu": "65C02",
            "timing": {
                "videoStandard": "ntsc",
                "clockSpeed": 1023000,
                "cyclesPerScanline": 65
            },
            "ram": [],
            "systemRom": { "address": "0xD000", "file": "Apple2Plus.rom" },
            "internalDevices": [],
            "ports": [
                { "name": "disk",     "device": "disk-iic-drive" },
                { "name": "joystick", "device": "" }
            ],
            "video": { "modes": [] },
            "keyboard": { "type": "test" }
        })";


        std::vector<fs::path> paths = { "/mock" };
        HRESULT hr = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveAll,
                                                config, error);

        AssertSucceeded (hr,
            std::format (L"Load should succeed: {}",
                TextEncoding::NarrowToWide (error)).c_str());

        Assert::IsTrue (config.slots.empty(), L"The //c has no slots at all.");
        Assert::AreEqual (size_t (2), config.ports.size());
        Assert::AreEqual (std::string ("disk"),           config.ports[0].name);
        Assert::AreEqual (std::string ("disk-iic-drive"), config.ports[0].device);
        Assert::AreEqual (std::string ("joystick"),       config.ports[1].name);
        Assert::IsTrue (config.ports[1].device.empty(),
            L"A named connector with nothing on it is a real state.");
    }


    //
    //  A junk port entry becomes an unoccupied connector rather than failing
    //  the load. Refusing to start a machine over a malformed port would cost
    //  the user their whole config to punish a field with a harmless reading.
    //
    TEST_METHOD (Load_MachinePorts_MalformedEntryIsAnEmptyPortNotAnError)
    {
        MachineConfig config;
        std::string   error;



        std::string json = R"({
            "name": "Test",
            "cpu": "6502",
            "timing": {
                "videoStandard": "ntsc",
                "clockSpeed": 1023000,
                "cyclesPerScanline": 65
            },
            "ram": [],
            "systemRom": { "address": "0xD000", "file": "Apple2Plus.rom" },
            "internalDevices": [],
            "ports": [null, 47, "disk-ii-drive"],
            "video": { "modes": [] },
            "keyboard": { "type": "test" }
        })";


        std::vector<fs::path> paths = { "/mock" };
        HRESULT hr = MachineConfigLoader::Load (json, "TestMachine", paths, MockResolveAll,
                                                config, error);

        AssertSucceeded (hr, L"A junk port must not fail the whole load.");
        Assert::AreEqual (size_t (3), config.ports.size(),
            L"Every entry still counts as a connector.");
        Assert::IsTrue (config.ports[0].device.empty());
        Assert::IsTrue (config.ports[1].device.empty());
        Assert::AreEqual (std::string ("disk-ii-drive"), config.ports[2].device);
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

    static HRESULT LoadSscWithFirmwareAt (const fs::path & firmwarePath, MachineConfig & config)
    {
        std::string  error;
        auto         resolver = [firmwarePath] (const std::vector<fs::path> & paths,
                                                const fs::path              & rel) -> fs::path
        {
            return (rel.filename() == "SSC.rom") ? firmwarePath : MockResolveAll (paths, rel);
        };

        return MachineConfigLoader::Load (MakeSscJson(), "TestMachine", { "/mock" }, resolver, config, error);
    }

    TEST_METHOD (Load_SscFirmwareMissing_LoadsWithMissingStatus)
    {
        MachineConfig  config;
        HRESULT        hr = LoadSscWithFirmwareAt (fs::path(), config);

        AssertSucceeded (hr, L"a missing firmware file must not fail the load");
        Assert::IsTrue (config.slots[0].firmwareStatus == SlotFirmwareStatus::Missing);
        Assert::AreEqual (std::string ("Devices\\SuperSerialCard\\SSC.rom"), config.slots[0].firmwarePath,
            L"the path searched for is stored for the report");
    }

    TEST_METHOD (Load_SscFirmwareUnreadable_LoadsWithWrongSizeStatus)
    {
        MachineConfig  config;
        HRESULT        hr = LoadSscWithFirmwareAt (fs::path ("Z:/no/such/dir/SSC.rom"), config);

        AssertSucceeded (hr);
        Assert::IsTrue (config.slots[0].firmwareStatus == SlotFirmwareStatus::WrongSize);
    }

    TEST_METHOD (Load_SscFirmwarePresent_LoadsWithPresentStatus)
    {
        FixtureProvider  fixtures;
        fs::path         twoKb   = fs::path (fixtures.GetRoot()) / "Apple2_Video.rom";
        MachineConfig    config;
        HRESULT          hr      = S_OK;

        Assert::IsTrue (fs::exists (twoKb), L"fixture ROMs are required (scripts/FetchRoms.ps1 -Fixtures)");

        hr = LoadSscWithFirmwareAt (twoKb, config);

        AssertSucceeded (hr);
        Assert::IsTrue (config.slots[0].firmwareStatus == SlotFirmwareStatus::Present);
        Assert::AreEqual (twoKb.string(), config.slots[0].firmwarePath);
    }

    TEST_METHOD (Load_SscSwitchesAndPortPathParsed)
    {
        MachineConfig  config;
        HRESULT        hr = LoadSscWithFirmwareAt (fs::path(), config);

        AssertSucceeded (hr);
        Assert::AreEqual (std::string ("on on on on off on on"),     config.slots[0].switchesSw1);
        Assert::AreEqual (std::string ("off off off off off on off"), config.slots[0].switchesSw2);
        Assert::AreEqual (size_t (1), config.slots[0].ports.size());
        Assert::AreEqual (std::string ("serial-file-out"), config.slots[0].ports[0].device);
        Assert::AreEqual (std::string ("C:\\serial.txt"),  config.slots[0].ports[0].path);
        Assert::IsFalse (config.slots[0].enabled);
    }

    static HRESULT LoadSerialOptions (MachineConfig & config)
    {
        std::string  error;
        std::string  json = R"({
            "name": "Test",
            "cpu": "6502",
            "timing": { "videoStandard": "ntsc", "clockSpeed": 1023000, "cyclesPerScanline": 65 },
            "ram": [],
            "systemRom": { "address": "0xD000", "file": "Apple2Plus.rom" },
            "internalDevices": [],
            "slots": [
                { "slot": 2, "device": "super-serial-card",
                  "ports": [ { "device": "serial-modem", "telnet": false, "listenPort": 6400 } ] }
            ],
            "ports": [
                { "name": "serial1", "device": "serial-com-port", "comPort": "COM3" },
                { "name": "serial2", "device": "serial-tcp", "host": "localhost", "port": 2323, "listen": true, "telnet": true },
                { "name": "joystick", "device": "" },
                { "name": "serial3", "device": "tcp:6502" },
                { "name": "serial4", "device": "serial-tcp" }
            ],
            "video": { "modes": [] },
            "keyboard": { "type": "test" }
        })";

        return MachineConfigLoader::Load (json, "TestMachine", { "/mock" }, MockResolveAll, config, error);
    }

    TEST_METHOD (Load_LegacySerialKeysBecomeDeviceStrings)
    {
        MachineConfig  config;
        HRESULT        hr = LoadSerialOptions (config);

        AssertSucceeded (hr);
        Assert::AreEqual (std::string ("modem:6400?telnet=0"), config.slots[0].ports[0].device, L"an explicit false turns the modem's Telnet off");
        Assert::AreEqual (std::string ("com:COM3"),            config.ports[0].device);
        Assert::AreEqual (std::string ("tcp:2323?telnet"),     config.ports[1].device, L"a listening port has no host");
        Assert::AreEqual (std::string(),                       config.ports[2].device);
        Assert::AreEqual (std::string ("tcp:6502"),            config.ports[3].device, L"a device string is read as written");
        Assert::AreEqual (std::string ("tcp::1977"),           config.ports[4].device, L"TCP connecting out with no host fails to parse");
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

    // Mock resolver that creates a temporary file of the expected size for the
    // requested ROM. This works in CI where actual ROM files are not present.
    static fs::path MockResolveAll (
        const std::vector<fs::path> & searchPaths,
        const fs::path              & relativePath)
    {
        std::string  filename;
        size_t       expectedSize = 0;
        bool         needCreate   = false;



        UNREFERENCED_PARAMETER (searchPaths);

        // Determine expected size from filename
        filename = relativePath.filename().string();

        if (filename == "Apple2Plus.rom" || filename == "Apple2.rom")
        {
            expectedSize = 12288;
        }
        else if (filename == "Apple2e.rom" || filename == "Apple2eEnhanced.rom")
        {
            expectedSize = 16384;
        }
        else if (filename == "Disk2.rom")
        {
            expectedSize = 256;
        }
        else if (filename == "Apple2_Video.rom")
        {
            expectedSize = 2048;
        }
        else if (filename == "Apple2e_Video.rom" ||
                 filename == "Apple2eEnhanced_Video.rom" ||
                 filename == "Apple2c_Video.rom")
        {
            expectedSize = 4096;
        }
        else if (filename == "Apple2c.rom")
        {
            expectedSize = 32768;   // //c ROM 4: two 16K banks
        }
        else if (filename == "341-0437-A.rom")
        {
            expectedSize = 16384;
        }
        else if (filename == "Liron.rom")
        {
            expectedSize = 4096;
        }
        else if (filename == "341-0438-A.rom")
        {
            expectedSize = 32768;
        }
        else if (filename == "341-0271-A.rom" || filename == "341-0299-B.rom")
        {
            expectedSize = 2048;
        }
        else
        {
            expectedSize = 256;  // default
        }

        // Create temp file with the expected size if not already present
        fs::path tempPath = fs::temp_directory_path() / ("casso_test_" + filename);

        needCreate = !fs::exists (tempPath);

        if (!needCreate)
        {
            try
            {
                needCreate = fs::file_size (tempPath) != expectedSize;
            }
            catch (...)
            {
                needCreate = true;
            }
        }

        if (needCreate)
        {
            std::vector<Byte> buffer (expectedSize, 0);
            std::ofstream     out (tempPath, std::ios::binary | std::ios::trunc);
            out.write (reinterpret_cast<const char *> (buffer.data()), expectedSize);
            out.flush();
            out.close();
        }

        return tempPath;
    }

    static fs::path MockResolveSystemRomOnly (
        const std::vector<fs::path> & searchPaths,
        const fs::path              & relativePath)
    {
        bool  isCard = relativePath.string().find ("Devices") != std::string::npos;



        return isCard ? fs::path() : MockResolveAll (searchPaths, relativePath);
    }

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

    static std::string JsonWithAuxRam()
    {
        return R"({
            "name": "TestIIe",
            "cpu": "6502",
            "timing": {
                "videoStandard": "ntsc",
                "clockSpeed": 1023000,
                "cyclesPerScanline": 65
            },
            "ram": [
                { "address": "0x0000", "size": "0xC000" },
                { "address": "0x0000", "size": "0xC000", "bank": "aux" }
            ],
            "systemRom": { "address": "0xC000", "file": "Apple2e.rom" },
            "internalDevices": [],
            "video": { "modes": [] },
            "keyboard": { "type": "apple2e-family-layout" }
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
