#include "Pch.h"

#include "Core/JsonParser.h"
#include "Machines/Apple2/Apple2c/ZRam.h"
#include "Ui/Settings/HardwarePage.h"
#include "Ui/Settings/SettingsPanelState.h"

// The settings state and the page are large on the stack. Suppress C6262 for this file only.
#pragma warning (disable: 6262)

#include "Core/JsonParser.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  HardwarePageTests
//
//  Tests the per-row rendering rules HardwarePage applies when it
//  turns the SettingsPanelState hardware list into the DxuiTreeView's
//  DxuiTreeNode tree. The actual paint pass is not exercised (no GPU);
//  we verify the mapping produces the right nodes so the renderer
//  can blindly walk them.
//
////////////////////////////////////////////////////////////////////////////////



TEST_CLASS (HardwarePageTests)
{
public:

    HardwareEntry MakeEntry (HardwareEntryKind kind,
                             const std::string & name,
                             CapabilityFlag      flag,
                             bool                enabled,
                             const std::string & lockReason = "")
    {
        HardwareEntry  e;
        e.kind        = kind;
        e.displayName = name;
        e.capability  = flag;
        e.enabled     = enabled;
        e.lockReason  = lockReason;
        return e;
    }

    static bool IsReachedByTab (HardwarePage & page, const IDxuiControl & control)
    {
        DxuiFocusManager  focus;
        bool              isFound = false;



        focus.Attach (&page);

        for (int i = 0; i < 20 && !isFound; i++)
        {
            focus.HandleKey (DxuiFocusKey::Tab);
            isFound = focus.GetFocusedControl() == &control;
        }

        return isFound;
    }

    //  Opens a list and moves to an item with the arrow keys.
    static void ChooseByKey (DxuiComboBox & list, const std::wstring & label)
    {
        const std::vector<std::wstring>  & items = list.GetItems();
        int                                index = (int) (std::find (items.begin(), items.end(), label) - items.begin());
        int                                moves = index - list.GetSelectedIndex();



        Assert::IsTrue (index < (int) items.size(), label.c_str());

        list.SetFocused (true);
        list.HandleKey  (VK_RETURN);

        for (int i = 0; i < std::abs (moves); i++)
        {
            list.HandleKey (moves > 0 ? VK_DOWN : VK_UP);
        }

        list.HandleKey (VK_RETURN);
    }

    //  A SCSI CARD'S DRIVES ARE ROWS UNDER ITS SLOT, each with its image,
    //  after the card's Casso firmware switch. No hard disk has a real timing
    //  row.
    TEST_METHOD (MakeSpeedChoices_MultiplesOfTheCpuClock)
    {
        std::vector<std::wstring>  fast  = HardwarePage::MakeSpeedChoices (4'000'000);
        std::vector<std::wstring>  plain = HardwarePage::MakeSpeedChoices (1'020'484);



        Assert::AreEqual ((size_t) 3, fast.size());
        Assert::AreEqual (std::wstring (L"4 MHz"), fast[0]);
        Assert::AreEqual (std::wstring (L"8 MHz"), fast[1]);
        Assert::AreEqual (std::wstring (L"1 MHz"), plain[0]);
        Assert::AreEqual (std::wstring (L"2 MHz"), plain[1]);
    }


    TEST_METHOD (MakeSpeedChoices_Apple3_StartAt2Mhz)
    {
        std::vector<std::wstring>  choices = HardwarePage::MakeSpeedChoices (2'040'968);



        Assert::AreEqual (std::wstring (L"2 MHz"), choices[0]);
        Assert::AreEqual (std::wstring (L"4 MHz"), choices[1]);
    }


    TEST_METHOD (BuildNodes_BlockCardDrivesAndRealTiming)
    {
        std::vector<HardwareEntry>  entries;
        std::vector<DxuiTreeNode>   nodes;
        HardwareEntry               scsi = MakeEntry (HardwareEntryKind::Slot, "Slot 7: Apple II SCSI Card", CapabilityFlag::Optional, true);



        scsi.slot           = 7;
        scsi.type           = "apple-scsi-card";
        scsi.ports          = { "", "hd20sc", "", "", "", "", "hd20sc" };
        scsi.portImages     = { "", "C:\\disks\\Total Replay.hdv", "", "", "", "", "stock" };
        scsi.portRealTiming = { false, true, false, false, false, false, false };
        scsi.cassoFirmware  = true;
        entries.push_back (scsi);

        nodes = HardwarePage::BuildNodes (entries);

        Assert::AreEqual<size_t> (3u, nodes[0].children[0].children.size(), L"the firmware switch and one row per drive");
        Assert::AreEqual (std::wstring (L"Casso's fast firmware, slot 7"), nodes[0].children[0].children[0].label);
        Assert::IsTrue   (nodes[0].children[0].children[0].checked);
        Assert::AreEqual (std::wstring (L"SCSI ID 1: Apple Hard Disk 20SC (Total Replay.hdv)"), nodes[0].children[0].children[1].label);
        Assert::AreEqual (std::wstring (L"SCSI ID 6: Apple Hard Disk 20SC (Stock hard disk.hdv)"), nodes[0].children[0].children[2].label);
        Assert::IsTrue   (nodes[0].children[0].children[1].children.empty(), L"no real timing row for ID 1");
        Assert::IsTrue   (nodes[0].children[0].children[2].children.empty(), L"no real timing row for ID 6");
    }


    //  A SIDER'S TWO DRIVES ARE ROWS UNDER ITS SLOT, each with its model and
    //  image.
    TEST_METHOD (BuildNodes_SiderListsBothDrives)
    {
        std::vector<HardwareEntry>  entries;
        std::vector<DxuiTreeNode>   nodes;
        HardwareEntry               sider = MakeEntry (HardwareEntryKind::Slot, "Slot 7: Sider host adapter", CapabilityFlag::Optional, true);



        sider.slot       = 7;
        sider.type       = "sider-card";
        sider.ports      = { "sider-20mb", "sider-10mb" };
        sider.portImages = { "C:\\disks\\Main.sider", "" };
        entries.push_back (sider);

        nodes = HardwarePage::BuildNodes (entries);

        Assert::AreEqual<size_t> (2u, nodes[0].children[0].children.size(), L"one row per drive and no firmware switch");
        Assert::AreEqual (std::wstring (L"Drive 1: Sider 20 MB (Main.sider)"), nodes[0].children[0].children[0].label);
        Assert::AreEqual (std::wstring (L"Drive 2: Sider 10 MB (no image)"),   nodes[0].children[0].children[1].label);
    }


    TEST_METHOD (BuildNodes_GroupsInternalAndSlotsSeparately)
    {
        std::vector<HardwareEntry>  entries;
        std::vector<DxuiTreeNode>   nodes;

        entries.push_back (MakeEntry (HardwareEntryKind::InternalDevice, "keyboard", CapabilityFlag::Required, true));
        entries.push_back (MakeEntry (HardwareEntryKind::Slot,           "Slot 6: disk-ii", CapabilityFlag::Optional, true));

        nodes = HardwarePage::BuildNodes (entries);

        Assert::AreEqual<size_t> (2u, nodes.size(),
            L"Both groups should appear when both kinds are present.");
        Assert::AreEqual (std::wstring (L"Internal devices"), nodes[0].label);
        Assert::AreEqual (std::wstring (L"Slots"),            nodes[1].label);
        Assert::AreEqual<size_t> (1u, nodes[0].children.size());
        Assert::AreEqual<size_t> (1u, nodes[1].children.size());
    }


    //  Display names come from machine JSON, which is UTF-8. Hex escapes,
    //  because the source files are CP-1252.
    TEST_METHOD (BuildNodes_DecodesUtf8DisplayNames)
    {
        std::vector<HardwareEntry>  entries;
        std::vector<DxuiTreeNode>   nodes;



        entries.push_back (MakeEntry (HardwareEntryKind::Slot, "Br\xC3\xB8" "derbund \xCE\xA9\xE6\x97\xA5",
                                      CapabilityFlag::PlatformLocked, true, "\xC3\xA9t\xC3\xA9"));
        nodes = HardwarePage::BuildNodes (entries);

        Assert::AreEqual<size_t> (1u, nodes.size());
        Assert::AreEqual<size_t> (1u, nodes[0].children.size());
        Assert::AreEqual (std::wstring (L"Br\x00F8" L"derbund \x03A9\x65E5"), nodes[0].children[0].label);
        Assert::AreEqual (std::wstring (L"\x00E9t\x00E9"),                   nodes[0].children[0].lockReason);
    }


    TEST_METHOD (BuildNodes_HidesEmptyGroup)
    {
        std::vector<HardwareEntry>  entries;
        std::vector<DxuiTreeNode>   nodes;

        entries.push_back (MakeEntry (HardwareEntryKind::InternalDevice, "kbd", CapabilityFlag::Required, true));
        nodes = HardwarePage::BuildNodes (entries);

        Assert::AreEqual<size_t> (1u, nodes.size(),
            L"Empty 'Slots' group must not render when no slots exist.");
        Assert::AreEqual (std::wstring (L"Internal devices"), nodes[0].label);
    }


    TEST_METHOD (BuildNodes_MapsRequiredFlag)
    {
        std::vector<HardwareEntry>  entries;
        std::vector<DxuiTreeNode>   nodes;

        entries.push_back (MakeEntry (HardwareEntryKind::InternalDevice, "kbd", CapabilityFlag::Required, true));
        nodes = HardwarePage::BuildNodes (entries);

        Assert::IsTrue (nodes[0].children[0].capabilityFlag == DxuiTreeCapabilityFlag::Required,
            L"Required CapabilityFlag must map to DxuiTreeCapabilityFlag::Required.");
    }


    TEST_METHOD (BuildNodes_MapsOptionalFlag)
    {
        std::vector<HardwareEntry>  entries;
        std::vector<DxuiTreeNode>   nodes;

        entries.push_back (MakeEntry (HardwareEntryKind::Slot, "Slot 6: disk-ii", CapabilityFlag::Optional, true));
        nodes = HardwarePage::BuildNodes (entries);

        Assert::IsTrue (nodes[0].children[0].capabilityFlag == DxuiTreeCapabilityFlag::Optional);
    }


    TEST_METHOD (BuildNodes_MapsPlatformLockedFlag_PreservesLockReason)
    {
        std::vector<HardwareEntry>  entries;
        std::vector<DxuiTreeNode>   nodes;

        entries.push_back (MakeEntry (HardwareEntryKind::InternalDevice,
                                      "80col-card",
                                      CapabilityFlag::PlatformLocked,
                                      true,
                                      "integrated on Apple //c"));
        nodes = HardwarePage::BuildNodes (entries);

        Assert::IsTrue (nodes[0].children[0].capabilityFlag == DxuiTreeCapabilityFlag::PlatformLocked);
        Assert::AreEqual (std::wstring (L"integrated on Apple //c"),
                          nodes[0].children[0].lockReason);
    }


    TEST_METHOD (BuildNodes_PreservesCheckedStateFromEnabled)
    {
        std::vector<HardwareEntry>  entries;
        std::vector<DxuiTreeNode>   nodes;

        entries.push_back (MakeEntry (HardwareEntryKind::Slot, "Slot 4: mockingboard", CapabilityFlag::Optional, false));
        nodes = HardwarePage::BuildNodes (entries);

        Assert::IsFalse (nodes[0].children[0].checked,
            L"Entry with enabled=false must produce an unchecked DxuiTreeNode.");
    }


    TEST_METHOD (BuildNodes_EmptyEntryList_NoGroups)
    {
        std::vector<DxuiTreeNode>  nodes = HardwarePage::BuildNodes ({});

        Assert::IsTrue (nodes.empty(),
            L"Empty entry list must produce no group rows.");
    }


    // //c mouse: when the machine has a mouse port, BuildNodes appends a
    // top-level checkable "Mouse" leaf whose checked state mirrors the
    // connected pref. It is Optional (interactive) and has no children.
    TEST_METHOD (BuildNodes_AppendsMouseNodeWhenSupported)
    {
        std::vector<HardwareEntry>  entries;
        entries.push_back (MakeEntry (HardwareEntryKind::InternalDevice, "kbd", CapabilityFlag::Required, true));

        std::vector<DxuiTreeNode>  nodes = HardwarePage::BuildNodes (entries, /*supportsMouse*/ true, /*connected*/ true);

        Assert::AreEqual<size_t> (2u, nodes.size(), L"Internal-devices group + mouse leaf.");
        const DxuiTreeNode & ms = nodes.back();
        Assert::AreEqual (std::wstring (L"Mouse"), ms.label);
        Assert::IsTrue (ms.checked, L"connected pref -> checked node");
        Assert::IsTrue (ms.capabilityFlag == DxuiTreeCapabilityFlag::Optional);
        Assert::IsTrue (ms.children.empty(), L"Mouse is a leaf.");
    }


    TEST_METHOD (BuildNodes_MouseNodeReflectsDisconnected)
    {
        std::vector<DxuiTreeNode>  nodes = HardwarePage::BuildNodes ({}, /*supportsMouse*/ true, /*connected*/ false);

        Assert::AreEqual<size_t> (1u, nodes.size(), L"just the mouse leaf");
        Assert::IsFalse (nodes[0].checked, L"not-connected pref -> unchecked node");
    }


    //  A machine with the //e family's MMU gets a checkable "No-slot clock"
    //  leaf after the mouse. Any other machine's tree doesn't have the leaf.
    TEST_METHOD (BuildNodes_NoSlotClockNodeOnlyWhenSupported)
    {
        std::vector<DxuiTreeNode>  with    = HardwarePage::BuildNodes ({}, false, true, /*supportsNoSlotClock*/ true, /*on*/ false);
        std::vector<DxuiTreeNode>  without = HardwarePage::BuildNodes ({}, false, true);



        Assert::AreEqual<size_t> (1u, with.size(), L"just the clock leaf");
        Assert::AreEqual (std::wstring (L"No-slot clock"), with[0].label);
        Assert::IsFalse (with[0].checked, L"the off preference -> unchecked node");
        Assert::IsTrue  (with[0].capabilityFlag == DxuiTreeCapabilityFlag::Optional);
        Assert::IsTrue  (with[0].children.empty());
        Assert::IsTrue  (without.empty(), L"no clock row without an MMU device");
    }

    // The second drive connects live from the Storage menu and its
    // right-click menu, so no machine's tree offers it -- under either of
    // the names it used to have here.
    TEST_METHOD (BuildNodes_NoMachineOffersItsSecondDrive)
    {
        std::vector<HardwareEntry>  entries;



        entries.push_back (MakeEntry (HardwareEntryKind::Slot, "Slot 6: disk-ii", CapabilityFlag::Optional, true));

        for (bool supportsMouse : { false, true })
        {
            for (const DxuiTreeNode & n : HardwarePage::BuildNodes (entries, supportsMouse, true))
            {
                Assert::IsFalse (n.label == L"External drive", L"no External drive node");
                Assert::IsFalse (n.label == L"Drive 2",        L"no Drive 2 node");
            }
        }
    }

    //  The Joyport is turned on from the Controllers page and the picker, not
    //  the Machine tab, so no machine's tree lists it: the ][+ and //e, and the
    //  //c with its mouse.
    TEST_METHOD (BuildNodes_NoMachineListsTheJoyport)
    {
        std::vector<HardwareEntry>                entries;
        std::vector<std::vector<DxuiTreeNode>>    machines;
        size_t                                    checkedRows = 0;



        entries.push_back (MakeEntry (HardwareEntryKind::Slot, "Slot 6: disk-ii", CapabilityFlag::Optional, true));

        machines.push_back (HardwarePage::BuildNodes (entries, false, true));
        machines.push_back (HardwarePage::BuildNodes (entries, true,  true));

        for (const std::vector<DxuiTreeNode> & nodes : machines)
        {
            Assert::IsFalse (nodes.empty(), L"each machine lists its hardware");

            for (const DxuiTreeNode & n : nodes)
            {
                Assert::IsTrue (n.label != L"Game port", L"no Game port group");

                for (const DxuiTreeNode & row : n.children)
                {
                    Assert::IsTrue (row.label.find (L"Joyport") == std::wstring::npos, L"and no Joyport row");
                    checkedRows++;
                }
            }
        }

        Assert::IsTrue (checkedRows > 0, L"the rows were looked at");
    }

    //  The //c's Memory expansion list has each size after None, and Tab moves
    //  to it. No other machine's page has the row.
    TEST_METHOD (MemoryExpansion_IsReachedByTabOnTheApple2cOnly)
    {
        for (const char * id : { "Apple2c", "Apple2cPlus", "Apple2eEnhanced" })
        {
            SettingsPanelState  state;
            HardwarePage        page     (L"Machine");
            DxuiFocusManager    focus;
            DxuiDpiScaler       scaler;
            JsonValue           machine;
            JsonParseError      error;
            bool                has2c    = std::string (id) != "Apple2eEnhanced";
            bool                isFound  = false;



            Assert::AreEqual (S_OK, JsonParser::Parse (R"({ "$cassoMachineVersion": 1, "name": "Test", "internalDevices": [], "slots": [] })", machine, error));
            Assert::AreEqual (S_OK, state.LoadFromMachine (id, machine, machine));

            page.SetState (&state);
            page.SetRect  (RECT { 0, 0, 700, 900 }, scaler);
            page.Rebuild();

            Assert::AreEqual (has2c, page.GetMemoryDropdown().IsVisible());

            focus.Attach (&page);

            for (int i = 0; i < 20 && !isFound; i++)
            {
                focus.HandleKey (DxuiFocusKey::Tab);
                isFound = focus.GetFocusedControl() == &page.GetMemoryDropdown();
            }

            Assert::AreEqual (has2c, isFound);

            if (has2c)
            {
                Assert::AreEqual ((size_t) 5, page.GetMemoryDropdown().GetItems().size());
                Assert::AreEqual (std::wstring (L"None"), page.GetMemoryDropdown().GetItems().front());
                Assert::AreEqual (0, page.GetMemoryDropdown().GetSelectedIndex());
            }
        }
    }


    //  Tab moves to the Apple ///'s Apple II emulation dropdown, which is
    //  hidden on every other machine's page.
    TEST_METHOD (Apple2Emulation_IsReachedByTabOnTheApple3Only)
    {
        for (const char * id : { "Apple3", "Apple3Plus", "Apple2c", "Apple2eEnhanced" })
        {
            SettingsPanelState  state;
            HardwarePage        page     (L"Machine");
            DxuiFocusManager    focus;
            DxuiDpiScaler       scaler;
            JsonValue           machine;
            JsonParseError      error;
            bool                isApple3 = std::string (id).starts_with ("Apple3");
            bool                isFound  = false;



            Assert::AreEqual (S_OK, JsonParser::Parse (R"({ "$cassoMachineVersion": 1, "name": "Test", "internalDevices": [], "slots": [] })", machine, error));
            Assert::AreEqual (S_OK, state.LoadFromMachine (id, machine, machine));

            page.SetState (&state);
            page.SetRect  (RECT { 0, 0, 700, 900 }, scaler);
            page.Rebuild();

            Assert::AreEqual (isApple3, page.GetEmulationDropdown().IsVisible());

            focus.Attach (&page);

            for (int i = 0; i < 20 && !isFound; i++)
            {
                focus.HandleKey (DxuiFocusKey::Tab);
                isFound = focus.GetFocusedControl() == &page.GetEmulationDropdown();
            }

            Assert::AreEqual (isApple3, isFound);

            if (isApple3)
            {
                Assert::AreEqual ((size_t) 3, page.GetEmulationDropdown().GetItems().size());
                Assert::AreEqual (std::wstring (L"Off"), page.GetEmulationDropdown().GetItems().front());
                Assert::AreEqual (0, page.GetEmulationDropdown().GetSelectedIndex());
            }
        }
    }


    //  A language is staged when the Apple II Emulation disk is downloaded,
    //  and the choice goes back to Off when it isn't.
    TEST_METHOD (Apple2Emulation_ALanguageNeedsTheEmulationDisk)
    {
        SettingsPanelState  state;
        HardwarePage        page    (L"Machine");
        DxuiDpiScaler       scaler;
        JsonValue           machine;
        JsonParseError      error;
        bool                hasDisk = false;
        int                 checks  = 0;



        Assert::AreEqual (S_OK, JsonParser::Parse (R"({ "$cassoMachineVersion": 1, "name": "Test", "internalDevices": [], "slots": [] })", machine, error));
        Assert::AreEqual (S_OK, state.LoadFromMachine ("Apple3", machine, machine));

        page.SetState (&state);
        page.SetRect  (RECT { 0, 0, 700, 900 }, scaler);
        page.Rebuild();
        page.SetOnEmulationDiskNeeded ([&] () { checks++; return hasDisk; });

        page.GetEmulationDropdown().SetSelected (1);
        page.ChooseApple2Emulation (1);

        Assert::AreEqual (1, checks);
        Assert::IsTrue   (state.GetPrefs().apple2Emulation == Apple2EmulationLanguage::None);
        Assert::AreEqual (0, page.GetEmulationDropdown().GetSelectedIndex());

        hasDisk = true;
        page.ChooseApple2Emulation (2);

        Assert::IsTrue   (state.GetPrefs().apple2Emulation == Apple2EmulationLanguage::IntegerBasic);

        page.ChooseApple2Emulation (0);

        Assert::AreEqual (2, checks, L"Off is taken without the disk");
        Assert::IsTrue   (state.GetPrefs().apple2Emulation == Apple2EmulationLanguage::None);

        page.Rebuild();
        Assert::AreEqual (0, page.GetEmulationDropdown().GetSelectedIndex());
    }


    //  Tab moves to the Apple /// Plus's Text interlace checkbox and Space
    //  changes the setting. No other machine's page has the checkbox.
    TEST_METHOD (TextInterlace_IsReachedByTabOnTheApple3PlusOnly)
    {
        for (const char * id : { "Apple3Plus", "Apple3", "Apple2c", "Apple2eEnhanced" })
        {
            SettingsPanelState  state;
            HardwarePage        page     (L"Machine");
            DxuiFocusManager    focus;
            DxuiDpiScaler       scaler;
            JsonValue           machine;
            JsonParseError      error;
            DxuiKeyEvent        space;
            bool                isPlus   = std::string (id) == "Apple3Plus";
            bool                isFound  = false;



            Assert::AreEqual (S_OK, JsonParser::Parse (R"({ "$cassoMachineVersion": 1, "name": "Test", "internalDevices": [], "slots": [] })", machine, error));
            Assert::AreEqual (S_OK, state.LoadFromMachine (id, machine, machine));

            page.SetState (&state);
            page.SetRect  (RECT { 0, 0, 700, 900 }, scaler);
            page.Rebuild();

            Assert::AreEqual (isPlus, page.GetInterlaceCheckbox().IsVisible());

            focus.Attach (&page);

            for (int i = 0; i < 20 && !isFound; i++)
            {
                focus.HandleKey (DxuiFocusKey::Tab);
                isFound = focus.GetFocusedControl() == &page.GetInterlaceCheckbox();
            }

            Assert::AreEqual (isPlus, isFound);

            if (isPlus)
            {
                Assert::AreEqual (std::wstring (L"Text interlace"), page.GetInterlaceCheckbox().GetLabel());
                Assert::IsFalse  (page.GetInterlaceCheckbox().IsChecked());

                space.vk = VK_SPACE;
                Assert::IsTrue (focus.GetFocusedControl()->OnKey (space));

                Assert::IsTrue (page.GetInterlaceCheckbox().IsChecked());
                Assert::IsTrue (state.GetPrefs().textInterlace == true);
            }
        }
    }


    //  Only a //c has the Z-RAM row. The size row is visible and in the tab
    //  order while a board is selected.
    TEST_METHOD (ZRam_ChoosingABoardShowsItsSizesAndDisablesTheMemoryExpansion)
    {
        SettingsPanelState  state;
        HardwarePage        page    (L"Machine");
        DxuiDpiScaler       scaler;
        JsonValue           machine;
        JsonParseError      error;



        Assert::AreEqual (S_OK, JsonParser::Parse (R"({ "$cassoMachineVersion": 1, "name": "Test", "internalDevices": [], "slots": [], "memoryExpansionKB": 512 })", machine, error));
        Assert::AreEqual (S_OK, state.LoadFromMachine ("Apple2c", machine, machine));

        page.SetState (&state);
        page.SetRect  (RECT { 0, 0, 700, 900 }, scaler);
        page.Rebuild();

        Assert::AreEqual ((size_t) 5, page.GetZRamDropdown().GetItems().size());
        Assert::AreEqual (0, page.GetZRamDropdown().GetSelectedIndex());
        Assert::IsTrue   (page.GetMemoryDropdown().IsEnabled());
        Assert::IsTrue   (IsReachedByTab (page, page.GetMemoryDropdown()));
        Assert::IsTrue   (IsReachedByTab (page, page.GetZRamDropdown()));
        Assert::IsFalse  (page.GetZRamSizeDropdown().IsVisible());
        Assert::IsFalse  (IsReachedByTab (page, page.GetZRamSizeDropdown()));

        Assert::AreEqual (std::wstring (L"128K RAM"), page.GetMemoryTotalText());

        ChooseByKey (page.GetZRamDropdown(), L"Z-RAM Ultra 3 (memory, clock, Z80)");
        Assert::AreEqual (std::wstring (L"384K RAM"), page.GetMemoryTotalText());
        Assert::AreEqual ((int) ZRam::Model::kUltra3, state.GetPrefs().zramModel);
        Assert::AreEqual (256, state.GetPrefs().zramKB);
        Assert::AreEqual (0,   state.GetPrefs().memoryExpansionKB);
        Assert::IsTrue   (state.RequiresReset());
        Assert::IsFalse  (page.GetMemoryDropdown().IsEnabled());
        Assert::AreEqual (0, page.GetMemoryDropdown().GetSelectedIndex());
        Assert::IsFalse  (IsReachedByTab (page, page.GetMemoryDropdown()));
        Assert::IsTrue   (page.GetZRamDropdown().GetBounds().right - page.GetZRamDropdown().GetBounds().left >= page.GetZRamDropdown().GetWidthForItemsPx());
        Assert::IsTrue   (page.GetZRamSizeDropdown().IsVisible());
        Assert::IsTrue   (IsReachedByTab (page, page.GetZRamSizeDropdown()));

        ChooseByKey (page.GetZRamSizeDropdown(), L"960 KB");
        Assert::AreEqual (960, state.GetPrefs().zramKB);
        Assert::AreEqual (std::wstring (L"1088K RAM"), page.GetMemoryTotalText());

        //  The Ultra 1 has room for 512 KB.
        ChooseByKey (page.GetZRamDropdown(), L"Z-RAM Ultra 1 (memory)");
        Assert::AreEqual (512, state.GetPrefs().zramKB);
        Assert::AreEqual ((size_t) 2, page.GetZRamSizeDropdown().GetItems().size());
        Assert::AreEqual (1, page.GetZRamSizeDropdown().GetSelectedIndex());

        ChooseByKey (page.GetZRamDropdown(), L"None");
        Assert::AreEqual (0, state.GetPrefs().zramModel);
        Assert::AreEqual (0, state.GetPrefs().zramKB);
        Assert::AreEqual (std::wstring (L"128K RAM"), page.GetMemoryTotalText());
        Assert::IsTrue   (page.GetMemoryDropdown().IsEnabled());
        Assert::IsFalse  (page.GetZRamSizeDropdown().IsVisible());

        Assert::AreEqual (S_OK, state.LoadFromMachine ("Apple2cPlus", machine, machine));
        page.Rebuild();
        Assert::IsFalse  (page.GetZRamDropdown().IsVisible());
        Assert::IsTrue   (page.GetMemoryDropdown().IsVisible());
        Assert::IsTrue   (page.GetMemoryDropdown().IsEnabled());
    }


    TEST_METHOD (RunningCards_ShowTheRunningCard)
    {
        MachineCardChange  change { "Slot 4", "Empty", "Mockingboard A (sound)" };



        Assert::AreEqual (std::wstring (L"Slot 4: Empty"), HardwarePage::MakeRunningCardLabel (change));
        Assert::AreEqual (std::wstring (L"The Apple //e is running with the slot configuration from its history. Changes take effect when it's power-cycled."),
                          HardwarePage::MakeRunningCardsNotice (L"Apple //e"));
    }

    TEST_METHOD (RunningCards_TipGivesTheSavedAndTheSettingsCard)
    {
        MachineCardChange  emptySaved    { "Slot 4", "Empty", "Mockingboard A (sound)" };
        MachineCardChange  otherCard     { "Slot 4", "Mockingboard A (sound)", "Mockingboard C (sound)" };
        MachineCardChange  emptySettings { "Slot 4", "Mockingboard A (sound)", "Empty" };



        Assert::AreEqual (std::wstring (L"This slot is empty in the history that loaded with this machine. "
                                        L"When the Apple //e is power-cycled, this slot will contain Mockingboard A (sound)."),
                          HardwarePage::MakeRunningCardTip (emptySaved, L"Apple //e"));
        Assert::AreEqual (std::wstring (L"This slot contains Mockingboard A (sound) in the history that loaded with this machine. "
                                        L"When the Apple //e is power-cycled, this slot will contain Mockingboard C (sound)."),
                          HardwarePage::MakeRunningCardTip (otherCard, L"Apple //e"));
        Assert::AreEqual (std::wstring (L"This slot contains Mockingboard A (sound) in the history that loaded with this machine. "
                                        L"When the Apple //e is power-cycled, this slot will be empty."),
                          HardwarePage::MakeRunningCardTip (emptySettings, L"Apple //e"));
    }

    TEST_METHOD (RunningCards_TipUsesPortWordingForAPort)
    {
        MachineCardChange  emptySaved    { "Port serial1", "Empty", "ImageWriter II" };
        MachineCardChange  emptySettings { "Port serial1", "ImageWriter II", "Empty" };



        Assert::AreEqual (std::wstring (L"Nothing is attached to this port in the history that loaded with this machine. "
                                        L"When the Apple //c is power-cycled, ImageWriter II will be attached to this port."),
                          HardwarePage::MakeRunningCardTip (emptySaved, L"Apple //c"));
        Assert::AreEqual (std::wstring (L"ImageWriter II is attached to this port in the history that loaded with this machine. "
                                        L"When the Apple //c is power-cycled, nothing will be attached to this port."),
                          HardwarePage::MakeRunningCardTip (emptySettings, L"Apple //c"));
    }

    //  A machine with a Slots tab lists its slots' running cards there, so
    //  the page has the infobar and a row for each port only.
    TEST_METHOD (RunningCards_ShowAnInfobarAndARowForEachPort)
    {
        SettingsPanelState               st;
        std::unique_ptr<HardwarePage>    pageOwner = std::make_unique<HardwarePage>();   // heap: the page overflows the frame (C6262)
        HardwarePage                   & page      = *pageOwner;
        MachineCardChange   port { "Port serial1", "Empty", "ImageWriter II" };



        LoadMachine (st, "Apple2e", false);
        page.SetState (&st);
        page.SetRunningCardChanges ("Apple2e", L"Apple //e", { { "Slot 4", "Empty", "Mockingboard A (sound)" }, port });

        Assert::IsTrue   (page.IsRunningCardsNoticeShown());
        Assert::IsTrue   (page.GetRunningCardsNotice().IsVisible());
        Assert::IsTrue   (page.GetRunningCardsNotice().GetSeverity() == DxuiInfoBar::Severity::Warning);
        Assert::AreEqual (std::wstring (L"Port serial1: Empty"), page.GetRunningCardRow (0).GetText());
        Assert::IsTrue   (page.GetRunningCardRow (0).IsVisible());
        Assert::IsTrue   (page.GetRunningCardTip (0).IsVisible(), L"an info icon follows the row");
        Assert::AreEqual (HardwarePage::MakeRunningCardTip (port, L"Apple //e"), page.GetRunningCardTip (0).GetText());
        Assert::IsFalse  (page.GetRunningCardRow (1).IsVisible());
        Assert::IsFalse  (page.GetRunningCardTip (1).IsVisible());
    }

    //  With only slots changed, the page has the infobar and no rows.
    TEST_METHOD (RunningCards_SlotsListedOnTheSlotsTab)
    {
        SettingsPanelState               st;
        std::unique_ptr<HardwarePage>    pageOwner = std::make_unique<HardwarePage>();   // heap: the page overflows the frame (C6262)
        HardwarePage                   & page      = *pageOwner;



        LoadMachine (st, "Apple2e", false);
        page.SetState (&st);
        page.SetRunningCardChanges ("Apple2e", L"Apple //e", { { "Slot 4", "Empty", "Mockingboard A (sound)" } });

        Assert::IsTrue  (page.GetRunningCardsNotice().IsVisible());
        Assert::IsFalse (page.GetRunningCardRow (0).IsVisible());
    }

    TEST_METHOD (RunningCards_AreHiddenOnTheCardsInSettings)
    {
        SettingsPanelState               st;
        std::unique_ptr<HardwarePage>    pageOwner = std::make_unique<HardwarePage>();   // heap: the page overflows the frame (C6262)
        HardwarePage                   & page      = *pageOwner;



        LoadMachine (st, "Apple2e");
        page.SetState (&st);
        page.SetRunningCardChanges ("Apple2e", L"Apple //e", { { "Slot 4", "Empty", "Mockingboard A (sound)" } });
        page.SetRunningCardChanges ("Apple2e", L"Apple //e", {});

        Assert::IsFalse (page.IsRunningCardsNoticeShown());
        Assert::IsFalse (page.GetRunningCardsNotice().IsVisible());
        Assert::IsFalse (page.GetRunningCardRow (0).IsVisible());
        Assert::IsFalse (page.GetRunningCardTip (0).IsVisible());
    }

    TEST_METHOD (RunningCards_AreHiddenForAnotherMachine)
    {
        SettingsPanelState               st;
        std::unique_ptr<HardwarePage>    pageOwner = std::make_unique<HardwarePage>();   // heap: the page overflows the frame (C6262)
        HardwarePage                   & page      = *pageOwner;



        LoadMachine (st, "Apple2c");
        page.SetState (&st);
        page.SetRunningCardChanges ("Apple2e", L"Apple //e", { { "Slot 4", "Empty", "Mockingboard A (sound)" } });

        Assert::IsFalse (page.IsRunningCardsNoticeShown());
    }

    //  A pick that is taken back selects the machine again without a second
    //  pick.
    TEST_METHOD (SelectMachine_SelectsWithoutTheCallback)
    {
        std::unique_ptr<HardwarePage>    pageOwner = std::make_unique<HardwarePage>();   // heap: the page overflows the frame (C6262)
        HardwarePage                   & page      = *pageOwner;
        int                              calls     = 0;



        page.SetMachineList ({ "Apple2e", "Apple2c", "Apple2" }, { L"Apple //e", L"Apple //c", L"Apple ][" }, 0);
        page.SetOnMachineSelected ([&calls] (const std::string &) { ++calls; });

        page.SelectMachine ("Apple2c");

        Assert::AreEqual (1, page.GetMachineDropdown().GetSelectedIndex());
        Assert::AreEqual (1, page.GetActiveMachineIndex());
        Assert::AreEqual (0, calls);
    }

    //  Rebuilt after the state takes a //c's stage, the tree is the //c's.
    TEST_METHOD (Rebuild_AfterAnImportedStageShowsThatMachine)
    {
        SettingsPanelState               iie;
        SettingsPanelState               iic;
        std::unique_ptr<HardwarePage>    pageOwner = std::make_unique<HardwarePage>();   // heap: the page overflows the frame (C6262)
        HardwarePage                   & page      = *pageOwner;
        std::unique_ptr<HardwarePage>    iicOwner  = std::make_unique<HardwarePage>();
        HardwarePage                   & iicPage   = *iicOwner;



        LoadMachine (iie, "Apple2e", false);
        LoadMachine (iic, "Apple2c");
        iicPage.SetState (&iic);
        iicPage.Rebuild();

        page.SetState (&iie);
        page.Rebuild();
        Assert::IsFalse (HasMouseNode (page), L"the //e has no mouse row");

        iie.ImportStage (iic.ExportStage());
        page.Rebuild();

        Assert::IsTrue   (HasMouseNode (page), L"the //c has a mouse row");
        Assert::IsFalse  (page.GetTree().GetNodes().empty());
        Assert::AreEqual (iicPage.GetTree().GetNodes().size(), page.GetTree().GetNodes().size());

        for (size_t i = 0; i < page.GetTree().GetNodes().size(); ++i)
        {
            Assert::AreEqual (iicPage.GetTree().GetNodes()[i].label, page.GetTree().GetNodes()[i].label);
        }
    }

    TEST_METHOD (MakeMachineListLabel_MarksTheRunningAndEditedMachines)
    {
        Assert::AreEqual (std::wstring (L"Apple //e"),                    HardwarePage::MakeMachineListLabel (L"Apple //e", false, false));
        Assert::AreEqual (std::wstring (L"Apple //e (unsaved)"),          HardwarePage::MakeMachineListLabel (L"Apple //e", false, true));
        Assert::AreEqual (std::wstring (L"Apple //e (running)"),          HardwarePage::MakeMachineListLabel (L"Apple //e", true,  false));
        Assert::AreEqual (std::wstring (L"Apple //e (running, unsaved)"), HardwarePage::MakeMachineListLabel (L"Apple //e", true,  true));
    }

    //  The running mark stays on the running machine through a pick of
    //  another machine and an edit.
    TEST_METHOD (MachineList_MarksTheRunningMachine)
    {
        std::unique_ptr<HardwarePage>    pageOwner = std::make_unique<HardwarePage>();   // heap: the page overflows the frame (C6262)
        HardwarePage                   & page      = *pageOwner;



        page.SetRunningCardChanges ("Apple2e", L"Apple //e", {});
        page.SetMachineList        ({ "Apple2e", "Apple2c" }, { L"Apple //e", L"Apple //c" }, 0);

        Assert::IsTrue   (page.GetMachineDropdown().GetItems() == std::vector<std::wstring> { L"Apple //e (running)", L"Apple //c" });
        Assert::AreEqual (std::wstring (L"Apple //e"), page.GetSelectedMachineDisplayName());

        page.SelectMachine     ("Apple2c");
        page.SetEditedMachines ({ "Apple2e", "Apple2c" });

        Assert::IsTrue   (page.GetMachineDropdown().GetItems() == std::vector<std::wstring> { L"Apple //e (running, unsaved)", L"Apple //c (unsaved)" });
        Assert::AreEqual (1, page.GetMachineDropdown().GetSelectedIndex());
    }

    //  Only the listed machines are marked, a machine left out loses its
    //  mark, and the selection stays without a pick.
    TEST_METHOD (SetEditedMachines_MarksOnlyTheListedMachines)
    {
        std::unique_ptr<HardwarePage>    pageOwner = std::make_unique<HardwarePage>();   // heap: the page overflows the frame (C6262)
        HardwarePage                   & page      = *pageOwner;
        int                              calls     = 0;



        page.SetMachineList ({ "Apple2e", "Apple2c", "Apple2" }, { L"Apple //e", L"Apple //c", L"Apple ][" }, 1);
        page.SetOnMachineSelected ([&calls] (const std::string &) { ++calls; });

        page.SetEditedMachines ({ "Apple2e", "Apple2" });

        Assert::IsTrue   (page.GetMachineDropdown().GetItems() == std::vector<std::wstring> { L"Apple //e (unsaved)", L"Apple //c", L"Apple ][ (unsaved)" });
        Assert::AreEqual (1, page.GetMachineDropdown().GetSelectedIndex());

        page.SetEditedMachines ({ "Apple2" });

        Assert::IsTrue   (page.GetMachineDropdown().GetItems() == std::vector<std::wstring> { L"Apple //e", L"Apple //c", L"Apple ][ (unsaved)" });
        Assert::AreEqual (1, page.GetMachineDropdown().GetSelectedIndex());
        Assert::AreEqual (0, calls);
    }

    TEST_METHOD (GetSelectedMachineDisplayName_LeavesOutTheMark)
    {
        std::unique_ptr<HardwarePage>    pageOwner = std::make_unique<HardwarePage>();   // heap: the page overflows the frame (C6262)
        HardwarePage                   & page      = *pageOwner;



        page.SetMachineList ({ "Apple2e", "Apple2c" }, { L"Apple //e", L"Apple //c" }, 1);
        page.SetEditedMachines ({ "Apple2c" });

        Assert::AreEqual (std::wstring (L"Apple //c (unsaved)"), page.GetMachineDropdown().GetItems()[1]);
        Assert::AreEqual (std::wstring (L"Apple //c"),   page.GetSelectedMachineDisplayName());
    }

private:

    static bool HasMouseNode (const HardwarePage & page)
    {
        for (const DxuiTreeNode & node : page.GetTree().GetNodes())
        {
            if (node.label == L"Mouse")
            {
                return true;
            }
        }

        return false;
    }


    //  A banked system ROM loads as a //c, which has no Slots tab.
    static void LoadMachine (SettingsPanelState & st, const std::string & machineId, bool isBanked = true)
    {
        JsonValue       v;
        JsonParseError  e;
        std::string     text = std::format (R"JSON({{
            "$cassoMachineVersion": 1,
            "name": "{}",
            "cpu": "65C02",
            "timing": {{ "clockSpeed": 1023000 }},
            "ram": [ {{ "address": "0x0000", "size": "0xC000" }} ],
            "systemRom": {{ "address": "0xC000", "file": "x.rom"{} }},
            "internalDevices": [ {{ "type": "keyboard" }} ]
        }})JSON", machineId, isBanked ? R"(, "romBankSize": "0x4000")" : "");



        AssertSucceeded (JsonParser::Parse (text, v, e), L"test fixture JSON must parse");
        AssertSucceeded (st.LoadFromMachine (machineId, v, v), L"the machine must load");
    }
};

