#include "Pch.h"

#include "TestMachine.h"
#include "HResultAssert.h"
#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Core/MachineCards.h"
#include "Core/MachineConfig.h"
#include "Core/StateWriter.h"
#include "Core/TextEncoding.h"
#include "Shell/MachineStateStream.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;


static constexpr const char * s_kMachineIds[] =
{
    "Apple2",
    "Apple2Plus",
    "Apple2e",
    "Apple2eEnhanced",
    "Apple2c",
    "Apple2cPlus",
};

static constexpr int  s_kDiskSlot = 6;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCardsTests
//
//  The cards a machine state contains: written from a loaded config, they
//  rebuild the same cards when spliced into a config's JSON.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MachineCardsTests)
{
public:

    TEST_METHOD (EveryStockMachineRebuildsWithTheSameCards)
    {
        for (const char * id : s_kMachineIds)
        {
            MachineConfig  config;
            MachineConfig  rebuilt;
            std::string    cards;



            TestMachine::LoadConfig (id, config);
            cards = MachineCards::Write (config);

            TestMachine::LoadConfigJson (id, Splice (TestMachine::GetShippedJson (id), cards), rebuilt);

            Assert::AreEqual (cards, MachineCards::Write (rebuilt), TextEncoding::NarrowToWide (id).c_str());
        }
    }


    TEST_METHOD (ChangedCardsWriteDifferentText)
    {
        MachineConfig  config;
        std::string    before;



        TestMachine::LoadConfig ("Apple2e", config);
        before = MachineCards::Write (config);

        Assert::AreEqual (before, MachineCards::Write (config), L"the same cards write the same text");

        for (SlotConfig & slot : config.slots)
        {
            if (slot.slot == s_kDiskSlot)
            {
                slot.enabled = false;
            }
        }

        Assert::AreNotEqual (before, MachineCards::Write (config), L"a slot turned off changes the text");
    }


    TEST_METHOD (CardsFromAnotherConfigReplaceTheOnesInTheJson)
    {
        MachineConfig  source;
        MachineConfig  rebuilt;
        std::string    cards;



        // The //e's cards, spliced into the //e's JSON after its slots are
        // emptied, bring the slots back.
        TestMachine::LoadConfig ("Apple2e", source);
        cards = MachineCards::Write (source);

        TestMachine::LoadConfigJson ("Apple2e", Splice (Splice (TestMachine::GetShippedJson ("Apple2e"), R"({"slots":[],"ports":[]})"), cards), rebuilt);

        Assert::AreEqual (source.slots.size(), rebuilt.slots.size());
        Assert::AreEqual (cards, MachineCards::Write (rebuilt));
    }


    TEST_METHOD (ASplicedSlotHasItsRules)
    {
        JsonValue          root;
        JsonParseError     error;
        const JsonValue  * slots  = nullptr;
        std::string        flag;
        std::string        reason;
        HRESULT            hr     = S_OK;



        hr = JsonParser::Parse (R"({"name":"x","slots":[{"slot":6,"device":"disk-ii","capabilityFlag":"platform-locked","lockReason":"built in"}]})", root, error);
        AssertSucceeded (hr, L"Parse");

        hr = MachineCards::Splice (R"({"languageCard":false,"slots":[{"slot":6,"device":"disk-ii","enabled":false}],"ports":[]})", root);
        AssertSucceeded (hr, L"Splice");

        Assert::IsTrue (root.HasArray ("slots", slots));
        Assert::AreEqual<size_t> (1, slots->GetArraySize());
        Assert::IsTrue (slots->GetArrayElement (0).HasString ("capabilityFlag", flag), L"the slot has its capability flag");
        Assert::IsTrue (slots->GetArrayElement (0).HasString ("lockReason", reason), L"and its lock reason");
        Assert::AreEqual (std::string ("platform-locked"), flag);
        Assert::AreEqual (std::string ("built in"), reason);
    }


    TEST_METHOD (TheSameCardsHaveNoChanges)
    {
        MachineConfig  config;
        std::string    cards;



        TestMachine::LoadConfig ("Apple2e", config);
        cards = MachineCards::Write (config);

        AssertChanges (cards, cards, {});
    }


    TEST_METHOD (CardsWithNoImagesAreTheSameWithAnotherImage)
    {
        std::string  saved   = R"({"slots":[],"ports":[{"name":"disk","device":"hd20sc","image":"C:\\A.hdv"}]})";
        std::string  current = R"({"slots":[],"ports":[{"name":"disk","device":"hd20sc","image":"C:\\B.hdv"}]})";
        std::string  other   = R"({"slots":[],"ports":[{"name":"disk","device":"","image":"C:\\A.hdv"}]})";



        Assert::AreEqual    (MachineCards::RemoveImages (saved), MachineCards::RemoveImages (current));
        Assert::AreNotEqual (MachineCards::RemoveImages (saved), MachineCards::RemoveImages (other));
    }


    TEST_METHOD (CardsWithNoLiveSettingsAreTheSameWithOtherSettings)
    {
        std::string  saved    = R"({"slots":[{"slot":1,"device":"parallel-printer","enabled":true},{"slot":2,"device":"super-serial-card","enabled":true}],"ports":[{"name":"serial1","device":""}]})";
        std::string  current  = R"({"slots":[{"slot":1,"device":"parallel-printer","enabled":true,"ports":[{"device":""}]},{"slot":2,"device":"super-serial-card","enabled":true,"switches":{"sw1":"on"},"ports":[{"device":"com:COM3"}]}],"ports":[{"name":"serial1","device":"serial-file-out","path":"C:\\out.txt"}]})";
        std::string  moved    = R"({"slots":[{"slot":1,"device":"parallel-printer","enabled":true},{"slot":4,"device":"super-serial-card","enabled":true}],"ports":[{"name":"serial1","device":""}]})";
        std::string  drive    = R"({"slots":[{"slot":6,"device":"disk-ii","ports":[{"device":"disk-ii-drive"}]}]})";
        std::string  noDrive  = R"({"slots":[{"slot":6,"device":"disk-ii","ports":[{"device":""}]}]})";
        std::string  network  = R"({"slots":[{"slot":3,"device":"uthernet2","network":{"lanAccess":true}}]})";
        std::string  isolated = R"({"slots":[{"slot":3,"device":"uthernet2"}]})";



        Assert::AreEqual    (MachineCards::RemoveLiveSettings (saved), MachineCards::RemoveLiveSettings (current));
        Assert::AreEqual    (MachineCards::RemoveLiveSettings (network), MachineCards::RemoveLiveSettings (isolated));
        Assert::AreNotEqual (MachineCards::RemoveLiveSettings (saved), MachineCards::RemoveLiveSettings (moved));
        Assert::AreNotEqual (MachineCards::RemoveLiveSettings (drive), MachineCards::RemoveLiveSettings (noDrive));
    }


    //  The Apple ///'s one serial port changes with no power cycle, as the
    //  //c's two do. Its joystick ports don't.
    TEST_METHOD (TheApple3SerialPortIsALiveSetting)
    {
        std::string  saved    = R"({"ports":[{"name":"serial","device":""},{"name":"joystick-a","device":""}]})";
        std::string  current  = R"({"ports":[{"name":"serial","device":"serial-file-out","path":"C:\\out.txt"},{"name":"joystick-a","device":""}]})";
        std::string  joystick = R"({"ports":[{"name":"serial","device":""},{"name":"joystick-a","device":"player-1"}]})";



        Assert::AreEqual    (MachineCards::RemoveLiveSettings (saved), MachineCards::RemoveLiveSettings (current));
        Assert::AreNotEqual (MachineCards::RemoveLiveSettings (saved), MachineCards::RemoveLiveSettings (joystick));
    }


    TEST_METHOD (ACardAddedOrRemovedIsAChange)
    {
        AssertChanges (R"({"slots":[]})",
                       R"({"slots":[{"slot":4,"device":"mockingboard","enabled":true}]})",
                       { { "Slot 4", "Empty", "Mockingboard A (sound)" } });

        AssertChanges (R"({"slots":[{"slot":4,"device":"mockingboard","enabled":true}]})",
                       R"({"slots":[]})",
                       { { "Slot 4", "Mockingboard A (sound)", "Empty" } });
    }


    //  Settings assigns a MAC address to a card without one. The running
    //  machine's cards don't have it.
    TEST_METHOD (OnlyAnotherMacAddressIsNotAChange)
    {
        std::string  noMac  = R"({"slots":[{"slot":3,"device":"uthernet2","enabled":true}]})";
        std::string  mac    = R"({"slots":[{"slot":3,"device":"uthernet2","enabled":true,"network":{"mac":"02:CA:55:12:34:56","lanAccess":false,"portForwards":[]}}]})";
        std::string  newMac = R"({"slots":[{"slot":3,"device":"uthernet2","enabled":true,"network":{"mac":"02:CA:55:12:34:57","lanAccess":false,"portForwards":[]}}]})";
        std::string  lan    = R"({"slots":[{"slot":3,"device":"uthernet2","enabled":true,"network":{"mac":"02:CA:55:12:34:56","lanAccess":true,"portForwards":[]}}]})";



        AssertChanges (noMac, mac,    {});
        AssertChanges (mac,   newMac, {});
        AssertChanges (mac,   lan,    { { "Slot 3", "Uthernet II (Ethernet) (different settings)", "Uthernet II (Ethernet) (different settings)" } });
    }


    TEST_METHOD (ACardMovedIsAChangeInBothSlots)
    {
        AssertChanges (R"({"slots":[{"slot":4,"device":"mockingboard","enabled":true}]})",
                       R"({"slots":[{"slot":5,"device":"mockingboard","enabled":true}]})",
                       { { "Slot 4", "Mockingboard A (sound)", "Empty" },
                         { "Slot 5", "Empty", "Mockingboard A (sound)" } });
    }


    TEST_METHOD (ACardTurnedOffIsAChange)
    {
        AssertChanges (R"({"slots":[{"slot":4,"device":"mockingboard","enabled":true}]})",
                       R"({"slots":[{"slot":4,"device":"mockingboard","enabled":false}]})",
                       { { "Slot 4", "Mockingboard A (sound)", "Mockingboard A (sound) (turned off)" } });
    }


    TEST_METHOD (ADriveUnpluggedIsAChange)
    {
        AssertChanges (R"({"slots":[{"slot":6,"device":"disk-ii","enabled":true,"ports":[{"device":"disk-ii-drive"},{"device":"disk-ii-drive"}]}]})",
                       R"({"slots":[{"slot":6,"device":"disk-ii","enabled":true,"ports":[{"device":"disk-ii-drive"},{"device":""}]}]})",
                       { { "Slot 6", "Disk ][: Disk ][ drive, Disk ][ drive", "Disk ][: Disk ][ drive" } });
    }


    TEST_METHOD (OtherSwitchesAreDifferentSettings)
    {
        AssertChanges (R"({"slots":[{"slot":2,"device":"super-serial-card","enabled":true,"switches":{"sw1":"on on"}}]})",
                       R"({"slots":[{"slot":2,"device":"super-serial-card","enabled":true,"switches":{"sw1":"off on"}}]})",
                       { { "Slot 2", "Super Serial Card (different settings)", "Super Serial Card (different settings)" } });
    }


    TEST_METHOD (TheLanguageCardIsSlotZero)
    {
        AssertChanges (R"({"languageCard":false,"slots":[]})",
                       R"({"languageCard":true,"slots":[]})",
                       { { "Slot 0", "Empty", "Language Card" } });
    }


    TEST_METHOD (AMachinePortIsMatchedByItsName)
    {
        AssertChanges (R"({"slots":[],"ports":[{"name":"serial1","device":"imagewriter"},{"name":"serial2","device":""}]})",
                       R"({"slots":[],"ports":[{"name":"serial1","device":""},{"name":"serial2","device":"imagewriter"}]})",
                       { { "Port serial1", "ImageWriter II", "Empty" },
                         { "Port serial2", "Empty", "ImageWriter II" } });
    }


    //  With no key for it, the auxiliary slot has Apple's card.
    TEST_METHOD (TheAuxiliaryCardIsAChange)
    {
        const char *  none  = R"({"slots":[]})";
        const char *  one   = R"({"slots":[],"auxCard":"ramworks","auxMemoryKB":1024})";
        const char *  three = R"({"slots":[],"auxCard":"ramworks","auxMemoryKB":3072})";



        AssertChanges (none, one,   { { "Auxiliary slot", "Extended 80-column card", "RamWorks III (1 MB)" } });
        AssertChanges (one,  none,  { { "Auxiliary slot", "RamWorks III (1 MB)", "Extended 80-column card" } });
        AssertChanges (one,  three, { { "Auxiliary slot", "RamWorks III (1 MB)", "RamWorks III (3 MB)" } });
        AssertChanges (one,  one,   {});
    }


    //  A //e with Apple's card writes the text that states saved before the
    //  auxiliary slot had a choice contain.
    TEST_METHOD (OnlyAnInstalledAuxiliaryCardIsWritten)
    {
        MachineConfig  config;
        MachineConfig  rebuilt;
        std::string    without;
        std::string    with;



        TestMachine::LoadConfig ("Apple2e", config);
        without = MachineCards::Write (config);
        Assert::IsTrue (without.find ("aux") == std::string::npos);

        config.auxCard = kpszRamWorksDevice;
        with           = MachineCards::Write (config);
        Assert::IsTrue (with.find (R"("auxCard":"ramworks","auxMemoryKB":1024)") != std::string::npos, L"the default size is written");

        TestMachine::LoadConfigJson ("Apple2e", Splice (TestMachine::GetShippedJson ("Apple2e"), with), rebuilt);
        Assert::AreEqual (std::string (kpszRamWorksDevice), rebuilt.auxCard);
        Assert::AreEqual (1024, rebuilt.auxMemoryKB);

        TestMachine::LoadConfigJson ("Apple2e", Splice (Splice (TestMachine::GetShippedJson ("Apple2e"), with), without), rebuilt);
        Assert::IsTrue (rebuilt.auxCard.empty(), L"cards with no auxiliary card remove the one there");
    }


    TEST_METHOD (AnUpdateMergesWithTheAuxiliaryCard)
    {
        AssertMerge (R"({"slots":[]})",
                     R"({"slots":[{"slot":4,"device":"mockingboard"}]})",
                     R"({"slots":[],"auxCard":"ramworks","auxMemoryKB":3072})",
                     {},
                     R"({"slots":[{"slot":4,"device":"mockingboard"}],"auxCard":"ramworks","auxMemoryKB":3072})",
                     {});
    }


    TEST_METHOD (TheNoticeListsEachChange)
    {
        std::vector<MachineCardChange>  changes = { { "Slot 4", "Mockingboard A (sound)", "Empty" },
                                                    { "Slot 5", "Empty", "Super Serial Card" } };



        Assert::AreEqual (std::string ("The cards were changed to the ones the state was saved with. "
                                       "Slot 4: Mockingboard A (sound), was Empty. "
                                       "Slot 5: Empty, was Super Serial Card."),
                          MachineCards::DescribeChanges (changes));
    }


    TEST_METHOD (ASlotOnlyTheUpdateChangedTakesTheNewStockCard)
    {
        AssertMerge (R"({"slots":[{"slot":4,"device":"mockingboard"}]})",
                     R"({"slots":[{"slot":4,"device":"mockingboard"},{"slot":5,"device":"super-serial-card"}]})",
                     R"({"slots":[{"slot":4,"device":"mockingboard"}]})",
                     {},
                     R"({"slots":[{"slot":4,"device":"mockingboard"},{"slot":5,"device":"super-serial-card"}]})",
                     {});
    }


    TEST_METHOD (ASlotOnlyTheUserChangedKeepsTheUsersCard)
    {
        AssertMerge (R"({"slots":[{"slot":4,"device":"mockingboard"}]})",
                     R"({"slots":[{"slot":4,"device":"mockingboard"},{"slot":5,"device":"super-serial-card"}]})",
                     R"({"slots":[]})",
                     {},
                     R"({"slots":[{"slot":5,"device":"super-serial-card"}]})",
                     {});
    }


    TEST_METHOD (TheSameChangeOnBothSidesIsNotAConflict)
    {
        AssertMerge (R"({"slots":[]})",
                     R"({"slots":[{"slot":4,"device":"mockingboard"}]})",
                     R"({"slots":[{"slot":4,"device":"mockingboard"}]})",
                     {},
                     R"({"slots":[{"slot":4,"device":"mockingboard"}]})",
                     {});
    }


    TEST_METHOD (ASlotBothChangedIsAConflictThatKeepsTheUsersCard)
    {
        AssertMerge (R"({"slots":[{"slot":4,"device":"mockingboard"}]})",
                     R"({"slots":[{"slot":4,"device":"super-serial-card"}]})",
                     R"({"slots":[]})",
                     {},
                     R"({"slots":[]})",
                     { { "Slot 4", "Empty", "Super Serial Card" } });
    }


    TEST_METHOD (APickedConflictTakesTheNewStockCard)
    {
        AssertMerge (R"({"slots":[{"slot":4,"device":"mockingboard"}]})",
                     R"({"slots":[{"slot":4,"device":"super-serial-card"}]})",
                     R"({"slots":[]})",
                     { true },
                     R"({"slots":[{"slot":4,"device":"super-serial-card"}]})",
                     { { "Slot 4", "Empty", "Super Serial Card" } });
    }


    TEST_METHOD (AMachinePortTheUpdateAddedIsMerged)
    {
        AssertMerge (R"({"languageCard":true,"slots":[],"ports":[{"name":"disk","device":""}]})",
                     R"({"languageCard":true,"slots":[],"ports":[{"name":"disk","device":""},{"name":"joystick","device":""}]})",
                     R"({"languageCard":false,"slots":[],"ports":[{"name":"disk","device":"disk-ii-drive"}]})",
                     {},
                     R"({"languageCard":false,"slots":[],"ports":[{"name":"disk","device":"disk-ii-drive"},{"name":"joystick","device":""}]})",
                     {});
    }


    //  Neither board is in a slot.
    TEST_METHOD (TheAuxiliaryCardAndTheZRamAreCards)
    {
        MachineConfig  config;
        MachineConfig  rebuilt;
        std::string    without;



        TestMachine::LoadConfig ("Apple2c", config);
        without = MachineCards::Write (config);

        config.auxCard   = kpszPremiumSoftCard;
        config.zramModel = 3;
        config.zramKB    = 768;

        TestMachine::LoadConfigJson ("Apple2c", Splice (TestMachine::GetShippedJson ("Apple2c"), MachineCards::Write (config)), rebuilt);

        Assert::AreEqual (std::string (kpszPremiumSoftCard), rebuilt.auxCard);
        Assert::AreEqual (3,   rebuilt.zramModel);
        Assert::AreEqual (768, rebuilt.zramKB);

        TestMachine::LoadConfigJson ("Apple2c", Splice (Splice (TestMachine::GetShippedJson ("Apple2c"), MachineCards::Write (config)), without), rebuilt);

        Assert::AreEqual (std::string(), rebuilt.auxCard, L"cards without the boards remove them");
        Assert::AreEqual (0, rebuilt.zramModel);
        Assert::AreEqual (0, rebuilt.zramKB);
    }


    TEST_METHOD (AnotherAuxiliaryCardOrZRamIsAChange)
    {
        AssertChanges (R"({"slots":[],"auxCard":"premium-softcard","zramModel":4,"zramKB":256})",
                       R"({"slots":[]})",
                       { { "Auxiliary slot", "Microsoft Premium SoftCard IIe", "Extended 80-column card" },
                         { "Z-RAM",          "Z-RAM II (memory, Z80)",               "Empty" } });

        AssertChanges (R"({"slots":[],"zramModel":3,"zramKB":256})",
                       R"({"slots":[],"zramModel":3,"zramKB":512})",
                       { { "Z-RAM", "Z-RAM Ultra 3 (memory, clock, Z80) (different settings)", "Z-RAM Ultra 3 (memory, clock, Z80) (different settings)" } });
    }


    TEST_METHOD (AMergeKeepsTheUsersAuxiliaryCardAndZRam)
    {
        AssertMerge (R"({"slots":[]})",
                     R"({"slots":[{"slot":5,"device":"super-serial-card"}]})",
                     R"({"slots":[],"auxCard":"premium-softcard","zramModel":3,"zramKB":256})",
                     {},
                     R"({"slots":[{"slot":5,"device":"super-serial-card"}],"auxCard":"premium-softcard","zramModel":3,"zramKB":256})",
                     {});
    }


    TEST_METHOD (AStateHasTheCardsItWasSavedWith)
    {
        TestMachine        machine ("Apple2e");
        StateWriter        writer;
        std::string        cards;
        HRESULT            hr      = S_OK;



        hr = machine.GetStateStream().SaveState (writer);
        AssertSucceeded (hr, L"SaveState");

        hr = MachineStateStream::ReadSavedCards (writer.GetBytes(), cards);
        AssertSucceeded (hr, L"ReadSavedCards");

        Assert::AreEqual (MachineCards::Write (machine.GetConfig()), cards);
    }


private:

    static void AssertChanges (const std::string & saved, const std::string & current, const std::vector<MachineCardChange> & expected)
    {
        std::vector<MachineCardChange>  changes;
        std::wstring                    text;
        HRESULT                         hr      = S_OK;



        hr = MachineCards::Compare (saved, current, changes);
        AssertSucceeded (hr, L"Compare");

        for (const MachineCardChange & change : changes)
        {
            text += TextEncoding::NarrowToWide (std::format ("{}: {} -> {}\n", change.place, change.saved, change.current));
        }

        Assert::IsTrue (changes == expected, text.c_str());
    }


    static void AssertMerge (
        const std::string                       & base,
        const std::string                       & stock,
        const std::string                       & user,
        const std::vector<bool>                 & takeStock,
        const std::string                       & expected,
        const std::vector<MachineCardConflict>  & expectedConflicts)
    {
        std::string                       merged;
        std::vector<MachineCardConflict>  conflicts;
        std::wstring                      text;
        HRESULT                           hr        = S_OK;



        hr = MachineCards::Merge (base, stock, user, takeStock, merged, conflicts);
        AssertSucceeded (hr, L"Merge");

        Assert::AreEqual (expected, merged);

        for (const MachineCardConflict & conflict : conflicts)
        {
            text += TextEncoding::NarrowToWide (std::format ("{}: {} | {}\n", conflict.place, conflict.user, conflict.stock));
        }

        Assert::IsTrue (conflicts == expectedConflicts, text.c_str());
    }


    static std::string Splice (const std::string & json, const std::string & cards)
    {
        JsonValue       root;
        JsonParseError  error;
        HRESULT         hr   = S_OK;



        hr = JsonParser::Parse (json, root, error);
        AssertSucceeded (hr, L"Parse");

        hr = MachineCards::Splice (cards, root);
        AssertSucceeded (hr, L"Splice");

        return JsonWriter::Write (root);
    }
};
