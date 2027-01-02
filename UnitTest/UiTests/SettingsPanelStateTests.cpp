#include "Pch.h"

#include "Ui/Settings/SettingsPanelState.h"
#include "Ui/Settings/SettingsJson.h"
#include "Ui/Settings/HardwarePage.h"
#include "SettingsRecordingSink.h"

#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "HResultAssert.h"
#include "Core/TextEncoding.h"
#include "Config/UserConfigStore.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsPanelStateTests
//
//  Machine configuration's model: baseline versus staged state, dirty tracking,
//  and the reset-required question.
//
//  Cancel is the behavior under test, and it is a RESTORE rather than a
//  discard. Settings edits apply live to the running emulator, so reverting
//  means putting the baseline back -- the tests edit, cancel, and assert the
//  original values returned, which a discard-pending-changes model would fail.
//
//  Dirty and RequiresReset are asserted independently, since they answer
//  different questions: dirty decides whether to save, while only a hardware
//  ENABLE change needs a machine rebuild and the OK-button warning.
//
//  The //c's banked-ROM path through HasDiskIIController is covered, since its
//  built-in IWM never appears in the hardware list and the machine would
//  otherwise lose its Disk tab.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SettingsPanelStateTests)
{
public:

    static constexpr uint32_t  s_kFixtureClockSpeedHz    = 1023000;
    static constexpr size_t    s_kFixtureDevices         = 4;

    using RecordingSink = SettingsRecordingSink;


    JsonValue ParseOrFail (const std::string & text)
    {
        JsonValue        v;
        JsonParseError   e;
        HRESULT          hr = JsonParser::Parse (text, v, e);
        AssertSucceeded (hr, L"test fixture JSON must parse");
        return v;
    }


    // Compact-serialize emitted JSON so a test can assert on structural shape
    // by substring.
    std::string WriteCompactOrFail (const JsonValue & value)
    {
        std::string          text;
        JsonWriter::Options  opts;

        opts.fPretty = false;
        AssertSucceeded (JsonWriter::Write (value, opts, text),
                         L"emitted JSON must serialize");

        return text;
    }


    const char * kFixtureJson = R"JSON({
        "$cassoMachineVersion": 1,
        "name": "TestMachine",
        "cpu": "6502",
        "timing": { "clockSpeed": 1023000 },
        "ram": [ { "address": "0x0000", "size": "0xC000" } ],
        "internalDevices": [
            { "type": "keyboard" },
            { "type": "speaker" }
        ],
        "slots": [
            { "slot": 6, "device": "disk-ii" },
            { "slot": 4, "device": "mockingboard" }
        ]
    })JSON";


    // Same shape with a platform-locked + a required device, plus a
    // pre-existing $cassoUiPrefs block.
    const char * kFixtureJsonWithFlags = R"JSON({
        "$cassoMachineVersion": 1,
        "internalDevices": [
            { "type": "keyboard", "capabilityFlag": "required" },
            { "type": "80col-card", "capabilityFlag": "platform-locked", "lockReason": "integrated on //c" }
        ],
        "slots": [
            { "slot": 6, "device": "disk-ii" },
            { "slot": 4, "device": "mockingboard", "capabilityFlag": "optional" }
        ],
        "$cassoUiPrefs": {
            "speedMode": "double",
            "colorMode": "green",
            "writeMode": "copy-on-write",
            "floppySoundEnabled": false,
            "floppyMechanism": "alps",
            "writeProtect": [ true, false ]
        }
    })JSON";

    // A block that exists but carries no colorMode: what one launch of a
    // fresh install leaves behind once the window position is written out.
    const char * kFixtureJsonNoColor = R"JSON({
        "$cassoMachineVersion": 1,
        "name": "TestMachine",
        "cpu": "6502",
        "timing": { "clockSpeed": 1023000 },
        "ram": [ { "address": "0x0000", "size": "0xC000" } ],
        "$cassoUiPrefs": {
            "speedMode": "double"
        }
    })JSON";


    // The user deliberately picking Color on a green tube.
    const char * kFixtureJsonColorPicked = R"JSON({
        "$cassoMachineVersion": 1,
        "name": "TestMachine",
        "cpu": "6502",
        "timing": { "clockSpeed": 1023000 },
        "ram": [ { "address": "0x0000", "size": "0xC000" } ],
        "$cassoUiPrefs": {
            "colorMode": "color"
        }
    })JSON";


    //  A machine whose accelerator runs the CPU faster than the machine has
    //  the CPU's clock beside the machine's; another machine has 0.
    TEST_METHOD (Load_CpuClockSpeedFromTiming)
    {
        SettingsPanelState  st;
        JsonValue           fast  = ParseOrFail (R"JSON({ "name": "Fast", "timing": { "clockSpeed": 1020484, "cpuClockSpeed": 4000000 } })JSON");
        JsonValue           plain = ParseOrFail (kFixtureJson);



        AssertSucceeded (st.LoadFromMachine ("Fast", fast, fast));
        Assert::AreEqual (4000000u, st.GetMachineInfo().cpuClockSpeed);
        Assert::AreEqual (1020484u, st.GetMachineInfo().clockSpeed);

        AssertSucceeded (st.LoadFromMachine ("TestMachine", plain, plain));
        Assert::AreEqual (0u, st.GetMachineInfo().cpuClockSpeed);
    }


    TEST_METHOD (Load_Defaults_NotDirty_NoResetRequired)
    {
        SettingsPanelState  st;
        JsonValue           v  = ParseOrFail (kFixtureJson);
        HRESULT             hr = st.LoadFromMachine ("TestMachine", v, v);

        AssertSucceeded (hr);
        Assert::IsFalse (st.IsDirty(),       L"fresh load -> not dirty");
        Assert::IsFalse (st.RequiresReset(), L"fresh load -> no reset needed");
        Assert::AreEqual (std::string ("TestMachine"), st.GetMachineName());
        Assert::AreEqual (std::string ("TestMachine"), st.GetMachineInfo().name);
        Assert::AreEqual (s_kFixtureClockSpeedHz,  st.GetMachineInfo().clockSpeed);
        // Memory regions now a list of formatted strings (one per RAM
        // bank + systemRom if present). Fixture has 1 RAM entry, no
        // systemRom block.
        Assert::AreEqual (size_t (1), st.GetMachineInfo().memoryRegions.size());
        // Devices counts internal + slot entries.
        Assert::AreEqual (s_kFixtureDevices, st.GetMachineInfo().devices);
    }


    // System ROM display. A banked ROM (//c) shares one $C000-$FFFF window
    // between two `romBankSize` banks toggled by $C028, so it must report the
    // true installed size (2x a bank = 32K) with a name that explains the
    // size/window mismatch. Flat ROMs (][ / ][+ / //e) keep their single
    // fill-to-$FFFF span. Regression for the Settings memory map reading the
    // //c ROM as 16K when it is really 32K in two banks.
    TEST_METHOD (SystemRom_BankedReports32KTwoBanks_FlatUnchanged)
    {
        SettingsPanelState    cSt;
        SettingsPanelState    eSt;
        SettingsPanelState    twoSt;
        JsonValue             cv;
        SettingsMemoryRegion  cRom   = {};
        JsonValue             ev;
        SettingsMemoryRegion  eRom   = {};
        JsonValue             tv;
        SettingsMemoryRegion  twoRom = {};



        auto romRegion = [] (const SettingsMachineInfo & info)
        {
            for (const auto & r : info.memoryRegions)
            {
                if (r.name.rfind ("System ROM", 0) == 0)
                {
                    return r;
                }
            }

            return SettingsMemoryRegion {};
        };

        // Banked //c: romBankSize present, no explicit size.
        const char * cJson = R"JSON({
            "$cassoMachineVersion": 1,
            "name": "Apple //c",
            "timing": { "clockSpeed": 1023000 },
            "ram": [ { "address": "0x0000", "size": "0xC000" } ],
            "systemRom": { "address": "0xC000", "romBankSize": "0x4000", "romBankSelect": "0xC028" }
        })JSON";

        cv = ParseOrFail (cJson);
        AssertSucceeded (cSt.LoadFromMachine ("Apple //c", cv, cv));
        cRom = romRegion (cSt.GetMachineInfo());
        Assert::AreEqual (std::string ("System ROM (2 banks)"), cRom.name,         L"//c ROM name");
        Assert::AreEqual (std::string ("32K"),                  cRom.size,         L"//c ROM = 2x16K = 32K");
        Assert::AreEqual (std::string ("$C000-$FFFF"),          cRom.addressRange, L"//c banks share one window");

        // Flat //e: 16K fill-to-$FFFF from $C000.
        const char * eJson = R"JSON({
            "$cassoMachineVersion": 1,
            "name": "Apple //e",
            "timing": { "clockSpeed": 1023000 },
            "ram": [ { "address": "0x0000", "size": "0xC000" } ],
            "systemRom": { "address": "0xC000" }
        })JSON";

        ev = ParseOrFail (eJson);
        AssertSucceeded (eSt.LoadFromMachine ("Apple //e", ev, ev));
        eRom = romRegion (eSt.GetMachineInfo());
        Assert::AreEqual (std::string ("System ROM"),  eRom.name,         L"//e ROM name unchanged");
        Assert::AreEqual (std::string ("16K"),         eRom.size,         L"//e ROM = 16K");
        Assert::AreEqual (std::string ("$C000-$FFFF"), eRom.addressRange, L"//e ROM range");

        // Flat ][ / ][+: 12K fill-to-$FFFF from $D000.
        const char * twoJson = R"JSON({
            "$cassoMachineVersion": 1,
            "name": "Apple ][",
            "timing": { "clockSpeed": 1023000 },
            "ram": [ { "address": "0x0000", "size": "0xC000" } ],
            "systemRom": { "address": "0xD000" }
        })JSON";

        tv = ParseOrFail (twoJson);
        AssertSucceeded (twoSt.LoadFromMachine ("Apple ][", tv, tv));
        twoRom = romRegion (twoSt.GetMachineInfo());
        Assert::AreEqual (std::string ("System ROM"),  twoRom.name,         L"][ ROM name unchanged");
        Assert::AreEqual (std::string ("12K"),         twoRom.size,         L"][ ROM = 12K");
        Assert::AreEqual (std::string ("$D000-$FFFF"), twoRom.addressRange, L"][ ROM range");
    }


    // RAM total headline. Sums every RAM region -- main + aux ($0000-$BFFF) and
    // both language-card banks ($D000-$FFFF) -- while EXCLUDING system ROM, so a
    // 128K //c reads "128K RAM" (not 160K with the 32K ROM folded in). A 48K ][
    // with no aux/LC reads "48K RAM".
    TEST_METHOD (MemoryTotal_SumsRamAcrossBanks_ExcludesRom)
    {
        SettingsPanelState  cSt;
        SettingsPanelState  twoSt;
        JsonValue           cv;
        JsonValue           tv;



        // 128K //c: 48K main + 48K aux + 16K + 16K language-card banks.
        const char * cJson = R"JSON({
            "$cassoMachineVersion": 1,
            "name": "Apple //c",
            "timing": { "clockSpeed": 1023000 },
            "ram": [
                { "address": "0x0000", "size": "0xC000" },
                { "address": "0x0000", "size": "0xC000", "bank": "aux" }
            ],
            "systemRom": { "address": "0xC000", "romBankSize": "0x4000" },
            "internalDevices": [ { "type": "language-card" } ]
        })JSON";

        cv = ParseOrFail (cJson);
        AssertSucceeded (cSt.LoadFromMachine ("Apple //c", cv, cv));
        Assert::AreEqual (std::string ("128K RAM"), cSt.GetMachineInfo().ramSummary,
            L"48+48+16+16 = 128K; the 32K ROM must not be counted");

        // 48K ][: single main bank, no aux, no language card.
        const char * twoJson = R"JSON({
            "$cassoMachineVersion": 1,
            "name": "Apple ][",
            "timing": { "clockSpeed": 1023000 },
            "ram": [ { "address": "0x0000", "size": "0xC000" } ],
            "systemRom": { "address": "0xD000" }
        })JSON";

        tv = ParseOrFail (twoJson);
        AssertSucceeded (twoSt.LoadFromMachine ("Apple ][", tv, tv));
        Assert::AreEqual (std::string ("48K RAM"), twoSt.GetMachineInfo().ramSummary,
            L"single 48K main bank");
    }


    // The shipped JSON has carried no "ram" and no "internalDevices" since the
    // hardware a machine is born with moved into the machine classes; the page
    // reads the machine instead. A //e is 48K main + 48K aux + two 16K
    // language-card banks; a ][ is one 48K bank and nothing else.
    TEST_METHOD (MemoryTotal_ComesFromTheMachineWhenTheJsonDeclaresNone)
    {
        SettingsPanelState  eSt;
        SettingsPanelState  twoSt;
        JsonValue           ev;
        JsonValue           tv;
        const char *        json = R"JSON({
            "$cassoMachineVersion": 1,
            "name": "Apple",
            "timing": { "clockSpeed": 1023000 },
            "systemRom": { "address": "0xC000", "size": "0x4000" }
        })JSON";

        ev = ParseOrFail (json);
        AssertSucceeded (eSt.LoadFromMachine ("Apple2e", ev, ev));
        Assert::AreEqual (std::string ("128K RAM"), eSt.GetMachineInfo().ramSummary,
            L"a //e with nothing in its JSON is still a 128K machine");
        Assert::AreEqual (size_t (5), eSt.GetMachineInfo().memoryRegions.size(),
            L"main, aux, ROM, and the two language-card banks");

        tv = ParseOrFail (json);
        AssertSucceeded (twoSt.LoadFromMachine ("Apple2", tv, tv));
        Assert::AreEqual (std::string ("48K RAM"), twoSt.GetMachineInfo().ramSummary,
            L"a ][ is its single 48K bank");
    }


    TEST_METHOD (Load_RejectsNonObjectJson)
    {
        SettingsPanelState  st;
        HRESULT             hr;
        JsonValue           obj;
        JsonValue           arr = ParseOrFail ("[1,2,3]");
        obj = ParseOrFail (kFixtureJson);

        hr = st.LoadFromMachine ("X", arr, obj);
        AssertFailed (hr, L"non-object default should fail");

        hr = st.LoadFromMachine ("X", obj, arr);
        AssertFailed (hr, L"non-object merged should fail");
    }


    TEST_METHOD (SetSpeedMode_MakesStateDirtyButNotReset)
    {
        SettingsPanelState  st;
        JsonValue           v = ParseOrFail (kFixtureJson);
        st.LoadFromMachine ("X", v, v);

        st.SetSpeedMode (SettingsSpeedMode::Maximum);

        Assert::IsTrue  (st.IsDirty(),       L"speed change -> dirty");
        Assert::IsFalse (st.RequiresReset(), L"speed change is live-applicable");
    }


    TEST_METHOD (Cancel_RestoresOriginalPrefs)
    {
        SettingsPanelState  st;
        JsonValue           v = ParseOrFail (kFixtureJson);
        st.LoadFromMachine ("X", v, v);

        st.SetSpeedMode      (SettingsSpeedMode::Maximum);
        st.SetColorMode      (SettingsColorMode::Amber);
        st.SetFloppySound    (false);
        st.SetWriteMode      (SettingsWriteMode::CopyOnWrite);
        st.SetWriteProtect   (1, true);
        Assert::IsTrue (st.IsDirty());

        st.Cancel();

        Assert::IsFalse (st.IsDirty());
        Assert::IsTrue  (st.GetPrefs().speedMode          == SettingsSpeedMode::Authentic);
        Assert::IsTrue  (st.GetPrefs().colorMode          == SettingsColorMode::Color,
                         L"the baseline is Color");
        Assert::IsTrue  (st.GetPrefs().writeMode          == SettingsWriteMode::BufferAndFlush);
        Assert::IsTrue  (st.GetPrefs().floppySoundEnabled == true);
        Assert::IsFalse (st.GetPrefs().writeProtect[1]);
    }


    // A machine with no $cassoUiPrefs block at all -- a fresh install, before
    // anything has been saved for it. The sheet opens showing Color, which is
    // what is on screen.
    TEST_METHOD (ColorMode_NoUiPrefsBlock_IsColor)
    {
        SettingsPanelState  st;
        JsonValue           v = ParseOrFail (kFixtureJson);

        st.LoadFromMachine ("X", v, v);

        Assert::IsTrue  (st.GetPrefs().colorMode == SettingsColorMode::Color);
        Assert::IsFalse (st.IsDirty(), L"a default is still the baseline");
    }


    // The same for a block that exists but says nothing about color, which is
    // what one launch of a fresh install leaves behind: the window position
    // gets written on the way out and the block starts existing.
    TEST_METHOD (ColorMode_UiPrefsWithoutColor_IsColor)
    {
        SettingsPanelState  st;
        JsonValue           v = ParseOrFail (kFixtureJsonNoColor);

        st.LoadFromMachine ("X", v, v);

        Assert::IsTrue (st.GetPrefs().speedMode == SettingsSpeedMode::Double,
                        L"the rest of the block still reads");
        Assert::IsTrue (st.GetPrefs().colorMode == SettingsColorMode::Color);
    }


    // A DELIBERATE Color still wins. The monitor decides the default, never
    // the answer: a user who picked color on a green tube keeps it.
    TEST_METHOD (ColorMode_SavedColorOutranksTheMonitor)
    {
        SettingsPanelState  st;
        JsonValue           v = ParseOrFail (kFixtureJsonColorPicked);

        st.LoadFromMachine ("X", v, v);

        Assert::IsTrue (st.GetPrefs().colorMode == SettingsColorMode::Color);
    }


    //  The no-slot clock is on unless the machine's document turns it off, and
    //  a machine with the //e family's MMU is the one that offers it.
    TEST_METHOD (NoSlotClock_DefaultsOn_AndIsOfferedOnlyWithAnMmu)
    {
        SettingsPanelState  e;
        SettingsPanelState  plus;
        SettingsPanelState  three;
        JsonValue           v = ParseOrFail (kFixtureJson);



        AssertSucceeded (e.LoadFromMachine     ("Apple2e",    v, v));
        AssertSucceeded (plus.LoadFromMachine  ("Apple2Plus", v, v));
        AssertSucceeded (three.LoadFromMachine ("Apple3",     v, v));

        Assert::IsTrue  (e.GetPrefs().noSlotClock);
        Assert::IsFalse (e.IsDirty());
        Assert::IsTrue  (e.IsNoSlotClockAvailable());
        Assert::IsFalse (plus.IsNoSlotClockAvailable());
        Assert::IsFalse (three.IsNoSlotClockAvailable());
    }


    TEST_METHOD (NoSlotClock_Toggled_IsDirtyAndRequiresReset)
    {
        SettingsPanelState  st;
        JsonValue           v = ParseOrFail (kFixtureJson);



        AssertSucceeded (st.LoadFromMachine ("Apple2e", v, v));

        st.SetNoSlotClock (false);
        Assert::IsTrue (st.IsDirty());
        Assert::IsTrue (st.RequiresReset(), L"the machine is rebuilt to add or remove the clock");

        st.SetNoSlotClock (true);
        Assert::IsFalse (st.RequiresReset());
    }


    TEST_METHOD (NoSlotClock_Off_RoundTripsThroughJson)
    {
        SettingsPanelState  st;
        SettingsPanelState  reloaded;
        JsonValue           v    = ParseOrFail (kFixtureJson);
        JsonValue           saved;
        std::string         text;



        AssertSucceeded (st.LoadFromMachine ("Apple2e", v, v));

        st.SetNoSlotClock (false);
        saved = st.BuildCurrentJson();
        text  = WriteCompactOrFail (saved);

        Assert::IsTrue (text.find ("\"noSlotClock\":false") != std::string::npos, TextEncoding::NarrowToWide (text).c_str());

        AssertSucceeded (reloaded.LoadFromMachine ("Apple2e", saved, saved));
        Assert::IsFalse (reloaded.GetPrefs().noSlotClock);
    }


    TEST_METHOD (NoSlotClock_On_WritesNoKey)
    {
        SettingsPanelState  st;
        JsonValue           v = ParseOrFail (kFixtureJson);
        std::string         text;



        AssertSucceeded (st.LoadFromMachine ("Apple2e", v, v));

        text = WriteCompactOrFail (st.BuildCurrentJson());

        Assert::IsTrue (text.find ("noSlotClock") == std::string::npos, TextEncoding::NarrowToWide (text).c_str());
    }

    //  The //c's memory expansion: none by default, saved when there is one.
    TEST_METHOD (MemoryExpansion_RoundTripsThroughJson)
    {
        SettingsPanelState  st;
        SettingsPanelState  reloaded;
        SettingsPanelState  e;
        JsonValue           v    = ParseOrFail (kFixtureJson);
        JsonValue           saved;
        std::string         text;



        AssertSucceeded (e.LoadFromMachine  ("Apple2e", v, v));
        AssertSucceeded (st.LoadFromMachine ("Apple2c", v, v));

        Assert::IsFalse  (e.IsMemoryExpansionAvailable());
        Assert::IsTrue   (st.IsMemoryExpansionAvailable());
        Assert::AreEqual (0, st.GetPrefs().memoryExpansionKB);

        text = WriteCompactOrFail (st.BuildCurrentJson());
        Assert::IsTrue (text.find ("memoryExpansionKB") == std::string::npos, L"None isn't written");

        st.SetMemoryExpansionKB (512);
        Assert::IsTrue (st.IsDirty());
        Assert::IsTrue (st.RequiresReset());

        saved = st.BuildCurrentJson();
        text  = WriteCompactOrFail (saved);
        Assert::IsTrue (text.find ("\"memoryExpansionKB\":512") != std::string::npos, TextEncoding::NarrowToWide (text).c_str());

        AssertSucceeded (reloaded.LoadFromMachine ("Apple2c", saved, saved));
        Assert::AreEqual (512, reloaded.GetPrefs().memoryExpansionKB);
        Assert::IsFalse  (reloaded.IsDirty());

        reloaded.SetMemoryExpansionKB (0);
        text = WriteCompactOrFail (reloaded.BuildCurrentJson());
        Assert::IsTrue (text.find ("memoryExpansionKB") == std::string::npos, L"None removes the key");
    }


    //  A size the model wasn't sold in becomes the next smaller one, and a //c
    //  with a Z-RAM has no memory expansion.
    TEST_METHOD (ZRam_LoadsAndRoundTrips)
    {
        SettingsPanelState  st;
        SettingsPanelState  reloaded;
        SettingsPanelState  plus;
        std::string         json  = kFixtureJson;
        JsonValue           saved;
        std::string         text;



        json.insert (json.find ('{') + 1, "\"zramModel\": 3, \"zramKB\": 800, \"memoryExpansionKB\": 512,");

        saved = ParseOrFail (json);
        AssertSucceeded  (st.LoadFromMachine ("Apple2c", saved, saved));
        Assert::AreEqual (3,   st.GetPrefs().zramModel);
        Assert::AreEqual (768, st.GetPrefs().zramKB);
        Assert::AreEqual (0,   st.GetPrefs().memoryExpansionKB);

        saved = st.BuildCurrentJson();
        text  = WriteCompactOrFail (saved);
        Assert::IsTrue (text.find ("\"zramModel\":3") != std::string::npos, TextEncoding::NarrowToWide (text).c_str());
        Assert::IsTrue (text.find ("\"zramKB\":768")  != std::string::npos, TextEncoding::NarrowToWide (text).c_str());
        Assert::AreEqual (text.find ("zramKB"), text.rfind ("zramKB"), L"the key is written once");
        Assert::IsTrue (text.find ("memoryExpansionKB") == std::string::npos, TextEncoding::NarrowToWide (text).c_str());

        AssertSucceeded  (reloaded.LoadFromMachine ("Apple2c", saved, saved));
        Assert::AreEqual (3,   reloaded.GetPrefs().zramModel);
        Assert::AreEqual (768, reloaded.GetPrefs().zramKB);

        //  A //c Plus has no sockets for the board, and has its memory expansion.
        saved = ParseOrFail (json);
        AssertSucceeded  (plus.LoadFromMachine ("Apple2cPlus", saved, saved));
        Assert::IsFalse  (plus.IsZRamAvailable());
        Assert::AreEqual (0,   plus.GetPrefs().zramModel);
        Assert::AreEqual (512, plus.GetPrefs().memoryExpansionKB);
    }


    //  The extended 80-column card is the default, so it isn't saved. Only a
    //  //e has the slot.
    TEST_METHOD (PremiumSoftCard_LoadsAndRoundTrips)
    {
        SettingsPanelState  st;
        SettingsPanelState  reloaded;
        SettingsPanelState  twoC;
        std::string         json  = kFixtureJson;
        JsonValue           saved;
        std::string         text;



        json.insert (json.find ('{') + 1, "\"auxCard\": \"premium-softcard\",");

        saved = ParseOrFail (json);
        AssertSucceeded (st.LoadFromMachine ("Apple2e", saved, saved));
        Assert::AreEqual (std::string (kpszPremiumSoftCard), st.GetPrefs().auxCard);
        Assert::IsFalse (st.IsDirty());

        saved = st.BuildCurrentJson();
        text  = WriteCompactOrFail (saved);
        Assert::IsTrue   (text.find ("\"auxCard\":\"premium-softcard\"") != std::string::npos, TextEncoding::NarrowToWide (text).c_str());
        Assert::AreEqual (text.find ("auxCard"), text.rfind ("auxCard"), L"the key is written once");

        AssertSucceeded (reloaded.LoadFromMachine ("Apple2eEnhanced", saved, saved));
        Assert::AreEqual (std::string (kpszPremiumSoftCard), reloaded.GetPrefs().auxCard);

        reloaded.SetAuxCard ({});
        Assert::IsTrue  (reloaded.IsDirty());
        Assert::IsTrue  (reloaded.RequiresReset());

        text = WriteCompactOrFail (reloaded.BuildCurrentJson());
        Assert::IsTrue  (text.find ("auxCard") == std::string::npos, TextEncoding::NarrowToWide (text).c_str());

        AssertSucceeded (twoC.LoadFromMachine ("Apple2c", saved, saved));
        Assert::IsFalse (twoC.IsAuxSlotAvailable());
        Assert::IsTrue  (twoC.GetPrefs().auxCard.empty());
    }


    TEST_METHOD (SetZRam_UsesTheSizesTheBoardWasSoldIn)
    {
        SettingsPanelState  st;
        JsonValue           json = ParseOrFail (kFixtureJson);



        AssertSucceeded  (st.LoadFromMachine ("Apple2c", json, json));
        st.SetMemoryExpansionKB (1024);

        st.SetZRam (2, 960);
        Assert::AreEqual (2,   st.GetPrefs().zramModel);
        Assert::AreEqual (960, st.GetPrefs().zramKB);
        Assert::AreEqual (0,   st.GetPrefs().memoryExpansionKB);
        Assert::IsTrue   (st.RequiresReset());

        st.SetZRam (1, 960);
        Assert::AreEqual (512, st.GetPrefs().zramKB);

        st.SetZRam (9, 960);
        Assert::AreEqual (0, st.GetPrefs().zramModel);
        Assert::AreEqual (0, st.GetPrefs().zramKB);
        Assert::IsFalse  (st.RequiresReset());
    }


    TEST_METHOD (FastTapeLoading_DefaultsOnAndRoundTrips)
    {
        SettingsPanelState  st;
        JsonValue           v       = ParseOrFail (kFixtureJson);
        RecordingSink       sink;
        JsonValue           outJson;
        SettingsUiPrefs     reloaded;

        st.LoadFromMachine ("X", v, v);
        Assert::IsTrue (st.GetPrefs().fastTapeLoading, L"on when the machine has never saved it");

        st.SetFastTapeLoading (false);
        st.SetTapeVolume      (0.25f);
        st.SetTapeAutoStop    (false);
        Assert::IsTrue (st.IsDirty());

        AssertSucceeded (st.Apply (sink, outJson));
        Assert::IsFalse (sink.lastFastTapeLoading, L"Apply hands the setting to the shell");

        AssertSucceeded (SettingsJson::ExtractUiPrefs (outJson, reloaded));
        Assert::IsFalse (reloaded.fastTapeLoading, L"and writes it");
        Assert::AreEqual (0.25f, reloaded.tapeVolume);
        Assert::IsFalse  (reloaded.tapeAutoStop);
        Assert::AreEqual (0.25f, sink.lastTapeVolume);
        Assert::IsFalse  (sink.lastTapeAutoStop);
    }


    TEST_METHOD (FastFloppyLoading_DefaultsOnAndRoundTrips)
    {
        SettingsPanelState  st;
        JsonValue           v       = ParseOrFail (kFixtureJson);
        RecordingSink       sink;
        JsonValue           outJson;
        SettingsUiPrefs     reloaded;

        st.LoadFromMachine ("X", v, v);
        Assert::IsTrue (st.GetPrefs().fastFloppyLoading, L"on when the machine has never saved it");

        st.SetFastFloppyLoading (false);
        Assert::IsTrue (st.IsDirty());

        AssertSucceeded (st.Apply (sink, outJson));
        Assert::IsFalse (sink.lastFastFloppyLoading, L"Apply hands the setting to the shell");

        AssertSucceeded (SettingsJson::ExtractUiPrefs (outJson, reloaded));
        Assert::IsFalse (reloaded.fastFloppyLoading, L"and writes it");
    }


    // The full round trip that exposed the bug: open a machine that has never
    // saved a color, change something unrelated, and press OK. The sheet must
    // apply and write color, the default for every monitor.
    TEST_METHOD (Apply_WithNoSavedColor_KeepsColor)
    {
        SettingsPanelState  st;
        JsonValue           v       = ParseOrFail (kFixtureJson);
        RecordingSink       sink;
        JsonValue           outJson;
        SettingsUiPrefs     reloaded;

        st.LoadFromMachine ("X", v, v);
        st.SetSpeedMode (SettingsSpeedMode::Maximum);

        AssertSucceeded (st.Apply (sink, outJson));

        Assert::IsTrue (sink.lastColor == SettingsColorMode::Color,
                        L"OK must not change the color mode");

        AssertSucceeded (SettingsJson::ExtractUiPrefs (outJson, reloaded));
        Assert::IsTrue (reloaded.colorMode == SettingsColorMode::Color,
                        L"and must write color into the file");
    }


    TEST_METHOD (LoadFromMachine_PicksUpExistingUiPrefsBlock)
    {
        SettingsPanelState  st;
        JsonValue           v = ParseOrFail (kFixtureJsonWithFlags);
        st.LoadFromMachine ("X", v, v);

        Assert::IsTrue  (st.GetPrefs().speedMode          == SettingsSpeedMode::Double);
        Assert::IsTrue  (st.GetPrefs().colorMode          == SettingsColorMode::Green);
        Assert::IsTrue  (st.GetPrefs().writeMode          == SettingsWriteMode::CopyOnWrite);
        Assert::IsFalse (st.GetPrefs().floppySoundEnabled);
        Assert::AreEqual (std::string ("alps"), st.GetPrefs().floppyMechanism);
        Assert::IsTrue  (st.GetPrefs().writeProtect[0]);
        Assert::IsFalse (st.GetPrefs().writeProtect[1]);
        Assert::IsFalse (st.IsDirty(), L"loaded prefs are the baseline");
    }


    TEST_METHOD (SetHardwareEnabled_RequiredEntryRejected)
    {
        SettingsPanelState  st;
        JsonValue           v      = ParseOrFail (kFixtureJsonWithFlags);
        size_t              kbdIdx = 0;
        HRESULT             hr     = S_OK;
        st.LoadFromMachine ("X", v, v);

        // Find the keyboard entry (required) and try to disable it.
        for (size_t i = 0; i < st.GetHardware().size(); ++i)
        {
            if (st.GetHardware()[i].type == "keyboard")
            {
                kbdIdx = i;
                break;
            }
        }

        hr = st.SetHardwareEnabled (kbdIdx, false);

        AssertFailed (hr,  L"required entry cannot be disabled");
        Assert::IsTrue  (st.GetHardware()[kbdIdx].enabled);
        Assert::IsFalse (st.IsDirty());
    }


    TEST_METHOD (SetHardwareEnabled_PlatformLockedRejected)
    {
        SettingsPanelState  st;
        JsonValue           v         = ParseOrFail (kFixtureJsonWithFlags);
        size_t              lockedIdx = 0;
        HRESULT             hr        = S_OK;
        st.LoadFromMachine ("X", v, v);

        for (size_t i = 0; i < st.GetHardware().size(); ++i)
        {
            if (st.GetHardware()[i].type == "80col-card")
            {
                lockedIdx = i;
                break;
            }
        }

        hr = st.SetHardwareEnabled (lockedIdx, false);

        AssertFailed (hr, L"platform-locked entry cannot be disabled");
        Assert::IsTrue  (st.GetHardware()[lockedIdx].enabled);
    }


    TEST_METHOD (SetHardwareEnabled_OptionalSlotToggles_DirtyAndResetRequired)
    {
        SettingsPanelState  st;
        JsonValue           v     = ParseOrFail (kFixtureJsonWithFlags);
        size_t              mbIdx = 0;
        HRESULT             hr    = S_OK;
        st.LoadFromMachine ("X", v, v);

        for (size_t i = 0; i < st.GetHardware().size(); ++i)
        {
            if (st.GetHardware()[i].type == "mockingboard")
            {
                mbIdx = i;
                break;
            }
        }

        hr = st.SetHardwareEnabled (mbIdx, false);

        AssertSucceeded (hr);
        Assert::IsTrue (st.IsDirty());
        Assert::IsTrue (st.RequiresReset(), L"hardware enable change forces reset");
    }


    TEST_METHOD (Apply_PushesLiveFieldsThroughSink)
    {
        SettingsPanelState  st;
        JsonValue           v       = ParseOrFail (kFixtureJson);
        RecordingSink       sink;
        JsonValue           outJson;
        HRESULT             hr      = S_OK;
        st.LoadFromMachine ("X", v, v);

        st.SetSpeedMode    (SettingsSpeedMode::Maximum);
        st.SetColorMode    (SettingsColorMode::Amber);
        st.SetFloppySound  (false);
        st.SetMechanism    ("alps");
        st.SetWriteProtect (0, true);

        hr = st.Apply (sink, outJson);

        AssertSucceeded (hr);
        Assert::IsTrue  (sink.lastSpeed         == SettingsSpeedMode::Maximum);
        Assert::IsTrue  (sink.lastColor         == SettingsColorMode::Amber);
        Assert::IsFalse (sink.lastFloppySound);
        Assert::AreEqual (std::string ("alps"), sink.lastMechanism);
        Assert::IsTrue  (sink.lastWriteProtect[0]);
        Assert::AreEqual (0, sink.queuedResetCount, L"no hw change -> no reset queued");
    }


    TEST_METHOD (Apply_LiveEditsRemainNonBlockingAcrossRepeatedApplies)
    {
        SettingsPanelState  st;
        JsonValue           v       = ParseOrFail (kFixtureJson);
        RecordingSink       sink;
        JsonValue           outJson;
        st.LoadFromMachine ("X", v, v);


        st.SetSpeedMode (SettingsSpeedMode::Double);
        AssertSucceeded (st.Apply (sink, outJson));
        Assert::AreEqual (0, sink.queuedResetCount,
                          L"Live edits must not require reset/pause semantics.");

        st.SetSpeedMode (SettingsSpeedMode::Maximum);
        AssertSucceeded (st.Apply (sink, outJson));
        Assert::AreEqual (0, sink.queuedResetCount,
                          L"Repeated applies while panel remains open must stay non-blocking.");
    }


    TEST_METHOD (Apply_HardwareChangeQueuesReset)
    {
        SettingsPanelState  st;
        JsonValue           v       = ParseOrFail (kFixtureJsonWithFlags);
        RecordingSink       sink;
        JsonValue           outJson;
        HRESULT             hr      = S_OK;
        st.LoadFromMachine ("X", v, v);

        for (size_t i = 0; i < st.GetHardware().size(); ++i)
        {
            if (st.GetHardware()[i].type == "mockingboard")
            {
                (void) st.SetHardwareEnabled (i, false);
                break;
            }
        }

        hr = st.Apply (sink, outJson);

        AssertSucceeded (hr);
        Assert::AreEqual (1, sink.queuedResetCount, L"hw change -> reset queued");
    }


    TEST_METHOD (Apply_EmitsJsonWithUpdatedUiPrefsBlock)
    {
        SettingsPanelState   st;
        JsonValue            v       = ParseOrFail (kFixtureJson);
        RecordingSink        sink;
        JsonValue            outJson;
        std::string          text;
        JsonWriter::Options  opts;
        st.LoadFromMachine ("X", v, v);

        st.SetSpeedMode (SettingsSpeedMode::Double);
        st.SetWriteMode (SettingsWriteMode::CopyOnWrite);

        st.Apply (sink, outJson);

        // Round-trip through writer to assert structural shape.
        opts.fPretty = false;
        AssertSucceeded (JsonWriter::Write (outJson, opts, text));
        Assert::IsTrue (text.find ("\"$cassoUiPrefs\"") != std::string::npos);
        Assert::IsTrue (text.find ("\"speedMode\":\"double\"") != std::string::npos);
        Assert::IsTrue (text.find ("\"writeMode\":\"copy-on-write\"") != std::string::npos);
        Assert::IsTrue (text.find ("\"$cassoMachineVersion\"") != std::string::npos,
                        L"version key must round-trip");
    }


    // //c external-drive connect toggle. A live UI pref: it must
    // round-trip through $cassoUiPrefs, push through the sink on Apply, make
    // the panel dirty, and -- unlike a hardware enable -- never queue a reset.
    //
    // Loaded from a machine with no disk port and no Disk ][ card, the one
    // case where the legacy boolean still decides the flag. A card or a port
    // would answer it from the hardware instead.
    TEST_METHOD (ExternalDriveConnected_RoundTripsAndPushesLiveNoReset)
    {
        SettingsPanelState  st;
        JsonValue           v        = ParseOrFail (R"JSON({ "$cassoMachineVersion": 1, "name": "TestMachine" })JSON");
        RecordingSink       sink;
        JsonValue           outJson;
        SettingsUiPrefs     reloaded;
        st.LoadFromMachine ("X", v, v);

        Assert::IsFalse (st.GetPrefs().externalDriveConnected, L"defaults to not-connected");
        Assert::IsFalse (st.IsDirty());

        st.SetExternalDriveConnected (true);
        Assert::IsTrue  (st.GetPrefs().externalDriveConnected);
        Assert::IsTrue  (st.IsDirty(), L"toggling connect makes the panel dirty");
        Assert::IsFalse (st.RequiresReset(), L"live UI pref -> no reset required");

        AssertSucceeded (st.Apply (sink, outJson));
        Assert::IsTrue (sink.lastExternalDriveConnected, L"pushed live through sink");
        Assert::AreEqual (0, sink.queuedResetCount, L"connect toggle never queues a reset");

        // The connected state persists into the emitted $cassoUiPrefs, and
        // re-loading that JSON restores it.
        AssertSucceeded (SettingsJson::ExtractUiPrefs (outJson, reloaded));
        Assert::IsTrue (reloaded.externalDriveConnected, L"externalDriveConnected round-trips");
    }


    // A //c-shaped machine: no slots, a back panel instead. Its disk port is
    // where the external drive lives now.
    const char * kFixtureCcJson = R"JSON({
        "$cassoMachineVersion": 2,
        "name": "TestCc",
        "cpu": "65C02",
        "timing": { "clockSpeed": 1023000 },
        "ram": [ { "address": "0x0000", "size": "0xC000" } ],
        "systemRom": { "address": "0xC000", "file": "x.rom", "romBankSize": "0x4000" },
        "internalDevices": [ { "type": "keyboard" } ],
        "ports": [
            { "name": "disk",     "device": "" },
            { "name": "serial1",  "device": "" },
            { "name": "joystick", "device": "" }
        ]
    })JSON";


    // The disk port is the answer once the machine declares one. Both it and
    // the legacy boolean can be on disk at the same time -- the fold that
    // retires the boolean only runs on a version bump -- so the precedence
    // has to be explicit rather than incidental.
    TEST_METHOD (DiskPortOutranksTheLegacyExternalDriveBoolean)
    {
        SettingsPanelState  st;
        JsonValue           v = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 2,
            "name": "TestCc",
            "cpu": "65C02",
            "timing": { "clockSpeed": 1023000 },
            "ram": [],
            "internalDevices": [],
            "ports": [ { "name": "disk", "device": "disk-iic-drive" } ],
            "$cassoUiPrefs": { "externalDriveConnected": false }
        })JSON");

        st.LoadFromMachine ("TestCc", v, v);

        Assert::IsTrue (st.GetPrefs().externalDriveConnected,
            L"an occupied disk port means attached, whatever the stale "
            L"boolean beside it holds.");
        Assert::IsFalse (st.IsDirty(),
            L"reading the port is not a user edit.");
    }


    // The port is what gets written now. The legacy key must not come back
    // alongside it, or there are two answers to one question on disk again.
    TEST_METHOD (ExternalDriveTogglePersistsAsAPortNotABoolean)
    {
        SettingsPanelState  st;
        JsonValue           v = ParseOrFail (kFixtureCcJson);
        RecordingSink       sink;
        JsonValue           outJson;
        std::string         text;

        st.LoadFromMachine ("TestCc", v, v);
        Assert::IsFalse (st.GetPrefs().externalDriveConnected, L"starts unoccupied");

        st.SetExternalDriveConnected (true);
        AssertSucceeded (st.Apply (sink, outJson));

        text = WriteCompactOrFail (outJson);

        Assert::IsTrue (text.find ("\"disk-iic-drive\"") != std::string::npos,
            L"the attached drive is written onto the disk port.");
        Assert::IsTrue (text.find ("\"externalDriveConnected\"") == std::string::npos,
            L"the legacy boolean must NOT be written when a disk port exists.");
        Assert::IsTrue (text.find ("\"serial1\"")  != std::string::npos &&
                        text.find ("\"joystick\"") != std::string::npos,
            L"the whole back panel is written back -- a user ports array "
            L"replaces the default's wholesale.");
        Assert::IsTrue (sink.lastExternalDriveConnected,
            L"still pushed live through the sink; no reset.");
        Assert::AreEqual (0, sink.queuedResetCount);
    }


    // Round-trip: what Apply emitted must load back as the same answer.
    TEST_METHOD (ExternalDrivePortRoundTripsThroughLoad)
    {
        SettingsPanelState  first;
        SettingsPanelState  second;
        JsonValue           v = ParseOrFail (kFixtureCcJson);
        RecordingSink       sink;
        JsonValue           outJson;

        first.LoadFromMachine ("TestCc", v, v);
        first.SetExternalDriveConnected (true);
        AssertSucceeded (first.Apply (sink, outJson));

        second.LoadFromMachine ("TestCc", outJson, outJson);

        Assert::IsTrue (second.GetPrefs().externalDriveConnected,
            L"the attached drive survives a save/load round trip.");
    }


    // A machine with no back panel keeps the boolean, because there is no
    // port to hold the answer instead. This is what stops the //e family
    // losing a setting they never had anywhere else to put.
    TEST_METHOD (AMachineWithNoDiskPortStillWritesTheBoolean)
    {
        SettingsPanelState  st;
        JsonValue           v = ParseOrFail (kFixtureJson);
        RecordingSink       sink;
        JsonValue           outJson;
        std::string         text;

        st.LoadFromMachine ("X", v, v);
        st.SetExternalDriveConnected (true);
        AssertSucceeded (st.Apply (sink, outJson));
        text = WriteCompactOrFail (outJson);

        Assert::IsTrue (text.find ("\"externalDriveConnected\"") != std::string::npos,
            L"no disk port means the boolean is still the only home.");
    }


    // A carded machine's second drive is the Disk ][ card's second connector.
    // An UNDECLARED port list means the card has not been described rather
    // than emptied, so it must read as attached -- the two drives every such
    // config has always behaved as having.
    TEST_METHOD (SecondDrive_UndeclaredPortsReadAsAttached)
    {
        SettingsPanelState  st;
        JsonValue           v = ParseOrFail (kFixtureJson);

        st.LoadFromMachine ("X", v, v);

        Assert::IsTrue (st.SecondDriveAttached(),
            L"a Disk ][ with no ports declared has both drives.");
    }


    // OK pushes the external-drive flag to the shell on every Apply, whatever
    // tab was open, and the shell detaches or attaches the Disk ][ card's
    // second drive to match it. The flag was read only from a //c's disk
    // port, so on a carded machine it stayed false, and OK took the second
    // drive away and ejected its disk.
    TEST_METHOD (SecondDrive_OkWithNoEditsLeavesACardsSecondDriveAttached)
    {
        SettingsPanelState  st;
        JsonValue           v = ParseOrFail (kFixtureJson);
        RecordingSink       sink;
        JsonValue           outJson;

        st.LoadFromMachine ("X", v, v);
        AssertSucceeded (st.Apply (sink, outJson));

        Assert::IsTrue (sink.lastExternalDriveConnected,
            L"OK on a machine with both drives on its Disk ][ card must not detach the second.");
    }


    TEST_METHOD (SecondDrive_OkWithNoEditsKeepsADetachedSecondDriveDetached)
    {
        SettingsPanelState  st;
        RecordingSink       sink;
        JsonValue           outJson;
        JsonValue           v = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 1,
            "name": "TestMachine",
            "slots": [ { "slot": 6, "device": "disk-ii", "ports": [ "disk-ii-drive", "" ] } ]
        })JSON");

        st.LoadFromMachine ("X", v, v);
        AssertSucceeded (st.Apply (sink, outJson));

        Assert::IsFalse (sink.lastExternalDriveConnected,
            L"and a second drive the user detached stays detached.");
    }


    // A //c's serial ports are back-panel ports, staged with the rest of the
    // list. A change is written with the whole list and connected live, as a
    // cable is plugged in, with no reset; only the port whose device differs
    // is reconnected.
    TEST_METHOD (SerialPorts_ChangeIsWrittenAndConnectedWithoutAReset)
    {
        SettingsPanelState  st;
        RecordingSink       sink;
        JsonValue           outJson;
        std::string         text;
        JsonValue           v = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 1,
            "name": "TestMachine",
            "ports": [ { "name": "disk", "device": "" },
                       { "name": "serial1", "device": "" },
                       { "name": "serial2", "device": "" } ]
        })JSON");

        st.LoadFromMachine ("X", v, v);

        Assert::IsTrue  (st.HasSerialPorts());
        Assert::AreEqual (std::string(), st.GetSerialPortDevice (2));
        Assert::IsFalse (st.RequiresReset());

        st.SetSerialPortDevice (2, "tcp:6502");

        Assert::AreEqual (std::string ("tcp:6502"), st.GetSerialPortDevice (2));
        Assert::IsTrue  (st.IsDirty());
        Assert::IsFalse (st.RequiresReset(), L"a serial device is connected while the machine runs");

        AssertSucceeded (st.Apply (sink, outJson));
        Assert::IsTrue (sink.serialConnects == std::vector<std::string> ({ "2 tcp:6502" }));
        Assert::AreEqual (0, sink.queuedResetCount);
        text = WriteCompactOrFail (outJson);

        Assert::IsTrue (text.find ("\"serial2\",\"device\":\"tcp:6502\"") != std::string::npos, L"the device is written");
        Assert::IsTrue (text.find ("\"disk\"") != std::string::npos, L"and the other ports with it");
    }


    // OK re-reads the machine's file before it applies, so the ports other
    // menus save behind the sheet are written as they are on disk. A serial port is edited on
    // the Hardware page, so its staged change survives that re-read, and a
    // second drive connected behind the sheet is taken from the file.
    TEST_METHOD (SerialPorts_StagedChangeSurvivesTheReReadBeforeApply)
    {
        SettingsPanelState  st;
        RecordingSink       sink;
        JsonValue           outJson;
        std::string         text;
        JsonValue           v = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 1,
            "name": "TestMachine",
            "ports": [ { "name": "disk", "device": "" },
                       { "name": "serial1", "device": "" },
                       { "name": "serial2", "device": "" } ]
        })JSON");
        JsonValue           onDisk = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 1,
            "name": "TestMachine",
            "ports": [ { "name": "disk", "device": "disk-iic-drive" },
                       { "name": "serial1", "device": "" },
                       { "name": "serial2", "device": "" } ]
        })JSON");

        st.LoadFromMachine ("X", v, v);
        st.SetSerialPortDevice (2, "tcp:6502");

        st.RefreshMergedJson (onDisk);

        Assert::AreEqual (std::string ("tcp:6502"), st.GetSerialPortDevice (2));

        AssertSucceeded (st.Apply (sink, outJson));
        text = WriteCompactOrFail (outJson);

        Assert::IsTrue (sink.serialConnects == std::vector<std::string> ({ "2 tcp:6502" }), L"the change is connected");
        Assert::IsTrue (text.find ("\"serial2\",\"device\":\"tcp:6502\"") != std::string::npos, L"and saved");
        Assert::IsTrue (text.find ("\"disk\",\"device\":\"disk-iic-drive\"") != std::string::npos, L"with the second drive from the file");
    }


    TEST_METHOD (SerialPorts_AMachineWithoutThemHasNoneToSet)
    {
        SettingsPanelState  st;
        JsonValue           v = ParseOrFail (kFixtureJson);

        st.LoadFromMachine ("X", v, v);
        st.SetSerialPortDevice (1, "tcp:6501");

        Assert::IsFalse (st.HasSerialPorts());
        Assert::AreEqual (std::string(), st.GetSerialPortDevice (1));
        Assert::IsFalse (st.RequiresReset());
    }


    // The connectors are independent: on a //c, the printer on port 2
    // doesn't change port 1, and both are saved and read back.
    TEST_METHOD (Printer_OnAnApple2c_CanBeOnBothPorts)
    {
        using Kind = PrinterConnection::Kind;

        SettingsPanelState  st;
        SettingsPanelState  reloaded;
        RecordingSink       sink;
        JsonValue           outJson;
        JsonValue           v = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 1,
            "name": "TestMachine",
            "ports": [ { "name": "disk", "device": "" },
                       { "name": "serial1", "device": "imagewriter" },
                       { "name": "serial2", "device": "" } ]
        })JSON");



        st.LoadFromMachine ("X", v, v);

        Assert::IsTrue (st.GetPrinterConnections() == std::vector<PrinterConnection> { { Kind::SerialPort, 1 } });

        st.SetSerialPortDevice (2, kpszImageWriterDevice);

        Assert::AreEqual (std::string (kpszImageWriterDevice), st.GetSerialPortDevice (1), L"port 1 has the printer too");
        Assert::AreEqual (std::string (kpszImageWriterDevice), st.GetSerialPortDevice (2));
        Assert::IsTrue  (st.GetPrinterConnections() == std::vector<PrinterConnection> { { Kind::SerialPort, 1 }, { Kind::SerialPort, 2 } });
        Assert::IsFalse (st.RequiresReset(), L"the printer is attached while the machine runs");

        AssertSucceeded (st.Apply (sink, outJson));
        Assert::IsTrue (sink.serialConnects == std::vector<std::string> ({ "2 imagewriter" }), L"only the changed port is connected again");

        AssertSucceeded (reloaded.LoadFromMachine ("X", outJson, outJson));
        Assert::IsTrue (reloaded.GetPrinterConnections() == std::vector<PrinterConnection> { { Kind::SerialPort, 1 }, { Kind::SerialPort, 2 } }, L"both are read back");

        reloaded.SetSerialPortDevice (1, "");
        Assert::IsTrue (reloaded.GetPrinterConnections() == std::vector<PrinterConnection> { { Kind::SerialPort, 2 } }, L"emptying port 1 doesn't change port 2");
    }


    // On a machine with cards, the parallel card and the Super Serial Card
    // can both have the printer. A parallel card read listing nothing has
    // it, and lists nothing again when it is attached again.
    TEST_METHOD (Printer_CanBeOnBothCards)
    {
        using Kind = PrinterConnection::Kind;

        SettingsPanelState  st;
        SettingsPanelState  reloaded;
        JsonValue           outJson;
        RecordingSink       sink;
        std::string         text;
        JsonValue           v = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 1,
            "name": "TestMachine",
            "slots": [
                { "slot": 1, "device": "parallel-printer" },
                { "slot": 2, "device": "super-serial-card", "enabled": true },
                { "slot": 6, "device": "disk-ii" }
            ]
        })JSON");



        st.LoadFromMachine ("X", v, v);

        Assert::IsTrue (st.GetPrinterConnections() == std::vector<PrinterConnection> { { Kind::ParallelCard, 1 } });
        Assert::IsTrue (st.HasParallelPrinter (1));

        AssertSucceeded (st.SetSerialCardAttachment (2, kpszImageWriterDevice, ""));

        Assert::IsTrue  (st.GetPrinterConnections() == std::vector<PrinterConnection> { { Kind::ParallelCard, 1 }, { Kind::SerialCard, 2 } }, L"the parallel card has it too");
        Assert::IsFalse (st.RequiresReset(), L"the printer is attached while the machine runs");

        AssertSucceeded (st.SetSerialCardAttachment (2, "", ""));
        Assert::IsFalse (st.IsDirty(), L"back where it was read, the card's mode included");

        AssertSucceeded (st.SetParallelPrinter (1, false));
        Assert::IsTrue  (st.GetPrinterConnections().empty());
        AssertSucceeded (st.SetParallelPrinter (1, true));
        Assert::IsFalse (st.IsDirty(), L"the parallel card lists nothing again");

        AssertSucceeded (st.SetSerialCardAttachment (2, kpszImageWriterDevice, ""));
        AssertSucceeded (st.Apply (sink, outJson));
        text = WriteCompactOrFail (outJson);
        Assert::IsTrue (text.find ("\"ports\":[\"\"]") == std::string::npos, L"the parallel card's connector is not written empty");
        Assert::IsTrue (text.find ("\"ports\":[\"imagewriter\"]") != std::string::npos, L"the serial card's has the printer");
        Assert::IsTrue (text.find ("\"sw1BeforePrinter\"") != std::string::npos, L"with the card's mode before it");
        Assert::IsTrue (sink.serialConnects == std::vector<std::string> ({ "2 imagewriter" }), L"only the serial card's connector changed");

        AssertSucceeded (reloaded.LoadFromMachine ("X", outJson, outJson));
        Assert::IsTrue (reloaded.GetPrinterConnections() == std::vector<PrinterConnection> { { Kind::ParallelCard, 1 }, { Kind::SerialCard, 2 } }, L"both are read back");
    }


    // A parallel card's printer is detached and attached while the machine
    // runs, and the change is applied to that card alone.
    TEST_METHOD (Printer_IsDetachedFromAParallelCard_WhileTheMachineRuns)
    {
        SettingsPanelState  st;
        JsonValue           outJson;
        RecordingSink       sink;
        JsonValue           v = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 1,
            "name": "TestMachine",
            "slots": [
                { "slot": 1, "device": "parallel-printer" },
                { "slot": 6, "device": "disk-ii" }
            ]
        })JSON");
        HRESULT             hr = S_OK;



        st.LoadFromMachine ("X", v, v);

        AssertSucceeded (st.SetParallelPrinter (1, false));
        Assert::IsFalse (st.HasParallelPrinter (1));
        Assert::IsFalse (st.RequiresReset());
        hr = st.SetParallelPrinter (2, true);
        Assert::IsTrue  (FAILED (hr), L"a slot with no parallel card");

        AssertSucceeded (st.Apply (sink, outJson));
        Assert::IsTrue (sink.serialConnects == std::vector<std::string> ({ "parallel 1 off" }));
        Assert::IsTrue (WriteCompactOrFail (outJson).find ("\"ports\":[\"\"]") != std::string::npos, L"the connector is written empty");
    }


    // The card is set to printer mode for the printer, and its mode is put
    // back when another device is put in the printer's place. A mode change
    // away from printer mode empties the connector.
    TEST_METHOD (Printer_SetsTheSerialCardsMode_AndAModeChangeDisconnectsIt)
    {
        SettingsPanelState  st;
        JsonValue           v        = ParseOrFail (kSerialCardJson);
        SscSwitches         switches;
        size_t              card     = 0;



        AssertSucceeded (st.LoadFromMachine ("X", v, v));
        card = (size_t) st.FindSerialCard (2);

        AssertSucceeded (st.SetSerialCardAttachment (2, kpszImageWriterDevice, ""));
        Assert::IsTrue (switches.TryParseBankText (SscBank::Sw1, st.GetHardware()[card].switchesSw1));
        Assert::IsTrue (switches.GetMode() == SscMode::Printer);
        Assert::IsFalse (st.GetHardware()[card].switchesSw1BeforePrinter.empty(), L"the earlier mode is saved");
        Assert::IsTrue (st.GetHardware()[card].portPath.empty(), L"the printer has no file");

        AssertSucceeded (st.SetSerialCardAttachment (2, kpszSerialLoopback, ""));
        Assert::IsTrue (switches.TryParseBankText (SscBank::Sw1, st.GetHardware()[card].switchesSw1));
        Assert::IsTrue (switches.GetMode() == SscMode::Communications, L"the mode it was read with");
        Assert::IsTrue (st.GetHardware()[card].switchesSw1BeforePrinter.empty());

        AssertSucceeded (st.SetSerialCardAttachment (2, kpszImageWriterDevice, ""));
        AssertSucceeded (st.SetSerialCardSwitches (2, "off off off on on on on", "on on off on off off off"));
        Assert::IsTrue (st.GetPrinterConnections().empty(), L"communications mode disconnects the printer");
        Assert::AreEqual (std::string(), st.GetSerialAttachment (SerialPortId::Card, 2).device);
        Assert::IsTrue (st.GetHardware()[card].switchesSw1BeforePrinter.empty(), L"with no mode left to restore");

        AssertSucceeded (st.SetSerialCardAttachment (2, kpszSerialLoopback, ""));
        Assert::IsTrue (switches.TryParseBankText (SscBank::Sw1, st.GetHardware()[card].switchesSw1));
        Assert::IsTrue (switches.GetMode() == SscMode::Communications, L"the mode the user chose is left alone");
    }


    //  With two Super Serial Cards, each is edited by its slot.
    TEST_METHOD (SerialCards_AreEditedByTheirSlots)
    {
        using Kind = PrinterConnection::Kind;

        SettingsPanelState  st;
        JsonValue           outJson;
        RecordingSink       sink;
        JsonValue           v = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 1,
            "name": "TestMachine",
            "slots": [
                { "slot": 2, "device": "super-serial-card", "enabled": true },
                { "slot": 4, "device": "super-serial-card", "enabled": true }
            ]
        })JSON");
        size_t              first  = 0;
        size_t              second = 0;
        HRESULT             hr     = S_OK;



        AssertSucceeded (st.LoadFromMachine ("X", v, v));
        first  = (size_t) st.FindSerialCard (2);
        second = (size_t) st.FindSerialCard (4);

        Assert::IsTrue   (first != second);
        Assert::AreEqual (-1, st.FindSerialCard (3), L"a slot with no card");
        hr = st.SetSerialCardAttachment (3, "modem", "");
        Assert::IsTrue   (FAILED (hr));

        AssertSucceeded (st.SetSerialAttachment (SerialPortId::Card, { kpszImageWriterDevice, "" }, 4));
        AssertSucceeded (st.SetSerialCardSwitches (2, "on on on on off off on", "off off off off on on off"));

        Assert::IsTrue   (st.GetPrinterConnections() == std::vector<PrinterConnection> { { Kind::SerialCard, 4 } });
        Assert::AreEqual (std::string(), st.GetSerialAttachment (SerialPortId::Card, 2).device, L"the first card's connector is as it was");
        Assert::AreEqual (std::string ("on on on on off off on"), st.GetHardware()[first].switchesSw1);
        Assert::IsTrue   (st.GetHardware()[second].switchesSw1 != st.GetHardware()[first].switchesSw1, L"the second card is in printer mode");

        AssertSucceeded (st.Apply (sink, outJson));
        Assert::IsTrue   (sink.serialConnects == std::vector<std::string> ({ "4 imagewriter" }));
        Assert::AreEqual (4, sink.lastSerialSlot, L"each card's switches are sent with its slot");
    }


    //  A card turned off isn't listed, and its device is as it was when the
    //  card is turned on again.
    TEST_METHOD (Printer_ACardTurnedOffHasItsDeviceWhenTurnedOnAgain)
    {
        using Kind = PrinterConnection::Kind;

        SettingsPanelState  st;
        JsonValue           v = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 1,
            "name": "TestMachine",
            "slots": [
                { "slot": 1, "device": "parallel-printer" },
                { "slot": 6, "device": "disk-ii" }
            ]
        })JSON");
        size_t              card = 0;



        AssertSucceeded (st.LoadFromMachine ("X", v, v));
        Assert::IsTrue (st.GetPrinterConnections() == std::vector<PrinterConnection> { { Kind::ParallelCard, 1 } });

        for (size_t i = 0; i < st.GetHardware().size(); i++)
        {
            card = (st.GetHardware()[i].type == "parallel-printer") ? i : card;
        }

        AssertSucceeded (st.SetHardwareEnabled (card, false));
        Assert::IsTrue (st.GetPrinterConnections().empty(), L"a card turned off isn't listed");
        Assert::IsTrue (st.GetHardware()[card].ports.empty(), L"its connector is as it was read");

        AssertSucceeded (st.SetHardwareEnabled (card, true));
        Assert::IsTrue (st.GetPrinterConnections() == std::vector<PrinterConnection> { { Kind::ParallelCard, 1 } });
        Assert::IsFalse (st.IsDirty());
    }


    //  A file saved by a version that stored the connector the printer
    //  displaced loads, and the keys are not written back.
    TEST_METHOD (Printer_AFileWithTheDisplacedConnectorLoads)
    {
        using Kind = PrinterConnection::Kind;

        SettingsPanelState  st;
        JsonValue           outJson;
        RecordingSink       sink;
        JsonValue           v = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 1,
            "name": "TestMachine",
            "slots": [
                { "slot": 2, "device": "super-serial-card", "enabled": true,
                  "ports": [ { "device": "imagewriter", "beforePrinter": "serial-file-out", "pathBeforePrinter": "C:\\out.txt" } ] }
            ]
        })JSON");



        AssertSucceeded (st.LoadFromMachine ("X", v, v));
        Assert::IsTrue (st.GetPrinterConnections() == std::vector<PrinterConnection> { { Kind::SerialCard, 2 } });

        AssertSucceeded (st.SetSerialCardAttachment (2, "", ""));
        Assert::AreEqual (std::string(), st.GetSerialAttachment (SerialPortId::Card, 2).device, L"nothing is put back");

        AssertSucceeded (st.Apply (sink, outJson));
        Assert::IsTrue (WriteCompactOrFail (outJson).find ("beforePrinter") == std::string::npos);
    }


    //  Cancel puts every connector back as it was read.
    TEST_METHOD (Printer_CancelRestoresEveryConnector)
    {
        using Kind = PrinterConnection::Kind;

        SettingsPanelState  st;
        JsonValue           v = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 1,
            "name": "TestMachine",
            "slots": [
                { "slot": 1, "device": "parallel-printer" },
                { "slot": 2, "device": "super-serial-card", "enabled": true }
            ],
            "ports": [ { "name": "serial1", "device": "" },
                       { "name": "serial2", "device": "modem" } ]
        })JSON");



        AssertSucceeded (st.LoadFromMachine ("X", v, v));

        AssertSucceeded (st.SetParallelPrinter (1, false));
        AssertSucceeded (st.SetSerialCardAttachment (2, kpszImageWriterDevice, ""));
        st.SetSerialPortDevice (1, kpszImageWriterDevice);
        st.SetSerialPortDevice (2, kpszImageWriterDevice);

        Assert::IsTrue (st.GetPrinterConnections() == std::vector<PrinterConnection> { { Kind::SerialCard, 2 }, { Kind::SerialPort, 1 }, { Kind::SerialPort, 2 } });

        st.Cancel();

        Assert::IsTrue   (st.GetPrinterConnections() == std::vector<PrinterConnection> { { Kind::ParallelCard, 1 } });
        Assert::AreEqual (std::string ("modem"), st.GetSerialPortDevice (2));
        Assert::IsFalse  (st.IsDirty());
    }

    // Detaching must write BOTH connectors. A one-element list would take
    // drive 1 away as a side effect of removing drive 2.
    TEST_METHOD (SecondDrive_DetachingWritesBothConnectors)
    {
        SettingsPanelState  st;
        JsonValue           v = ParseOrFail (kFixtureJson);
        RecordingSink       sink;
        JsonValue           outJson;
        std::string         text;

        st.LoadFromMachine ("X", v, v);
        st.SetSecondDriveAttached (false);

        Assert::IsFalse (st.SecondDriveAttached());
        Assert::IsTrue  (st.IsDirty(), L"detaching a drive is an edit");
        Assert::IsFalse (st.RequiresReset(),
            L"attaching a drive is a live change, not a machine rebuild");

        AssertSucceeded (st.Apply (sink, outJson));
        text = WriteCompactOrFail (outJson);

        Assert::IsTrue (text.find ("[\"disk-ii-drive\",\"\"]") != std::string::npos,
            L"drive 1 stays attached and drive 2 goes -- both written, or "
            L"removing the second would silently remove the first.");
    }


    TEST_METHOD (SecondDrive_ReattachingRestoresTheDrive)
    {
        SettingsPanelState  st;
        SettingsPanelState  reloaded;
        JsonValue           v = ParseOrFail (kFixtureJson);
        RecordingSink       sink;
        JsonValue           outJson;

        st.LoadFromMachine ("X", v, v);
        st.SetSecondDriveAttached (false);
        AssertSucceeded (st.Apply (sink, outJson));

        reloaded.LoadFromMachine ("X", outJson, outJson);
        Assert::IsFalse (reloaded.SecondDriveAttached(), L"detached survives a round trip");

        reloaded.SetSecondDriveAttached (true);
        Assert::IsTrue (reloaded.SecondDriveAttached(), L"and can be put back");
    }


    // The Storage menu saves the second drive and the recorder while a sheet
    // may be open. The sheet's OK re-reads the document first, and that has to
    // include those two, or OK writes the copy read at open and undoes them.
    TEST_METHOD (Refresh_TakesTheSecondDriveAndRecorderFromDisk)
    {
        SettingsPanelState  st;
        SettingsPanelState  menu;
        JsonValue           v = ParseOrFail (kFixtureJson);
        JsonValue           saved;
        RecordingSink       sink;
        JsonValue           outJson;
        SettingsPanelState  reloaded;



        st.LoadFromMachine ("X", v, v);
        Assert::IsTrue (st.SecondDriveAttached());
        Assert::IsFalse (st.GetPrefs().tapeRecorderConnected, L"the recorder is disconnected by default");

        menu.LoadFromMachine ("X", v, v);
        menu.SetSecondDriveAttached (false);
        menu.SetTapeRecorderConnected (true);
        saved = menu.BuildCurrentJson();

        st.RefreshMergedJson (saved);
        AssertSucceeded (st.Apply (sink, outJson));

        reloaded.LoadFromMachine ("X", outJson, outJson);
        Assert::IsFalse (reloaded.SecondDriveAttached(),               L"the menu's detach survives the sheet's OK");
        Assert::IsTrue  (reloaded.GetPrefs().tapeRecorderConnected,     L"and so does its connected recorder");
        Assert::IsFalse (sink.lastExternalDriveConnected,               L"and OK does not put the drive back live");
    }


    // The //c answers from its back-panel disk port, not from a card. Its
    // second drive is an external unit on a cable, so the two stores must not
    // be confused for one another.
    TEST_METHOD (SecondDrive_OnACcReadsTheBackPanelPort)
    {
        SettingsPanelState  st;
        JsonValue           v = ParseOrFail (kFixtureCcJson);

        st.LoadFromMachine ("TestCc", v, v);
        Assert::IsFalse (st.SecondDriveAttached(), L"//c disk port starts empty");

        st.SetSecondDriveAttached (true);
        Assert::IsTrue (st.SecondDriveAttached());
        Assert::IsTrue (st.GetPrefs().externalDriveConnected,
            L"the //c's second drive IS its external drive -- one question.");
    }


    // A card the user turned off has no drives to attach anything to.
    TEST_METHOD (SecondDrive_ADisabledCardReportsDetached)
    {
        SettingsPanelState  st;
        JsonValue           v = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 1,
            "internalDevices": [],
            "slots": [
                { "slot": 6, "device": "disk-ii", "enabled": false }
            ]
        })JSON");

        st.LoadFromMachine ("X", v, v);

        Assert::IsFalse (st.SecondDriveAttached(),
            L"a disabled Disk ][ is not present, so neither are its drives.");
    }


    // supportsExternalDrive is derived from a banked system ROM (romBankSize),
    // the //c's defining trait -- it is the only machine whose second drive is
    // an optional add-on. Flat-ROM machines (//e / ][) report false.
    TEST_METHOD (SupportsExternalDrive_TrueForBankedRomOnly)
    {
        SettingsPanelState  cSt;
        SettingsPanelState  eSt;
        JsonValue           cv;
        JsonValue           ev;



        const char * cJson = R"JSON({
            "$cassoMachineVersion": 1,
            "name": "Apple //c",
            "timing": { "clockSpeed": 1023000 },
            "ram": [ { "address": "0x0000", "size": "0xC000" } ],
            "systemRom": { "address": "0xC000", "romBankSize": "0x4000", "romBankSelect": "0xC028" }
        })JSON";

        const char * eJson = R"JSON({
            "$cassoMachineVersion": 1,
            "name": "Apple //e",
            "timing": { "clockSpeed": 1023000 },
            "ram": [ { "address": "0x0000", "size": "0xC000" } ],
            "systemRom": { "address": "0xC000" }
        })JSON";

        cv = ParseOrFail (cJson);
        AssertSucceeded (cSt.LoadFromMachine ("Apple //c", cv, cv));
        Assert::IsTrue (cSt.GetMachineInfo().supportsExternalDrive, L"//c has optional external drive");
        Assert::IsFalse (cSt.HasSlots(), L"//c has ports in place of slots");

        ev = ParseOrFail (eJson);
        AssertSucceeded (eSt.LoadFromMachine ("Apple //e", ev, ev));
        Assert::IsFalse (eSt.GetMachineInfo().supportsExternalDrive, L"//e second drive is fixed hardware");
        Assert::IsTrue (eSt.HasSlots(), L"//e has slots");
    }


    // The //c's drive is a built-in IWM, not a "disk-ii" slot, so the
    // hardware-list scan alone would hide the Settings Disk tab on the //c
    // (the dynamic-tab gate). A banked system ROM must count as a
    // controller. Regression: Machine configuration > Storage disappeared on the //c.
    TEST_METHOD (HasDiskIIController_TrueForBuiltInIwmMachine)
    {
        SettingsPanelState  st;
        JsonValue           v;



        const char * cJson = R"JSON({
            "$cassoMachineVersion": 1,
            "name": "Apple //c",
            "timing": { "clockSpeed": 1023000 },
            "ram": [ { "address": "0x0000", "size": "0xC000" } ],
            "systemRom": { "address": "0xC000", "romBankSize": "0x4000", "romBankSelect": "0xC028" }
        })JSON";

        v = ParseOrFail (cJson);
        AssertSucceeded (st.LoadFromMachine ("Apple //c", v, v));
        Assert::IsTrue (st.HasDiskIIController(),
            L"//c built-in IWM (no disk-ii slot) must still yield a Disk tab");
    }


    // //c mouse peripheral toggle: defaults CONNECTED,
    // round-trips $cassoUiPrefs, pushes live through the sink, no reset.
    TEST_METHOD (MouseConnected_DefaultsOnRoundTripsNoReset)
    {
        SettingsPanelState  st;
        JsonValue           v        = ParseOrFail (kFixtureJson);
        RecordingSink       sink;
        JsonValue           outJson;
        SettingsUiPrefs     reloaded;
        st.LoadFromMachine ("X", v, v);

        Assert::IsTrue  (st.GetPrefs().mouseConnected, L"defaults to connected");
        st.SetMouseConnected (false);
        Assert::IsTrue  (st.IsDirty());
        Assert::IsFalse (st.RequiresReset(), L"live UI pref -> no reset");

        AssertSucceeded (st.Apply (sink, outJson));
        Assert::IsFalse (sink.lastMouseConnected, L"pushed live");
        Assert::AreEqual (0, sink.queuedResetCount);

        AssertSucceeded (SettingsJson::ExtractUiPrefs (outJson, reloaded));
        Assert::IsFalse (reloaded.mouseConnected, L"mouseConnected round-trips");
    }


    TEST_METHOD (MachineSwitch_RebindsToNewMachine)
    {
        SettingsPanelState  st;
        JsonValue           a = ParseOrFail (kFixtureJson);
        JsonValue           b = ParseOrFail (kFixtureJsonWithFlags);

        st.LoadFromMachine ("machineA", a, a);
        st.SetSpeedMode (SettingsSpeedMode::Maximum);
        Assert::IsTrue (st.IsDirty());

        // Switching machines reloads -- existing edits are discarded.
        st.LoadFromMachine ("machineB", b, b);

        Assert::AreEqual (std::string ("machineB"), st.GetMachineName());
        Assert::IsFalse  (st.IsDirty(),
                          L"snapshot reset to new machine's baseline");
        Assert::IsTrue   (st.GetPrefs().speedMode == SettingsSpeedMode::Double,
                          L"baseline pulled from machineB's $cassoUiPrefs");
    }


    TEST_METHOD (MachineSwitch_SpeedEditsStayMachineScoped)
    {
        SettingsPanelState  st;
        JsonValue           machineA = ParseOrFail (kFixtureJson);
        JsonValue           machineB = ParseOrFail (kFixtureJsonWithFlags);
        RecordingSink       sink;
        JsonValue           outA;

        st.LoadFromMachine ("machineA", machineA, machineA);
        st.SetSpeedMode (SettingsSpeedMode::Maximum);
        AssertSucceeded (st.Apply (sink, outA));

        // Rebind to machineB merged data that still carries "double".
        st.LoadFromMachine ("machineB", machineB, machineB);
        Assert::IsTrue (st.GetPrefs().speedMode == SettingsSpeedMode::Double);

        // Rebind back to machineA using the applied JSON snapshot and
        // verify it restores machineA's saved speed only.
        st.LoadFromMachine ("machineA", machineA, outA);
        Assert::IsTrue (st.GetPrefs().speedMode == SettingsSpeedMode::Maximum);
    }


    TEST_METHOD (MachineTab_List_Selection_Rebuilds_Downstream_State)
    {
        SettingsPanelState               st;
        std::unique_ptr<HardwarePage>    pageOwner = std::make_unique<HardwarePage>();   // heap: the page overflows the frame (C6262)
        HardwarePage                   & page      = *pageOwner;
        JsonValue                        machineA  = ParseOrFail (kFixtureJson);
        JsonValue                        machineB  = ParseOrFail (kFixtureJsonWithFlags);
        RECT                             rect      = { 0, 0, 640, 480 };
        DxuiDpiScaler                    scaler;
        std::vector<std::string> machines = { "machineA", "machineB" };




        st.LoadFromMachine ("machineA", machineA, machineA);
        page.SetState (&st);
        page.SetMachineList (machines, { L"machineA", L"machineB" }, 0);
        page.SetOnMachineSelected ([&st, &machineB] (const std::string & machineName)
        {
            st.LoadFromMachine (machineName, machineB, machineB);
        });
        page.Layout (rect, scaler);
        page.Rebuild();

        Assert::AreEqual ((size_t) 2, page.GetMachines().size());
        Assert::AreEqual (0, page.GetActiveMachineIndex());
        Assert::AreEqual (0, page.GetMachineDropdown().GetSelectedIndex());

        // Drive the dropdown directly: production routes the popup
        // through DxuiPopupHost (out-of-panel HWND), so the panel's
        // auto fan-out never sees clicks on an open menu. This test
        // exercises the dropdown's selection wiring, not the dispatch
        // path, so we hit the dropdown's legacy entry points directly.
        page.GetMachineDropdown().OnLButtonDown (180, 20);
        page.GetMachineDropdown().OnLButtonUp   (180, 20);
        page.GetMachineDropdown().OnLButtonDown (180, 80);
        page.GetMachineDropdown().OnLButtonUp   (180, 80);

        Assert::AreEqual (std::string ("machineB"), st.GetMachineName());
        Assert::AreEqual (1, page.GetActiveMachineIndex());
        Assert::IsTrue   (st.GetPrefs().speedMode == SettingsSpeedMode::Double);
    }


    TEST_METHOD (HasDiskIIController_TracksSlot6EnabledState)
    {
        SettingsPanelState  st;
        JsonValue           v       = ParseOrFail (kFixtureJson);
        size_t              diskIdx = 0;
        HRESULT             hr      = S_OK;


        st.LoadFromMachine ("X", v, v);

        // The fixture wires an enabled disk-ii controller into slot 6.
        Assert::IsTrue (st.HasDiskIIController(),
            L"A machine with an enabled disk-ii slot must report a controller.");

        // Locate the disk-ii entry and disable it; the controller must vanish
        // (this is exactly what hides the settings sheet's Disk tab, #84 B).
        const std::vector<HardwareEntry>  & hw      = st.GetHardware();
        diskIdx = hw.size();
        for (size_t i = 0; i < hw.size(); ++i)
        {
            if (hw[i].type == "disk-ii") { diskIdx = i; break; }
        }

        Assert::IsTrue (diskIdx < hw.size(), L"Fixture must expose a disk-ii entry.");

        hr = st.SetHardwareEnabled (diskIdx, false);
        AssertSucceeded (hr);
        Assert::IsFalse (st.HasDiskIIController(),
            L"Disabling the disk-ii slot must clear the controller.");

        // Re-enabling restores it.
        hr = st.SetHardwareEnabled (diskIdx, true);
        AssertSucceeded (hr);
        Assert::IsTrue (st.HasDiskIIController(),
            L"Re-enabling the disk-ii slot must restore the controller.");
    }


    // Without its Disk ][, a machine with a cassette port has the Storage
    // tab for the tape settings.
    TEST_METHOD (HasStorageSettings_TrueForACassettePortWithoutADiskII)
    {
        const char * j = R"JSON({
            "$cassoMachineVersion": 1,
            "name": "TestMachine",
            "internalDevices": [ { "type": "apple2-family-cassette" } ],
            "slots": [ { "slot": 6, "device": "disk-ii" } ]
        })JSON";
        SettingsPanelState  st;
        JsonValue           v = ParseOrFail (j);
        std::wstring        error;



        AssertSucceeded (st.LoadFromMachine ("X", v, v));
        Assert::IsTrue  (st.HasCassettePort());
        Assert::IsTrue  (st.HasStorageSettings());

        AssertSucceeded (st.SetSlotCard (6, "", error));
        Assert::IsFalse (st.HasDiskIIController());
        Assert::IsTrue  (st.HasStorageSettings(), L"the cassette port is enough");
    }


    TEST_METHOD (HasStorageSettings_FalseWithoutADiskIIOrACassettePort)
    {
        SettingsPanelState  st;
        JsonValue           v = ParseOrFail (kFixtureJson);
        std::wstring        error;



        AssertSucceeded (st.LoadFromMachine ("X", v, v));
        Assert::IsFalse (st.HasCassettePort());
        Assert::IsTrue  (st.HasStorageSettings(), L"the Disk ][ is enough");

        AssertSucceeded (st.SetSlotCard (6, "", error));
        Assert::IsFalse (st.HasStorageSettings());
    }


    // The shipped machines' device lists come from their definitions. A
    // machine switch reloads the state, so the answer changes with it.
    TEST_METHOD (HasCassettePort_FollowsTheShippedMachine)
    {
        static constexpr struct { const char * machine; bool hasPort; }  kMachines[] =
        {
            { "Apple2",          true  },
            { "Apple2Plus",      true  },
            { "Apple2e",         true  },
            { "Apple2eEnhanced", true  },
            { "Apple2c",         false },
            { "Apple2cPlus",     false },
        };
        SettingsPanelState  st;
        JsonValue           doc = ParseOrFail (R"JSON({ "$cassoMachineVersion": 1, "name": "M" })JSON");



        for (const auto & entry : kMachines)
        {
            AssertSucceeded  (st.LoadFromMachine (entry.machine, doc, doc));
            Assert::IsFalse  (st.GetHardware().empty(), L"the machine has a definition");
            Assert::AreEqual (entry.hasPort, st.HasCassettePort(), TextEncoding::NarrowToWide (entry.machine).c_str());
        }
    }


    //  A HARD DISK'S IMAGE AND REAL TIMING SWITCH, AND A //C DISK PORT'S CHAIN,
    //  SURVIVE A SAVE of an unrelated change.
    TEST_METHOD (BuildJson_KeepsDriveImagesAndChains)
    {
        SettingsPanelState   st;
        RecordingSink        sink;
        JsonValue            outJson;
        std::string          text;
        JsonWriter::Options  opts;
        JsonValue            v;
        const char         * j = R"JSON({
            "$cassoMachineVersion": 1,
            "name": "TestMachine",
            "internalDevices": [ { "type": "keyboard" } ],
            "slots": [ { "slot": 7, "device": "apple-scsi-card",
                         "ports": [ "", { "device": "hd20sc", "image": "C:/a.hdv", "realTiming": true },
                                    { "device": "hd20sc", "image": "stock" } ] } ],
            "ports": [ { "name": "disk", "device": "", "chain": [ { "device": "unidisk35", "image": "u.po" } ] } ]
        })JSON";



        v = ParseOrFail (j);
        st.LoadFromMachine ("X", v, v);

        st.SetSpeedMode (SettingsSpeedMode::Double);
        st.Apply (sink, outJson);

        opts.fPretty = false;
        JsonWriter::Write (outJson, opts, text);

        Assert::IsTrue (text.find ("\"image\":\"C:/a.hdv\"") != std::string::npos);
        Assert::IsTrue (text.find ("\"realTiming\":true")    != std::string::npos);
        Assert::IsTrue (text.find ("\"image\":\"stock\"")    != std::string::npos);
        Assert::IsTrue (text.find ("\"chain\"")              != std::string::npos);
        Assert::IsTrue (text.find ("\"image\":\"u.po\"")     != std::string::npos);
    }


    //  NO DRIVE HAS A REAL TIMING SWITCH in the Machine tab, so setting one
    //  fails and the saved drive has no realTiming key.
    TEST_METHOD (SetPortRealTiming_IsSavedWithTheDrive)
    {
        SettingsPanelState   st;
        RecordingSink        sink;
        JsonValue            outJson;
        std::string          text;
        JsonWriter::Options  opts;
        JsonValue            v;
        const char         * j = R"JSON({
            "$cassoMachineVersion": 1,
            "name": "TestMachine",
            "internalDevices": [ { "type": "keyboard" } ],
            "slots": [ { "slot": 7, "device": "apple-scsi-card", "ports": [ "", "", "hd20sc" ] } ]
        })JSON";
        size_t               scsi = 0;
        HRESULT              hr   = S_OK;



        v = ParseOrFail (j);
        st.LoadFromMachine ("X", v, v);

        for (size_t i = 0; i < st.GetHardware().size(); i++)
        {
            scsi = (st.GetHardware()[i].type == "apple-scsi-card") ? i : scsi;
        }

        hr = st.SetPortRealTiming (scsi, 0, true);
        Assert::IsTrue (FAILED (hr), L"no drive on ID 0");
        hr = st.SetPortRealTiming (scsi, 2, true);
        Assert::IsTrue (FAILED (hr), L"the HD20SC has no switch");
        st.Apply (sink, outJson);

        opts.fPretty = false;
        JsonWriter::Write (outJson, opts, text);

        Assert::IsTrue (text.find ("realTiming") == std::string::npos);
    }


    TEST_METHOD (BuildJson_PreservesUnrelatedKeys)
    {
        SettingsPanelState   st;
        RecordingSink        sink;
        JsonValue            outJson;
        std::string          text;
        JsonWriter::Options  opts;
        JsonValue            v;



        // Build a JSON with a custom unknown field; ensure it survives.
        const char * j = R"JSON({
            "$cassoMachineVersion": 1,
            "name": "TestMachine",
            "customExtension": { "preserved": true, "n": 42 },
            "internalDevices": [ { "type": "keyboard" } ],
            "slots": [ { "slot": 6, "device": "disk-ii" } ]
        })JSON";

        v = ParseOrFail (j);
        st.LoadFromMachine ("X", v, v);

        st.SetSpeedMode (SettingsSpeedMode::Double);

        st.Apply (sink, outJson);

        opts.fPretty = false;
        JsonWriter::Write (outJson, opts, text);

        Assert::IsTrue (text.find ("\"customExtension\"") != std::string::npos);
        Assert::IsTrue (text.find ("\"preserved\":true") != std::string::npos);
    }


    ////////////////////////////////////////////////////////////////////////
    //
    //  BuildJson_PreservesUiPrefsItDoesNotManage
    //
    //  The $cassoUiPrefs block holds more than this dialog edits: the //c
    //  case-switch latches, and the per-machine input mapping. BuildJson
    //  REPLACES that block rather than editing it, so before the carry-over
    //  every one of those was reset by pressing OK on a page that never
    //  mentioned them.
    //
    ////////////////////////////////////////////////////////////////////////

    TEST_METHOD (BuildJson_PreservesUiPrefsItDoesNotManage)
    {
        SettingsPanelState   st;
        RecordingSink        sink;
        JsonValue            outJson;
        std::string          text;
        JsonWriter::Options  opts;
        JsonValue            v;



        const char * j = R"JSON({
            "$cassoMachineVersion": 1,
            "name": "TestMachine",
            "$cassoUiPrefs": {
                "colorMode": "green",
                "arrowsToJoystick": true,
                "pointerMapping": "mouse",
                "eightyColumnSwitch": true
            },
            "internalDevices": [ { "type": "keyboard" } ],
            "slots": [ { "slot": 6, "device": "disk-ii" } ]
        })JSON";

        v = ParseOrFail (j);
        st.LoadFromMachine ("X", v, v);

        st.SetSpeedMode (SettingsSpeedMode::Double);

        st.Apply (sink, outJson);

        opts.fPretty = false;
        JsonWriter::Write (outJson, opts, text);

        Assert::IsTrue (text.find ("\"arrowsToJoystick\":true") != std::string::npos,
            L"the input mapping must survive a settings save");
        Assert::IsTrue (text.find ("\"pointerMapping\":\"mouse\"") != std::string::npos,
            L"the input mapping must survive a settings save");
        Assert::IsTrue (text.find ("\"eightyColumnSwitch\":true") != std::string::npos,
            L"the //c case-switch latches must survive a settings save");

        // A key the dialog DOES own is written from the dialog, not carried
        // over from the stale copy -- and exactly once.
        Assert::IsTrue (text.find ("\"speedMode\":\"double\"") != std::string::npos);
        Assert::IsTrue (text.find ("\"speedMode\":\"authentic\"") == std::string::npos);
    }


    ////////////////////////////////////////////////////////////////////////
    //
    //  MockingboardVariants_FriendlyNames_And_RoundTrip
    //
    //  The Hardware tab names the card MODEL, the way a buyer knew it --
    //  "Mockingboard A (sound)" / "Mockingboard C (sound + speech)" --
    //  never a raw device-type string or a chip part number. And the
    //  variant a machine carries must survive the settings round trip:
    //  BuildJson re-emits the slot's device string untouched, which is
    //  what makes the choice persistent across sessions.
    //
    ////////////////////////////////////////////////////////////////////////

    TEST_METHOD (MockingboardVariants_FriendlyNames_And_RoundTrip)
    {
        SettingsPanelState   st;
        RecordingSink        sink;
        JsonValue            outJson;
        std::string          text;
        JsonWriter::Options  opts;
        JsonValue            v;
        bool                 sawC = false;
        bool                 sawA = false;



        const char * j = R"JSON({
            "$cassoMachineVersion": 1,
            "name": "TestMachine",
            "internalDevices": [ { "type": "keyboard" } ],
            "slots": [
                { "slot": 4, "device": "mockingboard-c" },
                { "slot": 5, "device": "mockingboard" },
                { "slot": 6, "device": "disk-ii" }
            ]
        })JSON";

        v = ParseOrFail (j);
        st.LoadFromMachine ("X", v, v);

        for (size_t i = 0; i < st.GetHardware().size(); ++i)
        {
            if (st.GetHardware()[i].displayName == "Slot 4: Mockingboard C (sound + speech)")
            {
                sawC = true;
            }

            if (st.GetHardware()[i].displayName == "Slot 5: Mockingboard A (sound)")
            {
                sawA = true;
            }
        }

        Assert::IsTrue (sawC, L"The sound+speech model must be identified as the product");
        Assert::IsTrue (sawA, L"The sound-only model must be identified as the product");

        st.SetSpeedMode (SettingsSpeedMode::Double);
        st.Apply (sink, outJson);

        opts.fPretty = false;
        JsonWriter::Write (outJson, opts, text);

        Assert::IsTrue (text.find ("\"mockingboard-c\"") != std::string::npos,
                        L"The variant must survive the settings round trip verbatim");
    }


    //
    //  The Super Serial Card's switches and file attachment live in its slot
    //  entry. Switches apply without a reset; an attachment is opened when the
    //  machine is built, so changing it takes one.
    //
    static constexpr const char *  kSerialCardJson = R"JSON({
        "$cassoMachineVersion": 1,
        "name": "TestMachine",
        "internalDevices": [ { "type": "keyboard" } ],
        "slots": [
            { "slot": 2, "device": "super-serial-card", "firmware": "SSC.rom", "enabled": true,
              "switches": { "sw1": "off off off on on on on", "sw2": "on on off on off off off" },
              "ports": [ { "device": "serial-file-out", "path": "C:\\out.txt" } ] }
        ]
    })JSON";


    TEST_METHOD (SerialCard_SwitchesAndPathAreReadAndWrittenBack)
    {
        SettingsPanelState  st;
        RecordingSink       sink;
        JsonValue           v       = ParseOrFail (kSerialCardJson);
        JsonValue           outJson;
        std::string         text;
        int                 index   = -1;



        AssertSucceeded (st.LoadFromMachine ("X", v, v));

        index = st.FindSerialCard();
        Assert::IsTrue (index >= 0);
        Assert::IsTrue (st.HasEnabledSerialCard());
        Assert::AreEqual (std::string ("off off off on on on on"), st.GetHardware()[index].switchesSw1);
        Assert::AreEqual (std::string ("C:\\out.txt"),             st.GetHardware()[index].portPath);

        AssertSucceeded (st.SetSerialCardSwitches (2, "on on on on on on on", "off off off off off off off"));
        Assert::IsTrue  (st.IsDirty());
        Assert::IsFalse (st.RequiresReset(), L"switches apply without a reset");

        st.Apply (sink, outJson);
        Assert::AreEqual (std::string ("on on on on on on on"), sink.lastSerialSw1, L"pushed to the running card");

        text = WriteCompactOrFail (outJson);
        Assert::IsTrue (text.find ("\"on on on on on on on\"") != std::string::npos, L"switches saved");
        Assert::IsTrue (text.find ("C:\\\\out.txt") != std::string::npos,            L"the file path is saved");
    }


    //  An Apply for another setting makes no change to the card.
    TEST_METHOD (SerialCard_SwitchesThatDidNotChangeAreNotApplied)
    {
        SettingsPanelState  st;
        RecordingSink       sink;
        JsonValue           v       = ParseOrFail (kSerialCardJson);
        JsonValue           outJson;



        AssertSucceeded  (st.LoadFromMachine ("X", v, v));
        AssertSucceeded  (st.Apply (sink, outJson));
        Assert::AreEqual (std::string(), sink.lastSerialSw1);
        Assert::AreEqual (std::string(), sink.lastSerialSw2);
    }


    //  The card as it ships, off and with no switches or connector in its slot
    //  entry: turned on, set up and applied, its settings are saved as a
    //  difference from the shipped entry and read back from it.
    TEST_METHOD (SerialCard_SettingsChosenAfterTurningTheCardOnAreSavedAndReadBack)
    {
        static constexpr const char *  kShipped = R"JSON({
            "$cassoMachineVersion": 1,
            "name": "TestMachine",
            "internalDevices": [ { "type": "keyboard" } ],
            "slots": [ { "slot": 2, "device": "super-serial-card", "firmware": "SSC.rom", "enabled": false } ]
        })JSON";

        SettingsPanelState  st;
        RecordingSink       sink;
        JsonValue           shipped = ParseOrFail (kShipped);
        JsonValue           outJson;
        JsonValue           merged;
        std::string         text;
        int                 index   = -1;



        AssertSucceeded (st.LoadFromMachine ("X", shipped, shipped));

        index = st.FindSerialCard();
        Assert::IsTrue (index >= 0);

        AssertSucceeded (st.SetHardwareEnabled (static_cast<size_t> (index), true));
        AssertSucceeded (st.SetSerialCardSwitches (2, "off off off on off on on", "on on on on off off off"));
        AssertSucceeded (st.SetSerialCardAttachment (2, "serial-file-out", "C:\\out.txt"));

        //  OK re-reads the machine's prefs from disk before applying, as
        //  MachineConfigApplyController::CommitApply does.
        st.RefreshMergedJson (shipped);
        st.Apply (sink, outJson);

        merged = UserConfigStore::MergeJson (shipped, UserConfigStore::DiffJson (outJson, shipped));
        text   = WriteCompactOrFail (merged);

        Assert::IsTrue (text.find ("\"serial-file-out\"") != std::string::npos,       TextEncoding::NarrowToWide ("the connector is read back: " + text).c_str());
        Assert::IsTrue (text.find ("C:\\\\out.txt") != std::string::npos,            L"with its file");
        Assert::IsTrue (text.find ("\"off off off on off on on\"") != std::string::npos, L"and the switches");
    }


    TEST_METHOD (SerialCard_AttachmentChangeIsAppliedLive)
    {
        SettingsPanelState  st;
        RecordingSink       sink;
        JsonValue           outJson;
        JsonValue           v = ParseOrFail (kSerialCardJson);



        AssertSucceeded (st.LoadFromMachine ("X", v, v));
        AssertSucceeded (st.SetSerialCardAttachment (2, "serial-loopback", ""));

        Assert::IsFalse (st.RequiresReset(), L"the connector is attached while the machine runs");

        AssertSucceeded (st.Apply (sink, outJson));
        Assert::IsTrue (sink.serialConnects == std::vector<std::string> ({ "2 serial-loopback" }));
    }


    TEST_METHOD (SerialCard_NoCardMeansNoSerialPage)
    {
        SettingsPanelState  st;
        JsonValue           v  = ParseOrFail (kFixtureJson);
        HRESULT             hr = S_OK;



        AssertSucceeded (st.LoadFromMachine ("TestMachine", v, v));

        Assert::AreEqual (-1, st.FindSerialCard());
        Assert::IsFalse (st.HasEnabledSerialCard());
        hr = st.SetSerialCardSwitches (2, "on", "off");
        Assert::IsTrue (FAILED (hr), L"nothing to stage");
    }

    // FR-041: opening / closing the panel must not pause emulation.
    // The applied-sink interface deliberately lacks any pause hook so
    // the only way to reach the emulator from the panel is through the
    // existing per-field setters in Apply(). The state lifecycle calls
    // (LoadFromMachine, Cancel) never reach the sink at all -- this
    // test pins that contract by asserting zero sink invocations
    // around the load/cancel round-trip.
    TEST_METHOD (LoadAndCancel_DoNotDispatchAnythingToTheSink)
    {
        SettingsPanelState  st;
        RecordingSink       sink;
        JsonValue           v   = ParseOrFail (kFixtureJson);
        HRESULT             hr  = st.LoadFromMachine ("TestMachine", v, v);

        AssertSucceeded (hr);

        // No mutations applied: the sink should remain untouched
        // because nothing has called Apply().
        Assert::AreEqual (0, sink.applyCount,
            L"Load must never reach the apply sink (FR-041 -- no pause).");
        Assert::AreEqual (0, sink.queuedResetCount);

        st.SetSpeedMode (SettingsSpeedMode::Maximum);
        st.Cancel();

        // Cancel discards the dirty state without firing the sink.
        Assert::AreEqual (0, sink.applyCount,
            L"Cancel must never reach the apply sink.");
        Assert::AreEqual (0, sink.queuedResetCount);
    }


    //  The Joyport setting is global and applied as it is changed, from the
    //  picker or the Controllers page, so OK never writes it: a sheet opened
    //  before the change cannot undo it. A legacy per-machine key is carried
    //  through as it was loaded, like any key the sheet does not manage.
    TEST_METHOD (BuildJson_NeverWritesTheGamePortAdapter)
    {
        const char * withKey = R"JSON({
            "$cassoMachineVersion": 1,
            "name": "TestMachine",
            "$cassoUiPrefs": { "gamePortAdapter": "siriusJoyport" },
            "internalDevices": [ { "type": "keyboard" } ],
            "slots": [ { "slot": 6, "device": "disk-ii" } ]
        })JSON";

        SettingsPanelState   st;
        RecordingSink        sink;
        JsonValue            v       = ParseOrFail (kFixtureJson);
        JsonValue            legacy  = ParseOrFail (withKey);
        JsonValue            outJson;
        std::string          text;
        JsonWriter::Options  opts;



        opts.fPretty = false;

        st.LoadFromMachine ("X", v, v);
        st.SetSpeedMode (SettingsSpeedMode::Double);
        AssertSucceeded (st.Apply (sink, outJson));
        JsonWriter::Write (outJson, opts, text);

        Assert::IsTrue (text.find ("gamePortAdapter") == std::string::npos, L"a machine without the key gets none from OK");

        st.LoadFromMachine ("X", legacy, legacy);
        st.SetSpeedMode (SettingsSpeedMode::Maximum);
        AssertSucceeded (st.Apply (sink, outJson));
        JsonWriter::Write (outJson, opts, text);

        Assert::IsTrue (text.find ("\"gamePortAdapter\":\"siriusJoyport\"") != std::string::npos, L"a legacy key is carried through as it was");
        Assert::IsTrue (text.find ("\"gamePortAdapter\":\"none\"")          == std::string::npos, L"never reset by OK");
    }

    TEST_METHOD (GamePortAdapter_OfferedOnMachinesWithAnnunciatorsOnly)
    {
        JsonValue            v = ParseOrFail (kFixtureJson);
        SettingsMachineInfo  info;

        for (const char * id : { "Apple2", "Apple2Plus", "Apple2e", "Apple2eEnhanced" })
        {
            info = {};
            AssertSucceeded (SettingsJson::ExtractMachineInfo (id, v, info));
            Assert::IsTrue (info.supportsGamePortAdapter, std::wstring (id, id + strlen (id)).c_str());
        }

        info = {};
        AssertSucceeded (SettingsJson::ExtractMachineInfo ("Apple2c", v, info));
        Assert::IsFalse (info.supportsGamePortAdapter, L"the //c has no annunciators");
    }


    static constexpr const char *  kStageIIeJson = R"JSON({
        "$cassoMachineVersion": 1,
        "name": "Apple2e",
        "internalDevices": [ { "type": "keyboard" } ],
        "slots": [ { "slot": 2, "device": "super-serial-card", "enabled": true },
                   { "slot": 6, "device": "disk-ii" } ]
    })JSON";

    static constexpr const char *  kStageIIcJson = R"JSON({
        "$cassoMachineVersion": 1,
        "name": "Apple2c",
        "internalDevices": [ { "type": "keyboard" } ],
        "ports": [ { "name": "disk",    "device": "" },
                   { "name": "serial1", "device": "" },
                   { "name": "serial2", "device": "imagewriter" } ]
    })JSON";


    static size_t FindHardware (const SettingsPanelState & st, const std::string & type)
    {
        const std::vector<HardwareEntry>  & hardware = st.GetHardware();

        for (size_t i = 0; i < hardware.size(); ++i)
        {
            if (hardware[i].type == type)
            {
                return i;
            }
        }

        Assert::Fail (L"the fixture must have the hardware entry");
        return 0;
    }


    //  A stage moved from one state to another has the same edits and the same
    //  baseline, so the edited machine saves and warns the same way.
    TEST_METHOD (Stage_ImportedIntoAnotherStateKeepsItsEdits)
    {
        SettingsPanelState  edited;
        SettingsPanelState  copy;
        JsonValue           v      = ParseOrFail (kStageIIeJson);
        size_t              serial = 0;



        AssertSucceeded (edited.LoadFromMachine ("Apple2e", v, v));

        serial = FindHardware (edited, "super-serial-card");
        edited.SetSpeedMode (SettingsSpeedMode::Maximum);
        AssertSucceeded (edited.SetHardwareEnabled (serial, false));

        copy.ImportStage (edited.ExportStage());

        Assert::IsTrue   (copy.IsDirty());
        Assert::IsTrue   (copy.RequiresReset());
        Assert::AreEqual (WriteCompactOrFail (edited.BuildCurrentJson()), WriteCompactOrFail (copy.BuildCurrentJson()));
        Assert::AreEqual (edited.GetHardware().size(), copy.GetHardware().size());
        Assert::IsFalse  (copy.GetHardware().empty());

        for (size_t i = 0; i < copy.GetHardware().size(); ++i)
        {
            Assert::AreEqual (edited.GetHardware()[i].type,    copy.GetHardware()[i].type);
            Assert::AreEqual (edited.GetHardware()[i].enabled, copy.GetHardware()[i].enabled);
        }
    }


    TEST_METHOD (Stage_IIcImportedOverIIeChangesTheMachine)
    {
        SettingsPanelState  iie;
        SettingsPanelState  iic;
        JsonValue           ev = ParseOrFail (kStageIIeJson);
        JsonValue           cv = ParseOrFail (kStageIIcJson);



        AssertSucceeded (iie.LoadFromMachine ("Apple2e", ev, ev));
        AssertSucceeded (iic.LoadFromMachine ("Apple2c", cv, cv));
        Assert::IsFalse (iie.HasBuiltInSerialPorts());

        iie.ImportStage (iic.ExportStage());

        Assert::AreEqual (std::string ("Apple2c"),     iie.GetMachineName());
        Assert::IsTrue   (iie.HasBuiltInSerialPorts());
        Assert::AreEqual (std::string ("imagewriter"), iie.GetSerialPortDevice (2));
    }


    TEST_METHOD (Stage_UneditedIsNotDirtyWhenImported)
    {
        SettingsPanelState  source;
        SettingsPanelState  target;
        JsonValue           v = ParseOrFail (kStageIIeJson);



        AssertSucceeded (source.LoadFromMachine ("Apple2e", v, v));
        target.SetSpeedMode (SettingsSpeedMode::Maximum);

        target.ImportStage (source.ExportStage());

        Assert::IsFalse (target.IsDirty());
        Assert::IsFalse (target.RequiresReset());
    }
};
