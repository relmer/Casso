#include "Pch.h"

#include "Config/UserConfigStore.h"
#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Core/MachineCards.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Ui/Settings/HardwarePage.h"
#include "Ui/Settings/SlotsPage.h"
#include "Ui/Settings/SettingsJson.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "Ui/Settings/SlotCards.h"
#include "SettingsRecordingSink.h"

// The settings state and the slots page are large on the stack. Suppress C6262 for this file only.
#pragma warning (disable: 6262)

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SlotCardsTests
//
//  The Machine tab's storage card edits: the cards it offers a machine, a
//  card put in a slot or replaced or taken out, images attached, a chain's
//  limit, and each edit written to the machine's file with a reset to
//  apply it.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SlotCardsTests)
{
public:

    static constexpr const char *  kMachineJson = R"JSON({
        "$cassoMachineVersion": 1,
        "name": "Apple //e",
        "internalDevices": [ { "type": "keyboard" } ],
        "slots": [
            { "slot": 4, "device": "mockingboard-c" },
            { "slot": 6, "device": "disk-ii", "rom": "Disk2.rom", "ports": [ "disk-ii-drive", "disk-ii-drive" ] }
        ]
    })JSON";


    static JsonValue Parse (const char * text)
    {
        JsonValue       value;
        JsonParseError  error;



        AssertSucceeded (JsonParser::Parse (text, value, error));

        return value;
    }


    static std::string Write (const JsonValue & value)
    {
        std::string          text;
        JsonWriter::Options  opts;



        opts.fPretty = false;
        AssertSucceeded (JsonWriter::Write (value, opts, text));

        return text;
    }


    //  Every storage card is offered; one the machine can't host has a tip with the
    //  machines that can host it.
    TEST_METHOD (Choices_MarkTheCardsTheMachineHosts)
    {
        std::vector<SlotCardChoice>  onIIe  = SlotCards::GetChoices ("Apple2e", {});
        std::vector<SlotCardChoice>  onPlus = SlotCards::GetChoices ("Apple2Plus", {});



        Assert::AreEqual (BlockDeviceCatalog::GetCards().size() + 9, onIIe.size(), L"no card, the Memory, Sound, Storage and Other headings, every storage card, and the memory, sound, SoftCard and clock cards");
        Assert::IsTrue (onIIe[0].device.empty());
        Assert::IsTrue (onIIe[1].isHeading);
        Assert::AreEqual (std::string (kpszMemoryExpansionDevice), onIIe[2].device);
        Assert::IsTrue (onIIe[3].isHeading);
        Assert::AreEqual (std::string ("mockingboard"), onIIe[4].device);
        Assert::IsTrue (onIIe[5].isHeading);

        for (const SlotCardChoice & choice : onIIe)
        {
            Assert::IsTrue (choice.allowed || choice.isHeading, choice.label.c_str());
        }

        for (const SlotCardChoice & choice : onPlus)
        {
            if (choice.device == kpszApple35CardDevice)
            {
                Assert::IsFalse (choice.allowed);
                Assert::IsTrue (choice.tip.find (L"Apple //e") != std::wstring::npos, choice.tip.c_str());
            }
        }
    }


    //  A card in an empty slot has its default drives, and a card the
    //  machine can't host fails with the machines that can.
    TEST_METHOD (SetCard_DefaultDrivesAndHostCheck)
    {
        std::vector<HardwareEntry>  entries;
        std::wstring                error;
        int                         index = -1;



        AssertSucceeded (SlotCards::SetCard (entries, "Apple2e", 7, kpszAppleScsiCardDevice, {}, error));
        index = SlotCards::FindSlot (entries, 7);
        Assert::AreEqual (0, index);
        Assert::AreEqual ((size_t) 7, entries[0].ports.size());
        Assert::AreEqual (std::string (kpszHd20scDevice), entries[0].ports[6]);
        Assert::AreEqual (std::string ("Slot 7: Apple II SCSI Card"), entries[0].displayName);

        AssertSucceeded (SlotCards::SetCard (entries, "Apple2e", 5, kpszLironCardDevice, {}, error));
        Assert::AreEqual (std::string (kpszUniDisk35Device), entries[1].ports[0]);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED), SlotCards::SetCard (entries, "Apple2Plus", 4, kpszApple35CardDevice, {}, error));
        Assert::IsTrue (error.find (L"works in") != std::wstring::npos);
    }


    TEST_METHOD (SetCard_SiderHasTwoPortsAndSuggestsSlot7)
    {
        std::vector<HardwareEntry>  entries;
        std::wstring                error;
        const BlockCardSpec       * spec = BlockDeviceCatalog::FindCard (kpszSiderCardDevice);



        Assert::IsNotNull (spec);
        Assert::AreEqual (2, spec->portCount, L"one card runs two drives");
        Assert::AreEqual (std::string (kpszSider20Device), std::string (spec->drives[0]), L"the 20 MB drive is the default");
        Assert::AreEqual (std::string (kpszSider10Device), std::string (spec->drives[1]));

        AssertSucceeded (SlotCards::SetCard (entries, "Apple2eEnhanced", 7, kpszSiderCardDevice, {}, error));
        Assert::AreEqual (std::string ("Slot 7: Sider host adapter"), entries[0].displayName);
        Assert::AreEqual (std::string (kpszSider20Device), entries[0].ports[0]);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED), SlotCards::SetCard (entries, "Apple2c", 7, kpszSiderCardDevice, {}, error), L"the //c has no slots");
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED), SlotCards::SetCard (entries, "Apple2cPlus", 7, kpszSiderCardDevice, {}, error), L"the //c Plus has no slots");
    }


    //  THE SIDER IS OFFERED ON THE MACHINES WITH SLOTS, with a 10 MB and a
    //  20 MB drive.
    TEST_METHOD (Choices_SiderOnMachinesWithSlots)
    {
        const BlockDriveSpec  * tenMb    = BlockDeviceCatalog::FindDrive (kpszSider10Device);
        const BlockDriveSpec  * twentyMb = BlockDeviceCatalog::FindDrive (kpszSider20Device);



        for (const char * machine : { "Apple2", "Apple2Plus", "Apple2e", "Apple2eEnhanced" })
        {
            for (const SlotCardChoice & choice : SlotCards::GetChoices (machine, {}))
            {
                if (choice.device == kpszSiderCardDevice)
                {
                    Assert::IsTrue (choice.allowed, TextEncoding::NarrowToWide (machine).c_str());
                }
            }
        }

        Assert::IsNotNull (tenMb);
        Assert::IsNotNull (twentyMb);
        Assert::AreEqual (std::string ("Sider 10 MB"), std::string (tenMb->label));
        Assert::AreEqual (std::string ("Sider 20 MB"), std::string (twentyMb->label));
        Assert::AreEqual ((uint32_t) (10'027'008 / 512), tenMb->maxBlocks);
        Assert::AreEqual ((uint32_t) (20'054'016 / 512), twentyMb->maxBlocks);
    }


    //  "CREATE BLANK IMAGE" MAKES ZEROS OF THE MODEL'S SIZE, saved as .sider.
    TEST_METHOD (BlankImage_ZerosOfTheModelsSize)
    {
        std::vector<Byte>  image;



        AssertSucceeded (SlotCards::MakeBlankImage (kpszSider10Device, image));
        Assert::AreEqual ((size_t) 10'027'008, image.size());
        Assert::IsTrue   (std::all_of (image.begin(), image.end(), [] (Byte b) { return b == 0; }));

        AssertSucceeded (SlotCards::MakeBlankImage (kpszSider20Device, image));
        Assert::AreEqual ((size_t) 20'054'016, image.size());

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), SlotCards::MakeBlankImage ("disk-ii-drive", image));
        Assert::IsTrue   (image.empty());

        Assert::AreEqual (std::string (".sider"), std::string (SlotCards::GetBlankImageExtension (kpszSider20Device)));
        Assert::AreEqual (std::string (".hdv"),   std::string (SlotCards::GetBlankImageExtension (kpszHd20scDevice)));
    }


    TEST_METHOD (Chain_LimitAndRemove)
    {
        std::vector<HardwareEntry>  entries;
        std::wstring                error;



        AssertSucceeded (SlotCards::SetCard (entries, "Apple2e", 5, kpszLironCardDevice, {}, error));

        for (int i = 0; i < 3; i++)
        {
            AssertSucceeded (SlotCards::AddChainDrive (entries, 0, error));
        }

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_TOO_MANY_NAMES), SlotCards::AddChainDrive (entries, 0, error));
        Assert::IsTrue (error.find (L"at most 4") != std::wstring::npos, error.c_str());

        AssertSucceeded (SlotCards::RemoveChainDrive (entries, 0, 1));
        Assert::AreEqual ((size_t) 3, entries[0].ports.size());

        AssertSucceeded (SlotCards::AddChainDrive (entries, 0, error));
        Assert::AreEqual ((size_t) 4, entries[0].ports.size(), L"a removed drive's place can be filled again");
    }


    //  Each edit is written to the machine's file and takes a reset: a card
    //  put in an empty slot, a card replaced, an image attached, and a card
    //  taken out.
    TEST_METHOD (Edits_AreSavedAndTakeAReset)
    {
        SettingsPanelState      st;
        SettingsRecordingSink   sink;
        JsonValue               machine = Parse (kMachineJson);
        JsonValue               out;
        std::wstring            error;
        std::string             text;
        int                     liron   = -1;



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        Assert::IsTrue (st.IsSlotFilled (4));
        Assert::IsFalse (st.IsSlotFilled (5));

        AssertSucceeded (st.SetSlotCard (5, kpszLironCardDevice, error));
        liron = SlotCards::FindSlot (st.GetHardware(), 5);
        AssertSucceeded (st.SetPortImage ((size_t) liron, 0, "C:/disks/800k.po"));
        AssertSucceeded (st.SetSlotCard (4, kpszProFileCardDevice, error));
        AssertSucceeded (st.SetSlotCard (6, "", error));
        Assert::IsTrue (st.RequiresReset());

        st.Apply (sink, out);
        text = Write (out);

        Assert::AreEqual (1, sink.queuedResetCount);
        Assert::IsTrue (text.find (R"("slot":5,"device":"liron-card")") != std::string::npos, L"the new card");
        Assert::IsTrue (text.find (R"("image":"C:/disks/800k.po")") != std::string::npos, L"its image");
        Assert::IsTrue (text.find (R"("device":"profile-card")") != std::string::npos, L"the replacing card");
        Assert::IsTrue (text.find ("mockingboard-c") == std::string::npos, L"the replaced card is gone");
        Assert::IsTrue (text.find ("disk-ii") == std::string::npos, L"the card taken out is gone");
        Assert::IsTrue (text.find ("Disk2.rom") == std::string::npos, L"with its firmware");
    }


    //  The machine's stock cards are offered, and one put in another slot
    //  keeps its ROM and drives.
    TEST_METHOD (StockCard_MovedKeepsItsRomAndDrives)
    {
        SettingsPanelState           st;
        SettingsRecordingSink        sink;
        JsonValue                    machine = Parse (kMachineJson);
        JsonValue                    out;
        std::wstring                 error;
        std::string                  text;
        std::vector<SlotCardChoice>  choices;



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        choices = st.GetCardChoices();

        Assert::IsTrue (std::any_of (choices.begin(), choices.end(), [] (const SlotCardChoice & c) { return c.device == "mockingboard-c"; }));
        Assert::IsTrue (std::any_of (choices.begin(), choices.end(), [] (const SlotCardChoice & c) { return c.device == "disk-ii"; }));

        // Grouped: the memory expansion card under Memory, the Mockingboards
        // under Sound, then the Disk ][ under Storage.
        Assert::AreEqual (std::wstring (L"Memory"),                choices[1].label);
        Assert::AreEqual (std::string (kpszMemoryExpansionDevice), choices[2].device);
        Assert::AreEqual (std::wstring (L"Sound"),                 choices[3].label);
        Assert::AreEqual (std::string ("mockingboard-c"),          choices[4].device);
        Assert::AreEqual (std::string ("mockingboard"),            choices[5].device);
        Assert::AreEqual (std::wstring (L"Storage"),               choices[6].label);
        Assert::AreEqual (std::string ("disk-ii"),                 choices[7].device);

        AssertSucceeded (st.SetSlotCard (4, "disk-ii", error));
        st.Apply (sink, out);
        text = Write (out);

        Assert::IsTrue (text.find (R"("slot":4,"device":"disk-ii","rom":"Disk2.rom")") != std::string::npos, L"the moved card's ROM");
        Assert::IsTrue (text.find (R"("ports":["disk-ii-drive","disk-ii-drive"])") != std::string::npos, L"its drives");
    }


    //  Saves the edits as changes to the machine, and loads them again.
    static void SaveAndReload (const SettingsPanelState & edited, SettingsPanelState & outReloaded, const char * shipped = kMachineJson)
    {
        JsonValue  machine = Parse (shipped);
        JsonValue  saved   = UserConfigStore::DiffJson (edited.BuildCurrentJson(), machine);



        AssertSucceeded (outReloaded.LoadFromMachine ("Apple2e", machine, UserConfigStore::MergeJson (machine, saved)));
    }


    TEST_METHOD (EmptiedSlots_AreEmptyWhenReloaded)
    {
        SettingsPanelState  st;
        SettingsPanelState  reloaded;
        SettingsPanelState  refilled;
        JsonValue           machine = Parse (kMachineJson);
        std::wstring        error;



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        AssertSucceeded (st.SetSlotCard (4, "", error));
        AssertSucceeded (st.SetSlotCard (6, "", error));
        SaveAndReload (st, reloaded);

        Assert::AreEqual (std::wstring (L"Slot 4: Empty"), SlotsPage::MakeSlotLabel (reloaded.GetHardware(), 4));
        Assert::AreEqual (std::wstring (L"Slot 6: Empty"), SlotsPage::MakeSlotLabel (reloaded.GetHardware(), 6));

        // The card can be put back.
        AssertSucceeded (reloaded.SetSlotCard (6, "disk-ii", error));
        SaveAndReload (reloaded, refilled);

        Assert::AreEqual (std::wstring (L"Slot 4: Empty"),   SlotsPage::MakeSlotLabel (refilled.GetHardware(), 4));
        Assert::AreEqual (std::wstring (L"Slot 6: Disk ]["), SlotsPage::MakeSlotLabel (refilled.GetHardware(), 6));
    }


    TEST_METHOD (CardMovedToAFilledSlot_IsThereWhenReloaded)
    {
        SettingsPanelState  st;
        SettingsPanelState  reloaded;
        JsonValue           machine = Parse (kMachineJson);
        std::wstring        error;



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        AssertSucceeded (st.SetSlotCard (4, "disk-ii", error));
        AssertSucceeded (st.SetSlotCard (6, "", error));
        SaveAndReload (st, reloaded);

        Assert::AreEqual (std::wstring (L"Slot 4: Disk ]["), SlotsPage::MakeSlotLabel (reloaded.GetHardware(), 4));
        Assert::AreEqual (std::wstring (L"Slot 6: Empty"),   SlotsPage::MakeSlotLabel (reloaded.GetHardware(), 6));
    }


    //  A Uthernet II's and a Super Serial Card's settings go with the card.
    TEST_METHOD (MovedCards_KeepTheirSettingsWhenReloaded)
    {
        static constexpr const char *  kShipped = R"JSON({
            "$cassoMachineVersion": 1,
            "name": "Apple //e",
            "slots": [
                { "slot": 2, "device": "super-serial-card", "firmware": "341-0065-A.bin", "ports": [ "" ],
                  "switches": { "sw1": "1110110", "sw2": "1101101" } },
                { "slot": 3, "device": "uthernet2", "enabled": false }
            ]
        })JSON";

        SettingsPanelState  st;
        SettingsPanelState  reloaded;
        JsonValue           machine = Parse (kShipped);
        std::wstring        error;
        int                 serial  = -1;
        int                 network = -1;



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        AssertSucceeded (st.SetSlotCard (2, "", error));
        AssertSucceeded (st.SetSlotCard (1, kpszSuperSerialCardDevice, error));
        AssertSucceeded (st.SetSlotCard (5, SettingsPanelState::kpszNetworkCardDevice, error));
        AssertSucceeded (st.SetSerialCardSwitches (1, "0110110", "0101101"));
        st.SetNetworkLanAccess (true);
        SaveAndReload (st, reloaded, kShipped);

        serial  = SlotCards::FindSlot (reloaded.GetHardware(), 1);
        network = SlotCards::FindSlot (reloaded.GetHardware(), 5);
        Assert::IsTrue (serial >= 0 && network >= 0);
        Assert::AreEqual (std::string ("0110110"), reloaded.GetHardware()[(size_t) serial].switchesSw1);
        Assert::AreEqual (std::string ("0101101"), reloaded.GetHardware()[(size_t) serial].switchesSw2);
        Assert::IsTrue   (st.GetHardware()[(size_t) SlotCards::FindSlot (st.GetHardware(), 5)].network
                          == reloaded.GetHardware()[(size_t) network].network, L"the MAC address and LAN access");
    }


    //  The Mockingboard A replaces the stock Mockingboard C, and is saved.
    TEST_METHOD (MockingboardA_IsInItsSlotWhenReloaded)
    {
        SettingsPanelState  st;
        SettingsPanelState  reloaded;
        JsonValue           machine = Parse (kMachineJson);
        std::wstring        error;



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        AssertSucceeded (st.SetSlotCard (4, "mockingboard", error));
        SaveAndReload (st, reloaded);

        Assert::AreEqual (std::wstring (L"Slot 4: Mockingboard A (sound)"), SlotsPage::MakeSlotLabel (reloaded.GetHardware(), 4));
    }


    //  THE CLOCK CARD IS OFFERED ON EVERY MACHINE WITH SLOTS, though no stock
    //  config lists it, and it is saved with only its slot and device. ProDOS
    //  looks for it in every slot, so only a //e's slot 3 gets a warning.
    TEST_METHOD (ClockCard_OfferedAndSaved)
    {
        SettingsPanelState           st;
        SettingsRecordingSink        sink;
        JsonValue                    machine = Parse (kMachineJson);
        JsonValue                    out;
        std::wstring                 error;
        std::vector<SlotCardChoice>  choices;
        int                          index   = -1;



        AssertSucceeded (st.LoadFromMachine ("Apple2Plus", machine, machine));
        choices = st.GetCardChoices();

        Assert::AreEqual (std::wstring (L"Other"),              choices[choices.size() - 3].label);
        Assert::AreEqual (std::wstring (L"ThunderClock card"),  choices.back().label);
        Assert::AreEqual (std::string (kpszThunderClockDevice), choices.back().device);
        Assert::IsTrue   (choices.back().allowed);

        AssertSucceeded (st.SetSlotCard (7, kpszThunderClockDevice, error));
        index = SlotCards::FindSlot (st.GetHardware(), 7);
        Assert::AreEqual (std::string ("Slot 7: ThunderClock card"), st.GetHardware()[(size_t) index].displayName);
        Assert::IsTrue   (st.GetSlotAdvice (7).text.empty());
        Assert::IsTrue   (st.RequiresReset());

        st.Apply (sink, out);
        Assert::IsTrue (Write (out).find (R"("slot":7,"device":"thunderclock")") != std::string::npos);

        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        AssertSucceeded (st.SetSlotCard (3, kpszThunderClockDevice, error));
        Assert::IsTrue (st.GetSlotAdvice (3).level == SlotAdvice::Level::Warning);
    }


    //  A card away from the slots software expects gets a note, and a card
    //  with a ROM in a //e's slot 3 gets a warning.
    TEST_METHOD (Advice_PreferredSlotsAndSlot3)
    {
        HardwareEntry  disk;
        HardwareEntry  board;
        HardwareEntry  printer;
        SlotAdvice     advice;



        disk.kind        = HardwareEntryKind::Slot;
        disk.type        = "disk-ii";
        disk.displayName = "Slot 6: Disk ][";
        disk.rom         = "Disk2.rom";
        disk.slot        = 6;
        Assert::IsTrue (SlotCards::GetSlotAdvice ("Apple2e", disk).text.empty());

        disk.slot = 4;
        advice    = SlotCards::GetSlotAdvice ("Apple2e", disk);
        Assert::IsTrue (advice.level == SlotAdvice::Level::Info);
        Assert::IsTrue (advice.text.find (L"slot 6 or 5") != std::wstring::npos, advice.text.c_str());

        disk.slot = 3;
        Assert::IsTrue (SlotCards::GetSlotAdvice ("Apple2eEnhanced", disk).level == SlotAdvice::Level::Warning);
        Assert::IsTrue (SlotCards::GetSlotAdvice ("Apple2Plus", disk).level == SlotAdvice::Level::Info, L"a ][+ has no 80-column firmware");

        board.kind        = HardwareEntryKind::Slot;
        board.type        = "mockingboard-c";
        board.displayName = "Slot 3: Mockingboard C";
        board.slot        = 3;
        advice            = SlotCards::GetSlotAdvice ("Apple2e", board);
        Assert::IsTrue (advice.level == SlotAdvice::Level::Info, L"a card without a ROM works in slot 3");
        Assert::IsTrue (advice.text.find (L"slot 4 or 5") != std::wstring::npos, advice.text.c_str());

        printer.kind        = HardwareEntryKind::Slot;
        printer.type        = "parallel-printer";
        printer.displayName = "Slot 3: Parallel printer card";
        printer.slot        = 3;
        Assert::IsTrue (SlotCards::GetSlotAdvice ("Apple2e", printer).level == SlotAdvice::Level::Warning, L"the printer card has a built-in ROM");
        Assert::IsTrue (SlotCards::GetSlotAdvice ("Apple2Plus", printer).level == SlotAdvice::Level::Info);
    }


    //  Every slot is listed with its card, and an empty slot as empty.
    TEST_METHOD (Page_ListsEverySlotWithItsCard)
    {
        SettingsPanelState  st;
        JsonValue           machine = Parse (kMachineJson);



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));

        Assert::AreEqual (std::wstring (L"Slot 1: Empty"),  SlotsPage::MakeSlotLabel (st.GetHardware(), 1));
        Assert::AreEqual (std::wstring (L"Slot 6: Disk ]["), SlotsPage::MakeSlotLabel (st.GetHardware(), 6));
        Assert::IsTrue   (SlotsPage::MakeSlotLabel (st.GetHardware(), 4).starts_with (L"Slot 4: Mockingboard"));
    }


    //  A card chosen for a filled slot replaces the card in it at once, and
    //  is reported, so its firmware download can be offered.
    TEST_METHOD (Page_ReplacesACardAtOnce)
    {
        SettingsPanelState  st;
        SlotsPage           page;
        JsonValue           machine = Parse (kMachineJson);
        int                 profile = -1;
        std::string         chosen;



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        page.SetState (&st);
        page.SetOnCardChosen ([&chosen] (const std::string & device) { chosen = device; });
        page.SelectSlot (4);

        for (size_t i = 0; i < page.GetCardDropdown().GetItems().size(); i++)
        {
            if (page.GetCardDropdown().GetItems()[i] == L"ProFile interface card")
            {
                profile = (int) i;
            }
        }

        Assert::IsTrue (profile >= 0);

        page.ChooseCard (profile);
        Assert::AreEqual (std::string (kpszProFileCardDevice), st.GetHardware()[(size_t) SlotCards::FindSlot (st.GetHardware(), 4)].type);
        Assert::AreEqual (std::string (kpszProFileCardDevice), chosen);
        Assert::IsTrue   (st.RequiresReset());
    }


    //  An error in the serial card's options is found while another slot is
    //  selected, and moving to it selects the card's slot. It has no effect
    //  once the card is out of its slot.
    TEST_METHOD (Page_FindsAnErrorInTheSerialCardsOptions)
    {
        constexpr int          kSerialSlot    = 2;
        SettingsPanelState     st;
        SlotsPage              page;
        JsonValue              machine        = Parse (R"JSON({
            "$cassoMachineVersion": 1,
            "name": "Apple //e",
            "internalDevices": [ { "type": "keyboard" } ],
            "slots": [ { "slot": 2, "device": "super-serial-card", "firmware": "SSC.rom" } ]
        })JSON");
        SerialAttachmentView  & view           = page.GetSerialPage().GetAttachment();
        IDxuiControl          * focused        = nullptr;



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        AssertSucceeded (st.SetSerialAttachment (SerialPortId::Card, { "tcp:1977", "" }, kSerialSlot));
        page.SetState (&st);
        page.SetOnFocusRequest ([&focused] (IDxuiControl * control) { focused = control; });
        page.SelectSlot (kSerialSlot);
        Assert::IsFalse (page.HasSerialError());

        view.GetPortInput().SetFocused (true);
        view.GetPortInput().OnChar     (L'x');
        Assert::IsTrue (page.HasSerialError());

        page.SelectSlot (kSerialSlot + 1);
        Assert::IsTrue (page.HasSerialError());

        page.FocusSerialError();
        Assert::AreEqual (kSerialSlot, page.GetSelectedSlot());
        Assert::IsTrue   (page.HasSerialError(), L"the text to correct is there");
        Assert::IsTrue   (focused == &view.GetPortInput());

        page.ChooseCard (0);
        Assert::IsFalse  (page.HasSerialError(), L"the slot is empty");
    }


    //  The page needs the height of the tallest options in the machine, with
    //  any slot selected, and the panel fills a taller page.
    TEST_METHOD (Page_NeedsTheHeightOfItsTallestCard)
    {
        constexpr int       kSerialSlot = 2;
        constexpr int       kPageBottom = 2000;
        constexpr int       kPadPx      = 16;
        SettingsPanelState  st;
        SlotsPage           page;
        DxuiDpiScaler       scaler;
        JsonValue           machine     = Parse (kMachineJson);
        JsonValue           withSerial  = Parse (R"JSON({
            "$cassoMachineVersion": 1,
            "name": "Apple //e",
            "slots": [ { "slot": 2, "device": "super-serial-card" } ]
        })JSON");
        int                 bare        = 0;
        int                 serial      = 0;



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        page.SetState (&st);
        page.Layout   ({ 0, 0, 780, kPageBottom }, scaler);
        bare = page.GetContentHeightPx();

        AssertSucceeded (st.LoadFromMachine ("Apple2e", withSerial, withSerial));
        page.Rebuild();
        serial = page.GetContentHeightPx();
        Assert::IsTrue   (serial > bare, L"the serial card has the tallest options");
        Assert::IsTrue   (serial < kPageBottom);
        Assert::AreEqual (kPageBottom - kPadPx, (int) page.GetPanelRect().bottom);

        for (int slot = SlotsPage::kFirstSlot; slot <= SlotsPage::kLastSlot; slot++)
        {
            page.SelectSlot (slot);
            Assert::AreEqual (serial, page.GetContentHeightPx(), std::format (L"slot {}", slot).c_str());
        }

        AssertSucceeded (st.SetSerialAttachment (SerialPortId::Card, SerialAttachmentChoice { "modem", {} }, kSerialSlot));
        page.Rebuild();
        Assert::IsTrue (page.GetContentHeightPx() > serial, L"a modem has more options");

        page.Layout ({ 0, 0, 780, 100 }, scaler);
        Assert::AreEqual ((int) page.GetPanelRect().bottom + kPadPx, page.GetContentHeightPx(), L"a short page is as tall as its options");
    }

    //  A slot whose running card differs from settings lists the running
    //  card until a card is picked for it; then it lists the card picked.
    TEST_METHOD (Page_ListsTheCardPickedForASlotWithARunningCard)
    {
        SettingsPanelState  st;
        SlotsPage           page;
        JsonValue           machine = Parse (kMachineJson);
        int                 profile = -1;



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        page.SetState (&st);
        page.SetRunningCardChanges ("Apple2e", L"Apple //e", { { "Slot 4", "Empty", "Mockingboard A (sound)" } });
        page.SelectSlot (4);

        Assert::AreNotEqual (std::wstring (L"ProFile interface card"), page.GetCardDropdown().GetItems()[(size_t) page.GetCardDropdown().GetSelectedIndex()]);

        for (size_t i = 0; i < page.GetCardDropdown().GetItems().size(); i++)
        {
            if (page.GetCardDropdown().GetItems()[i] == L"ProFile interface card")
            {
                profile = (int) i;
            }
        }

        Assert::IsTrue (profile >= 0);
        page.ChooseCard (profile);

        Assert::AreEqual (std::wstring (L"ProFile interface card"), page.GetCardDropdown().GetItems()[(size_t) page.GetCardDropdown().GetSelectedIndex()]);
    }


    //  A chain card has a number of drives connected, from none to its
    //  limit.
    TEST_METHOD (Page_SetsHowManyDrivesAChainHas)
    {
        SettingsPanelState  st;
        SlotsPage           page;
        JsonValue           machine = Parse (kMachineJson);
        std::wstring        error;
        int                 liron   = -1;



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        AssertSucceeded (st.SetSlotCard (5, kpszLironCardDevice, error));
        liron = SlotCards::FindSlot (st.GetHardware(), 5);

        page.SetState (&st);
        page.SelectSlot (5);
        Assert::AreEqual ((size_t) 5, page.GetCountDropdown().GetItems().size(), L"none to four drives");
        Assert::AreEqual (1, page.GetCountDropdown().GetSelectedIndex());

        page.ChooseDriveCount (3);
        Assert::AreEqual ((size_t) 3, st.GetHardware()[(size_t) liron].ports.size());

        page.ChooseDriveCount (0);
        Assert::IsTrue (st.GetHardware()[(size_t) liron].ports.empty());
        Assert::IsTrue (st.RequiresReset());
    }


    //  A memory expansion card has a size, saved with its slot, whether or
    //  not the document lists the slot. A size that isn't offered becomes the
    //  nearest smaller one.
    TEST_METHOD (Page_ChoosesAMemorySize)
    {
        for (int slot : { 4, 7 })
        {
            SettingsPanelState  st;
            SettingsPanelState  reloaded;
            SlotsPage           page;
            JsonValue           machine = Parse (kMachineJson);
            JsonValue           saved;
            std::wstring        error;
            int                 entry   = -1;



            AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
            AssertSucceeded (st.SetSlotCard (slot, kpszMemoryExpansionDevice, error));
            Assert::IsTrue (st.RequiresReset());
            entry = SlotCards::FindSlot (st.GetHardware(), slot);
            Assert::AreEqual (1024, st.GetHardware()[(size_t) entry].memoryKB);

            page.SetState (&st);
            page.SelectSlot (slot);
            Assert::AreEqual ((size_t) 6, page.GetCountDropdown().GetItems().size());
            Assert::AreEqual (std::wstring (L"256 KB"), page.GetCountDropdown().GetItems().front());
            Assert::AreEqual (std::wstring (L"8 MB"),   page.GetCountDropdown().GetItems().back());
            Assert::AreEqual (3, page.GetCountDropdown().GetSelectedIndex());

            page.ChooseDriveCount (4);
            Assert::AreEqual (4096, st.GetHardware()[(size_t) entry].memoryKB);

            saved = st.BuildCurrentJson();
            Assert::IsTrue (Write (saved).find (R"("memoryKB":4096)") != std::string::npos);

            AssertSucceeded (reloaded.LoadFromMachine ("Apple2e", saved, saved));
            entry = SlotCards::FindSlot (reloaded.GetHardware(), slot);
            Assert::AreEqual (4096, reloaded.GetHardware()[(size_t) entry].memoryKB);
            Assert::IsFalse (reloaded.IsDirty());

            AssertSucceeded (reloaded.SetCardMemoryKB ((size_t) entry, 512));
            Assert::IsTrue (reloaded.IsDirty());
            Assert::IsTrue (reloaded.RequiresReset());

            AssertSucceeded (reloaded.SetSlotCard (slot, "", error));
            Assert::IsTrue (Write (reloaded.BuildCurrentJson()).find ("memoryKB") == std::string::npos);
        }
    }


    //  Each SCSI ID takes a kind of drive, or none.
    TEST_METHOD (Page_ChoosesADriveForEachScsiId)
    {
        SettingsPanelState  st;
        SlotsPage           page;
        JsonValue           machine = Parse (kMachineJson);
        std::wstring        error;
        int                 scsi    = -1;



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        AssertSucceeded (st.SetSlotCard (7, kpszAppleScsiCardDevice, error));
        scsi = SlotCards::FindSlot (st.GetHardware(), 7);

        page.SetState (&st);
        page.SelectSlot (7);
        Assert::AreEqual ((size_t) 7, page.GetPortRowCount());
        Assert::AreEqual (1, page.GetFirmwareChoice().GetSelected(), L"Apple's ROM");

        page.SetAppleFirmware (false);
        Assert::IsTrue   (st.GetHardware()[(size_t) scsi].cassoFirmware);
        Assert::AreEqual (0, page.GetFirmwareChoice().GetSelected(), L"Casso's fast firmware");
        Assert::AreEqual (1, page.GetPortDropdown (6).GetSelectedIndex(), L"the HD20SC is at ID 6");
        Assert::AreEqual (0, page.GetPortDropdown (2).GetSelectedIndex());

        page.ChoosePortDrive (2, 1);
        Assert::AreEqual (std::string (kpszHd20scDevice), st.GetHardware()[(size_t) scsi].ports[2]);

        page.ChoosePortDrive (6, 0);
        Assert::IsTrue (st.GetHardware()[(size_t) scsi].ports[6].empty());
    }


    //  A card the machine can't host isn't put in a slot; the prompt lists
    //  the machines that can.
    TEST_METHOD (Page_BlockedCardShowsItsHosts)
    {
        SettingsPanelState  st;
        SlotsPage           page;
        JsonValue           machine = Parse (kMachineJson);



        AssertSucceeded (st.LoadFromMachine ("Apple2Plus", machine, machine));
        page.SetState (&st);
        page.SelectSlot (5);

        for (size_t i = 0; i < page.GetCardDropdown().GetItems().size(); i++)
        {
            if (!page.GetCardDropdown().IsItemEnabled ((int) i))
            {
                page.ChooseCard ((int) i);
                Assert::IsFalse (st.IsSlotFilled (5));
                Assert::IsTrue (page.GetStoragePrompt().find (L"works in") != std::wstring::npos, page.GetStoragePrompt().c_str());
                return;
            }
        }

        Assert::Fail (L"a card the ][+ can't host");
    }


    //  Every slot's dropdown is a tab stop. Focus on one selects its slot,
    //  and Down opens it.
    TEST_METHOD (Page_FocusOnASlotSelectsIt)
    {
        SettingsPanelState  st;
        SlotsPage           page;
        JsonValue           machine = Parse (kMachineJson);



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        page.SetState (&st);
        page.SelectSlot (4);

        for (int slot = SlotsPage::kFirstSlot; slot <= SlotsPage::kLastSlot; slot++)
        {
            Assert::AreEqual (IDxuiControl::kTabIndexGeometry, page.GetSlotDropdown (slot).GetTabIndex());
        }

        page.GetSlotDropdown (6).OnFocusChanged (true);
        Assert::AreEqual (6, page.GetSelectedSlot());

        Assert::IsTrue (page.GetSlotDropdown (6).HandleKey (VK_DOWN));
        Assert::IsTrue (page.GetSlotDropdown (6).IsOpen());
    }


    //  Both //e models have a row for the auxiliary slot, after slot 7. The
    //  row is a tab stop, a RamWorks picked in it has a size, and either change
    //  takes a restart.
    TEST_METHOD (Page_AuxiliarySlotTakesItsCards)
    {
        JsonValue  machine = Parse (kMachineJson);



        for (const char * machineId : { "Apple2e", "Apple2eEnhanced" })
        {
            SettingsPanelState  st;
            SettingsPanelState  reloaded;
            SlotsPage           page;
            DxuiDpiScaler       scaler;
            JsonValue           saved;
            DxuiComboBox      & box    = page.GetSlotDropdown (SlotsPage::kAuxSlot);
            DxuiComboBox      & memory = page.GetCountDropdown();

            AssertSucceeded (st.LoadFromMachine (machineId, machine, machine));
            page.SetState (&st);
            page.Layout   (RECT { 0, 0, 760, 700 }, scaler);

            Assert::IsTrue   (box.IsVisible());
            Assert::AreEqual (IDxuiControl::kTabIndexGeometry, box.GetTabIndex());
            Assert::IsTrue   (box.GetBounds().top >= page.GetSlotDropdown (SlotsPage::kLastSlot).GetBounds().bottom, L"below slot 7");
            Assert::AreEqual (std::wstring (L"Extended 80-column card"), box.GetItems()[(size_t) box.GetSelectedIndex()]);

            box.OnFocusChanged (true);
            Assert::AreEqual ((int) SlotsPage::kAuxSlot, page.GetSelectedSlot());
            Assert::IsTrue   (page.GetPromptText().find (L"main board") != std::wstring::npos, page.GetPromptText().c_str());
            Assert::IsFalse  (memory.IsVisible(), L"Apple's card has one size");

            page.ChooseCard (1);
            Assert::AreEqual (std::string (kpszPremiumSoftCard), st.GetPrefs().auxCard);
            Assert::AreEqual (0, st.GetPrefs().auxMemoryKB);
            Assert::IsTrue   (st.RequiresReset());
            Assert::AreEqual (std::wstring (L"Microsoft Premium SoftCard IIe (Z-80)"), box.GetItems()[(size_t) box.GetSelectedIndex()]);
            Assert::IsTrue   (page.GetPromptText().find (L"CP/M") != std::wstring::npos, page.GetPromptText().c_str());
            Assert::IsFalse  (memory.IsVisible(), L"the SoftCard has one size");

            page.ChooseCard (2);
            Assert::AreEqual (std::string (kpszRamWorksDevice), st.GetPrefs().auxCard);
            Assert::AreEqual (1024, st.GetPrefs().auxMemoryKB);
            Assert::IsTrue   (st.RequiresReset());
            Assert::IsTrue   (page.GetPromptText().find (L"RamWorks III adds") != std::wstring::npos, page.GetPromptText().c_str());
            Assert::AreEqual (std::wstring (L"RamWorks III"), box.GetItems()[(size_t) box.GetSelectedIndex()]);
            Assert::IsTrue   (memory.IsVisible());
            Assert::IsTrue   (memory.GetItems() == std::vector<std::wstring> { L"256 KB", L"512 KB", L"1 MB", L"1.5 MB", L"3 MB" });
            Assert::AreEqual (std::wstring (L"1 MB"), memory.GetItems()[(size_t) memory.GetSelectedIndex()]);
            Assert::AreEqual (IDxuiControl::kTabIndexGeometry, memory.GetTabIndex());

            page.ChooseDriveCount (4);
            Assert::AreEqual (3072, st.GetPrefs().auxMemoryKB);

            page.ChooseCard (2);
            Assert::AreEqual (3072, st.GetPrefs().auxMemoryKB, L"picking the same card doesn't change its size");
            Assert::AreEqual (std::wstring (L"64K RAM + 3 MB RamWorks card in the auxiliary slot (3,136K total)"), st.GetRamSummary());

            saved = st.BuildCurrentJson();
            AssertSucceeded  (reloaded.LoadFromMachine (machineId, machine, saved));
            Assert::AreEqual (std::string (kpszRamWorksDevice), reloaded.GetPrefs().auxCard);
            Assert::AreEqual (3072, reloaded.GetPrefs().auxMemoryKB);
            Assert::IsFalse  (reloaded.RequiresReset());

            reloaded.SetAuxMemoryKB (512);
            Assert::IsTrue   (reloaded.RequiresReset(), L"a new size takes a restart");

            page.ChooseCard (0);
            Assert::IsTrue   (st.GetPrefs().auxCard.empty());
            Assert::AreEqual (std::wstring (L"128K RAM"), st.GetRamSummary());
            Assert::IsFalse  (st.RequiresReset());
            Assert::IsTrue   (Write (st.BuildCurrentJson()).find ("aux") == std::string::npos, L"Apple's card isn't written");
        }
    }


    //  A machine picked while the auxiliary slot's row is selected can have no
    //  such row. It is hidden then, and slot 1 is selected.
    TEST_METHOD (Page_AuxiliarySlotIsHiddenOnOtherMachines)
    {
        SettingsPanelState  st;
        SlotsPage           page;
        DxuiDpiScaler       scaler;
        JsonValue           machine = Parse (kMachineJson);
        int                 height  = 0;



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        page.SetState   (&st);
        page.Layout     (RECT { 0, 0, 760, 100 }, scaler);
        page.SelectSlot (SlotsPage::kAuxSlot);
        height = page.GetContentHeightPx();

        AssertSucceeded (st.LoadFromMachine ("Apple2Plus", machine, machine));
        page.Rebuild();

        Assert::IsFalse  (page.GetSlotDropdown (SlotsPage::kAuxSlot).IsVisible());
        Assert::AreEqual (1, page.GetSelectedSlot());
        Assert::IsFalse  (page.GetSlotDropdown (1).IsQuiet());
        Assert::IsTrue   (page.GetContentHeightPx() < height, L"the page is a row shorter");

        page.SelectSlot (SlotsPage::kAuxSlot);
        Assert::AreEqual ((int) SlotsPage::kLastSlot, page.GetSelectedSlot());
    }


    //  The auxiliary slot lists a running card that differs from settings,
    //  until a card is picked for it.
    TEST_METHOD (Page_AuxiliarySlotListsItsRunningCard)
    {
        SettingsPanelState  st;
        SlotsPage           page;
        JsonValue           machine = Parse (kMachineJson);
        DxuiComboBox      & box     = page.GetSlotDropdown (SlotsPage::kAuxSlot);



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        page.SetState              (&st);
        page.SetRunningCardChanges ("Apple2e", L"Apple //e", { { "Auxiliary slot", "RamWorks III (1 MB)", "Extended 80-column card" } });
        page.SelectSlot            (SlotsPage::kAuxSlot);
        Assert::IsTrue (box.GetItems()[(size_t) box.GetSelectedIndex()].starts_with (L"RamWorks III"));

        page.ChooseCard (0);
        Assert::AreEqual (std::wstring (L"Extended 80-column card"), box.GetItems()[(size_t) box.GetSelectedIndex()]);
    }


    //  A machine document with no size, with one the card wasn't sold in, or
    //  with a card Casso doesn't have.
    TEST_METHOD (TheAuxiliaryCardInADocumentIsRead)
    {
        SettingsPanelState  st;
        JsonValue           stock  = Parse (kMachineJson);
        JsonValue           noSize = Parse (R"({ "name": "Apple //e", "slots": [], "auxCard": "ramworks" })");
        JsonValue           odd    = Parse (R"({ "name": "Apple //e", "slots": [], "auxCard": "ramworks", "auxMemoryKB": 2048 })");
        JsonValue           other  = Parse (R"({ "name": "Apple //e", "slots": [], "auxCard": "another-card" })");



        AssertSucceeded  (st.LoadFromMachine ("Apple2e", stock, noSize));
        Assert::AreEqual (1024, st.GetPrefs().auxMemoryKB);

        AssertSucceeded  (st.LoadFromMachine ("Apple2e", stock, odd));
        Assert::AreEqual (1536, st.GetPrefs().auxMemoryKB);

        AssertSucceeded  (st.LoadFromMachine ("Apple2e", stock, other));
        Assert::AreEqual (0, st.GetPrefs().auxMemoryKB);
        Assert::IsTrue   (Write (st.BuildCurrentJson()).find (R"("auxCard":"another-card")") != std::string::npos, L"the document's card is saved again");

        AssertSucceeded  (st.LoadFromMachine ("Apple2c", stock, noSize));
        Assert::IsTrue   (st.GetPrefs().auxCard.empty(), L"a //c has no auxiliary slot");
    }


    //  Only the selected slot's card is drawn as a dropdown. A click on
    //  another slot's card selects that slot and focuses its dropdown
    //  without opening it.
    TEST_METHOD (Page_ClickOnAnotherSlotFocusesItsDropdown)
    {
        SettingsPanelState  st;
        SlotsPage           page;
        DxuiDpiScaler       scaler;
        DxuiMouseEvent      ev      = {};
        RECT                box     = {};
        IDxuiControl      * focus   = nullptr;
        JsonValue           machine = Parse (kMachineJson);



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        page.SetState (&st);
        page.SetOnFocusRequest ([&focus] (IDxuiControl * control) { focus = control; });
        scaler.SetDpi (96);
        page.SelectSlot (4);
        page.Layout (RECT { 0, 0, 760, 700 }, scaler);

        Assert::IsFalse (page.GetSlotDropdown (4).IsQuiet(), L"the selected slot's card is a dropdown");
        Assert::IsTrue  (page.GetSlotDropdown (6).IsQuiet(), L"another slot's card reads as text");

        box            = page.GetSlotDropdown (6).GetBounds();
        ev.kind        = DxuiMouseEventKind::Down;
        ev.button      = DxuiMouseButton::Left;
        ev.positionDip = POINT { (box.left + box.right) / 2, (box.top + box.bottom) / 2 };

        Assert::IsTrue  (page.OnMouse (ev));
        Assert::AreEqual (6, page.GetSelectedSlot());
        Assert::IsTrue  (focus == &page.GetSlotDropdown (6));
        Assert::IsFalse (page.GetSlotDropdown (6).IsOpen(), L"the first click doesn't open it");
        Assert::IsFalse (page.GetSlotDropdown (6).IsQuiet());
        Assert::IsTrue  (page.GetSlotDropdown (4).IsQuiet());

        //  A dialog window focuses the dropdown under the press before the
        //  page gets the press. That first click doesn't open it either.
        box            = page.GetSlotDropdown (5).GetBounds();
        ev.positionDip = POINT { (box.left + box.right) / 2, (box.top + box.bottom) / 2 };
        page.GetSlotDropdown (5).OnFocusChanged (true);

        Assert::IsTrue  (page.OnMouse (ev));
        Assert::AreEqual (5, page.GetSelectedSlot());
        Assert::IsFalse (page.GetSlotDropdown (5).IsOpen(), L"the first click after the window focuses it doesn't open it");
    }


    //  A card with no options says so on the right.
    TEST_METHOD (Page_CardWithNoOptionsSaysSo)
    {
        SettingsPanelState  st;
        SlotsPage           page;
        JsonValue           machine = Parse (kMachineJson);



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        page.SetState (&st);
        page.SelectSlot (4);

        Assert::IsTrue (page.GetPromptText().starts_with (L"The Mockingboard"), page.GetPromptText().c_str());
        Assert::IsTrue (page.GetPromptText().ends_with (L" has no options."));
    }


    //  A parallel card put in a slot has the printer, also when another
    //  connector has it, and its panel has the "Attached" dropdown in place
    //  of the note for a card with no options.
    TEST_METHOD (Page_ANewParallelCardHasThePrinter)
    {
        using Kind = PrinterConnection::Kind;

        SettingsPanelState  st;
        SlotsPage           page;
        JsonValue           machine = Parse (R"JSON({
            "$cassoMachineVersion": 1,
            "name": "Apple //e",
            "internalDevices": [ { "type": "keyboard" } ],
            "slots": [
                { "slot": 1, "device": "parallel-printer" },
                { "slot": 6, "device": "disk-ii", "rom": "Disk2.rom", "ports": [ "disk-ii-drive", "disk-ii-drive" ] }
            ]
        })JSON");
        DxuiDpiScaler       scaler;
        std::wstring        error;



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        AssertSucceeded (st.SetSlotCard (5, kpszParallelPrinterDevice, error));

        Assert::IsTrue (st.GetPrinterConnections() == std::vector<PrinterConnection> { { Kind::ParallelCard, 1 }, { Kind::ParallelCard, 5 } });

        page.SetState (&st);
        page.SelectSlot (5);
        page.Layout ({ 0, 0, 1000, 700 }, scaler);

        Assert::IsTrue   (page.GetPromptText().empty(), page.GetPromptText().c_str());
        Assert::IsTrue   (page.GetParallelPane().GetDropdown().IsVisible());
        Assert::AreEqual ((int) ParallelCardPane::kPrinterChoice, page.GetParallelPane().GetDropdown().GetSelectedIndex());

        page.SelectSlot (6);
        page.Layout ({ 0, 0, 1000, 700 }, scaler);
        Assert::IsFalse (page.GetParallelPane().GetDropdown().IsVisible(), L"another card's panel doesn't have it");
    }


    //  With two Super Serial Cards, the panel edits the one in the selected
    //  slot.
    TEST_METHOD (Page_TheSecondSerialCardIsTheOneEdited)
    {
        SettingsPanelState  st;
        SlotsPage           page;
        JsonValue           machine = Parse (R"JSON({
            "$cassoMachineVersion": 1,
            "name": "Apple //e",
            "internalDevices": [ { "type": "keyboard" } ],
            "slots": [
                { "slot": 2, "device": "super-serial-card", "firmware": "SSC.rom", "enabled": true },
                { "slot": 4, "device": "super-serial-card", "firmware": "SSC.rom", "enabled": true, "ports": [ "modem" ] }
            ]
        })JSON");



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        page.SetState (&st);
        page.SelectSlot (4);

        Assert::AreEqual (std::string ("modem"), page.GetSerialPage().GetAttachment().GetChoice().device);

        page.GetSerialPage().GetRestoreButton().Click();

        Assert::AreEqual (std::string(), st.GetSerialAttachment (SerialPortId::Card, 4).device);

        page.SelectSlot (2);
        Assert::AreEqual (std::string(), page.GetSerialPage().GetAttachment().GetChoice().device, L"the first card's connector");
    }


    //  A card that has the printer is no longer one of the printer's
    //  connections once it is replaced or removed.
    TEST_METHOD (ReplacingOrRemovingACardRemovesItsPrinterConnection)
    {
        using Kind = PrinterConnection::Kind;

        SettingsPanelState  st;
        JsonValue           machine = Parse (R"JSON({
            "$cassoMachineVersion": 1,
            "name": "Apple //e",
            "internalDevices": [ { "type": "keyboard" } ],
            "slots": [
                { "slot": 1, "device": "parallel-printer" },
                { "slot": 2, "device": "super-serial-card", "firmware": "SSC.rom", "enabled": true, "ports": [ "imagewriter" ] }
            ]
        })JSON");
        std::wstring        error;



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        Assert::IsTrue (st.GetPrinterConnections() == std::vector<PrinterConnection> { { Kind::ParallelCard, 1 }, { Kind::SerialCard, 2 } });

        AssertSucceeded (st.SetSlotCard (1, kpszProFileCardDevice, error));
        Assert::IsTrue (st.GetPrinterConnections() == std::vector<PrinterConnection> { { Kind::SerialCard, 2 } }, L"the parallel card was replaced");

        AssertSucceeded (st.SetSlotCard (2, "", error));
        Assert::IsTrue (st.GetPrinterConnections().empty(), L"the serial card was removed");
    }

    //  A note icon is a tab stop only from its slot's dropdown, and the
    //  dropdown leaves room after the card's name for it.
    TEST_METHOD (Page_NoteIconIsReachedFromItsDropdown)
    {
        SettingsPanelState  st;
        SlotsPage           page;
        JsonValue           machine = Parse (kMachineJson);
        std::wstring        error;



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        AssertSucceeded (st.SetSlotCard (2, "mockingboard-c", error));
        page.SetState (&st);

        Assert::IsTrue   (page.GetAdviceTip (2).IsVisible());
        Assert::IsFalse  (page.GetAdviceTip (6).IsVisible());
        Assert::AreEqual (static_cast<const void *> (&page.GetSlotDropdown (2)), static_cast<const void *> (page.GetAdviceTip (2).GetTabStopAnchor()));
    }


    //  A card picked from a slot that isn't selected goes in that slot.
    TEST_METHOD (Page_CardPickedFromAnotherSlot)
    {
        SettingsPanelState    st;
        SlotsPage             page;
        JsonValue             machine  = Parse (kMachineJson);
        DxuiComboBox        * dropdown = nullptr;



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        page.SetState (&st);
        page.SelectSlot (4);

        dropdown = &page.GetSlotDropdown (1);
        Assert::AreEqual (std::wstring (L"Empty"), dropdown->GetItems()[(size_t) dropdown->GetSelectedIndex()]);

        dropdown->SetFocused (true);
        dropdown->Open();
        Assert::IsTrue (dropdown->HandleKey (VK_DOWN));
        Assert::IsTrue (dropdown->HandleKey (VK_RETURN));

        Assert::AreEqual (1, page.GetSelectedSlot());
        Assert::IsTrue   (st.IsSlotFilled (1));
    }


    //  Slot 0 offers the Language Card on a ][+, and saving it puts the card
    //  in the machine's document.
    TEST_METHOD (Page_LanguageCardInSlotZeroOnAPlus)
    {
        SettingsPanelState  st;
        SlotsPage           page;
        JsonValue           machine   = Parse (kMachineJson);
        JsonValue           saved;
        bool                isPresent = false;



        AssertSucceeded (st.LoadFromMachine ("Apple2Plus", machine, machine));
        page.SetState (&st);
        page.SelectSlot (0);

        Assert::IsTrue  (page.GetSlotDropdown (0).IsEnabled());
        Assert::AreEqual (0, page.GetSlotDropdown (0).GetSelectedIndex(), L"Empty");

        page.ChooseCard (1);
        Assert::IsTrue (st.GetPrefs().languageCard);
        Assert::IsTrue (st.RequiresReset());

        saved = st.BuildCurrentJson();
        AssertSucceeded (saved.GetBool (kpszLanguageCardKey, isPresent));
        Assert::IsTrue (isPresent);
    }


    //  A machine that ships with the Language Card: Empty in slot 0 is in the
    //  saved changes, and the card is gone when they are loaded again.
    TEST_METHOD (Page_EmptySlotZeroIsSavedOnAMachineWithTheCard)
    {
        SettingsPanelState  st;
        SettingsPanelState  reloaded;
        SlotsPage           page;
        std::string         json      = kMachineJson;
        JsonValue           machine;
        JsonValue           saved;
        JsonValue           delta;
        bool                isPresent = true;



        json.insert (json.find ('{') + 1, "\"languageCard\": true,");
        machine = Parse (json.c_str());

        AssertSucceeded (st.LoadFromMachine ("Apple2Plus", machine, machine));
        page.SetState (&st);
        page.SelectSlot (0);

        Assert::AreEqual (1, page.GetSlotDropdown (0).GetSelectedIndex(), L"Language Card");
        Assert::IsFalse  (UserConfigStore::DiffJson (st.BuildCurrentJson(), machine).HasBool (kpszLanguageCardKey, isPresent),
                          L"the shipped card is not a change");

        page.ChooseCard (0);
        Assert::IsTrue (st.RequiresReset());

        saved = st.BuildCurrentJson();
        delta = UserConfigStore::DiffJson (saved, machine);

        AssertSucceeded (delta.GetBool (kpszLanguageCardKey, isPresent));
        Assert::IsFalse (isPresent);

        AssertSucceeded (reloaded.LoadFromMachine ("Apple2Plus", machine, UserConfigStore::MergeJson (machine, delta)));
        Assert::IsFalse (reloaded.GetPrefs().languageCard);
    }


    //  A //e's Language Card is on its main board: slot 0 shows it, and its
    //  dropdown is disabled.
    TEST_METHOD (Page_LanguageCardBuiltInOnAnE)
    {
        SettingsPanelState  st;
        SlotsPage           page;
        JsonValue           machine = Parse (kMachineJson);



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        page.SetState (&st);
        page.SelectSlot (0);

        Assert::IsFalse  (page.GetSlotDropdown (0).IsEnabled());
        Assert::AreEqual (1, page.GetSlotDropdown (0).GetSelectedIndex());
        Assert::IsTrue   (page.GetPromptText().find (L"can't be removed") != std::wstring::npos, page.GetPromptText().c_str());
    }


    //  A second Uthernet II is listed but can't be picked.
    TEST_METHOD (Page_OneUthernet)
    {
        SettingsPanelState  st;
        SlotsPage           page;
        JsonValue           machine = Parse (R"JSON({
            "$cassoMachineVersion": 1,
            "name": "Apple //e",
            "slots": [ { "slot": 3, "device": "uthernet2" } ]
        })JSON");



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        page.SetState (&st);
        page.SelectSlot (7);

        for (int i = 0; i < (int) page.GetSlotDropdown (7).GetItems().size(); i++)
        {
            if (page.GetSlotDropdown (7).GetItems()[(size_t) i].starts_with (L"Uthernet II"))
            {
                page.ChooseCard (i);
            }
        }

        Assert::IsFalse (st.IsSlotFilled (7), L"slot 7 stays empty");
        Assert::IsTrue  (page.GetPromptText().find (L"slot 3") != std::wstring::npos, page.GetPromptText().c_str());
    }


    //  Only a slot with a change has a running card that differs.
    TEST_METHOD (RunningCards_FindTheSlotsThatDiffer)
    {
        std::vector<MachineCardChange>  changes = { { "Slot 4", "Empty", "Mockingboard A (sound)" },
                                                    { "Port serial1", "Empty", "ImageWriter II" },
                                                    { "Slot 7", "Uthernet II", "Empty" } };



        Assert::AreEqual (0,  SlotsPage::FindRunningChange (changes, 4));
        Assert::AreEqual (2,  SlotsPage::FindRunningChange (changes, 7));
        Assert::AreEqual (-1, SlotsPage::FindRunningChange (changes, 1));
        Assert::AreEqual (-1, SlotsPage::FindRunningChange ({}, 4));
    }


    //  A running card's description matches its choice, with the drives on
    //  its ports and a settings difference ignored. A card turned off is an
    //  empty slot.
    TEST_METHOD (RunningCards_FindTheRunningChoice)
    {
        std::vector<SlotCardChoice>  choices = SlotCards::GetChoices ("Apple2e", {});
        int                          profile = -1;
        std::string                  name;



        for (size_t i = 0; i < choices.size(); i++)
        {
            profile = (choices[i].device == kpszProFileCardDevice) ? (int) i : profile;
        }

        Assert::IsTrue (profile >= 0);
        name = TextEncoding::WideToUtf8 (choices[(size_t) profile].label);

        Assert::AreEqual (0,       SlotsPage::FindRunningChoice (choices, "Empty"));
        Assert::AreEqual (0,       SlotsPage::FindRunningChoice (choices, name + " (turned off)"));
        Assert::AreEqual (profile, SlotsPage::FindRunningChoice (choices, name));
        Assert::AreEqual (profile, SlotsPage::FindRunningChoice (choices, name + ": ProFile"));
        Assert::AreEqual (profile, SlotsPage::FindRunningChoice (choices, name + " (different settings)"));
        Assert::AreEqual (-1,      SlotsPage::FindRunningChoice (choices, "No such card"));
    }


    //  A slot's note follows the running card's tip after a blank line,
    //  and a slot without a note has the running card's tip alone.
    TEST_METHOD (RunningCards_TipIncludesTheSlotNote)
    {
        Assert::AreEqual (std::wstring (L"Running.\n\nNote."), SlotsPage::MakeRunningSlotTip (L"Running.", L"Note."));
        Assert::AreEqual (std::wstring (L"Running."),          SlotsPage::MakeRunningSlotTip (L"Running.", L""));
    }

    //  A slot whose running card differs lists the running card, with an
    //  info tip that contains the card in settings, and the page has the
    //  infobar. Slot 4 in settings has its card.
    TEST_METHOD (Page_ListsTheRunningCardWithATip)
    {
        SettingsPanelState  st;
        SlotsPage           page;
        JsonValue           machine = Parse (kMachineJson);
        MachineCardChange   change { "Slot 4", "Empty", "Mockingboard C (sound)" };
        DxuiComboBox      * slot4   = nullptr;



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        page.SetState (&st);
        page.SetRunningCardChanges ("Apple2e", L"Apple //e", { change });
        slot4 = &page.GetSlotDropdown (4);

        Assert::AreEqual (std::wstring (L"Empty"), slot4->GetItems()[(size_t) slot4->GetSelectedIndex()]);
        Assert::IsTrue   (page.GetRunningTip (4).IsVisible());
        Assert::IsTrue   (page.GetRunningTip (4).IsFocusable(), L"the tip is a tab stop");
        Assert::AreEqual (HardwarePage::MakeRunningCardTip (change, L"Apple //e"), page.GetRunningTip (4).GetText());
        Assert::IsFalse  (page.GetRunningTip (6).IsVisible());
        Assert::IsFalse  (page.GetAdviceTip (4).IsVisible(), L"the running tip includes the note");
        Assert::IsTrue   (page.GetRunningCardsNotice().IsVisible());
        Assert::AreEqual (HardwarePage::MakeRunningCardsNotice (L"Apple //e"), page.GetRunningCardsNotice().GetText());
        Assert::IsTrue   (st.IsSlotFilled (4), L"slot 4 is filled in settings");
    }


    //  The running cards are another machine's, so the page lists the
    //  settings.
    TEST_METHOD (Page_RunningCardsHiddenForAnotherMachine)
    {
        SettingsPanelState  st;
        SlotsPage           page;
        JsonValue           machine = Parse (kMachineJson);



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        page.SetState (&st);
        page.SetRunningCardChanges ("Apple2Plus", L"Apple ][+", { { "Slot 4", "Empty", "Mockingboard C (sound)" } });

        Assert::IsFalse (page.GetRunningTip (4).IsVisible());
        Assert::IsFalse (page.GetRunningCardsNotice().IsVisible());
        Assert::IsTrue  (page.GetSlotDropdown (4).GetItems()[(size_t) page.GetSlotDropdown (4).GetSelectedIndex()].starts_with (L"Mockingboard"));
    }


    //  A second Super Serial Card is listed but can't be picked, and the
    //  card's slot has it as a choice.
    TEST_METHOD (Page_OneSuperSerialCard)
    {
        SettingsPanelState  st;
        SlotsPage           page;
        JsonValue           machine = Parse (R"JSON({
            "$cassoMachineVersion": 1,
            "name": "Apple //e",
            "slots": [ { "slot": 2, "device": "super-serial-card" } ]
        })JSON");



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        page.SetState (&st);
        page.SelectSlot (1);

        for (int i = 0; i < (int) page.GetSlotDropdown (1).GetItems().size(); i++)
        {
            if (page.GetSlotDropdown (1).GetItems()[(size_t) i].starts_with (L"Super Serial Card"))
            {
                page.ChooseCard (i);
            }
        }

        Assert::IsFalse (st.IsSlotFilled (1), L"slot 1 stays empty");
        Assert::AreEqual (std::wstring (L"Settings has options for one Super Serial Card, and it's in slot 2."), page.GetPromptText());
    }


    //  Every machine with slots offers the SoftCard, no machine starts with
    //  one, and the saved entry has only its slot and device.
    TEST_METHOD (SoftCard_OfferedAndSaved)
    {
        for (const char * machineId : { "Apple2", "Apple2Plus", "Apple2e", "Apple2eEnhanced" })
        {
            SettingsPanelState           st;
            SettingsRecordingSink        sink;
            JsonValue                    machine = Parse (kMachineJson);
            JsonValue                    out;
            std::wstring                 error;
            std::vector<SlotCardChoice>  choices;
            int                          index   = -1;



            AssertSucceeded (st.LoadFromMachine (machineId, machine, machine));
            choices = st.GetCardChoices();

            Assert::IsTrue (std::any_of (choices.begin(), choices.end(), [] (const SlotCardChoice & choice)
                                         { return choice.device == kpszSoftCardDevice && choice.allowed && choice.label == L"Microsoft SoftCard (Z-80)"; }));
            Assert::IsTrue (std::none_of (st.GetHardware().begin(), st.GetHardware().end(), [] (const HardwareEntry & entry)
                                          { return entry.type == kpszSoftCardDevice; }));

            AssertSucceeded (st.SetSlotCard (4, kpszSoftCardDevice, error));
            index = SlotCards::FindSlot (st.GetHardware(), 4);
            Assert::AreEqual (std::string ("Slot 4: Microsoft SoftCard (Z-80)"), st.GetHardware()[(size_t) index].displayName);
            Assert::IsTrue   (st.RequiresReset());

            st.Apply (sink, out);
            Assert::IsTrue (Write (out).find (R"("slot":4,"device":"softcard")") != std::string::npos);
        }
    }


    //  The machine steps one Z80, so a second SoftCard can't be picked.
    TEST_METHOD (Page_OneSoftCard)
    {
        SettingsPanelState  st;
        SlotsPage           page;
        JsonValue           machine = Parse (R"JSON({
            "$cassoMachineVersion": 1,
            "name": "Apple //e",
            "slots": [ { "slot": 4, "device": "softcard" } ]
        })JSON");



        AssertSucceeded (st.LoadFromMachine ("Apple2e", machine, machine));
        page.SetState (&st);
        page.SelectSlot (5);

        for (int i = 0; i < (int) page.GetSlotDropdown (5).GetItems().size(); i++)
        {
            if (page.GetSlotDropdown (5).GetItems()[(size_t) i].starts_with (L"Microsoft SoftCard"))
            {
                page.ChooseCard (i);
            }
        }

        Assert::IsFalse (st.IsSlotFilled (5), L"slot 5 stays empty");
        Assert::AreEqual (std::wstring (L"Only one SoftCard can be installed."), page.GetPromptText());
    }
};
