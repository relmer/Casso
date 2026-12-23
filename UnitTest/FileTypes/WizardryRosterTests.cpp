#include "Pch.h"
#include "WizardryMessagesBuilder.h"
#include "WizardrySaveSlotBuilder.h"
#include "../EhmTestHelper.h"
#include "FileTypes/FileFormatTable.h"
#include "FileTypes/WizardryRoster.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "WizardryMazeBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryRosterTests
//
//  Wizardry V's PLAYER.DATA, built here, decoded. The real file is in
//  ScenarioTests/GameDataTests.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (WizardryRosterTests)
{
public:

    static constexpr int  kSlots = 4;


    static FileFacts MakeFacts (const char * name)
    {
        FileFacts  facts;



        facts.volume = VolumeKind::Pascal;
        facts.name   = name;

        return facts;
    }


    static void PutWord (std::vector<Byte> & bytes, size_t at, int value)
    {
        bytes[at]     = (Byte) (value & 0xFF);
        bytes[at + 1] = (Byte) ((value >> 8) & 0xFF);
    }


    static void PutName (std::vector<Byte> & bytes, size_t at, const char * name)
    {
        size_t  length = strlen (name);



        bytes[at] = (Byte) length;
        memcpy (&bytes[at + 1], name, length);
    }


    //  Four slots: a dwarf fighter in the first, a dead elf mage in the
    //  third, and the other two not in use, as the game writes them.
    static std::vector<Byte> MakeRoster()
    {
        std::vector<Byte>  bytes (kSlots * WizardryRoster::kCharacterBytes, 0);



        for (int i = 0; i < kSlots; i++)
        {
            size_t  at = (size_t) i * WizardryRoster::kCharacterBytes;

            PutName (bytes, at + WizardryRoster::kNameAt, "UNSET");
            PutWord (bytes, at + WizardryRoster::kRaceAt,   1);
            PutWord (bytes, at + WizardryRoster::kAlignAt,  2);
            PutWord (bytes, at + WizardryRoster::kStatusAt, WizardryRoster::kStatusLost);
        }

        PutName (bytes, WizardryRoster::kNameAt, "ALDRIC");
        PutWord (bytes, WizardryRoster::kRaceAt,             3);
        PutWord (bytes, WizardryRoster::kClassAt,            0);
        PutWord (bytes, WizardryRoster::kAlignAt,            1);
        PutWord (bytes, WizardryRoster::kStatusAt,           0);
        PutWord (bytes, WizardryRoster::kAgeAt,              1042);
        PutWord (bytes, WizardryRoster::kGoldAt,             2345);
        PutWord (bytes, WizardryRoster::kGoldAt + 2,         1);
        PutWord (bytes, WizardryRoster::kExperienceAt,       500);
        PutWord (bytes, WizardryRoster::kLevelAt,            3);
        PutWord (bytes, WizardryRoster::kHpLeftAt,           20);
        PutWord (bytes, WizardryRoster::kHpMaxAt,            20);

        size_t  mage = 2 * WizardryRoster::kCharacterBytes;

        PutName (bytes, mage + WizardryRoster::kNameAt, "MIRIEL");
        PutWord (bytes, mage + WizardryRoster::kRaceAt,      2);
        PutWord (bytes, mage + WizardryRoster::kClassAt,     1);
        PutWord (bytes, mage + WizardryRoster::kStatusAt,    5);
        PutWord (bytes, mage + WizardryRoster::kAgeAt,       1300);
        PutWord (bytes, mage + WizardryRoster::kLevelAt,     2);
        PutWord (bytes, mage + WizardryRoster::kHpMaxAt,     6);

        return bytes;
    }


    //  Each paragraph's text, its runs joined, the roster's table as its
    //  cards.
    static std::vector<std::wstring> GetTexts (const DecodedFile & file)
    {
        std::vector<std::wstring>  texts;

        for (const Paragraph & paragraph : FlattenRecordTables (file.paragraphs))
        {
            std::wstring  text;

            for (const Run & run : paragraph.runs)
            {
                text += run.text;
            }

            texts.push_back (text);
        }

        return texts;
    }


    static bool HasText (const DecodedFile & file, const std::wstring & text)
    {
        std::vector<std::wstring>  texts = GetTexts (file);

        return std::find (texts.begin(), texts.end(), text) != texts.end();
    }


    //  Wizardry IV's WERDNA.DATA: Werdna in each of the eight slots, as the
    //  game begins in a slot not saved to. Slots 1 and 3 are saved here.
    TEST_METHOD (Decode_WerdnaData_ListsTheSlotsSavedTo)
    {
        std::vector<Byte>  bytes = WizardrySaveSlotBuilder::MakeFile();
        DecodedFile        file;
        std::wstring       error;



        PutWord (bytes, WizardryRoster::kWLevelAt,     1);
        PutWord (bytes, WizardryRoster::kWHpLeftAt,    10);
        PutWord (bytes, WizardryRoster::kWHpMaxAt,     10);
        PutWord (bytes, WizardryRoster::kWGoldAt,      879);
        PutWord (bytes, WizardryRoster::kWKeysAt,      9845);
        PutWord (bytes, WizardryRoster::kWKeysAt + 2,  99);
        PutWord (bytes, WizardryRoster::kWItemCountAt, 4);
        PutWord (bytes, 2 * WizardryRoster::kSlotBytes + WizardryRoster::kWLevelAt, 2);

        Assert::IsTrue  (WizardryRoster::Matches (MakeFacts ("WERDNA.DATA"), bytes));
        AssertSucceeded (WizardryRoster::Decode (bytes, MakeFacts ("WERDNA.DATA"), DecodeOptions(), file, error));

        Assert::AreEqual (std::wstring (L"Wizardry IV: The Return of Werdna"), GetTexts (file)[0]);
        Assert::IsTrue   (HasText (file, L"Saved game: 2 save slots"));
        Assert::IsTrue   (HasText (file, L"Save slot 1   Level 1"));
        Assert::IsTrue   (HasText (file, L"Status OK   HP 10/10   Gold 879   Keys 999,845   Items 4"));
        Assert::IsTrue   (HasText (file, L"Save slot 3   Level 2"));
        Assert::IsFalse  (HasText (file, L"Save slot 2   Level 0"));
        Assert::IsTrue   (HasText (file, L"6 slots are free."));
        Assert::AreEqual (2, file.rosterCharacters);
        Assert::IsTrue   (file.rosterIsSlots);
    }


    TEST_METHOD (Decode_WerdnaData_ListsGroupsAndPosition)
    {
        std::vector<Byte>  bytes = WizardrySaveSlotBuilder::MakeFile();
        DecodedFile        file;
        std::wstring       error;



        WizardrySaveSlotBuilder::FillSlot (bytes, 0);

        AssertSucceeded (WizardryRoster::Decode (bytes, MakeFacts ("WERDNA.DATA"), DecodeOptions(), file, error));

        Assert::IsTrue (HasText (file, L"      Summoned groups: BATS (7), RAT (1)"));
        Assert::IsTrue (HasText (file, L"      Position: 9 East 5 North 10 Down, facing South"));
    }


    TEST_METHOD (Decode_WerdnaDataWithTheDisk_ListsTheItems)
    {
        std::vector<Byte>  bytes = WizardrySaveSlotBuilder::MakeFile();
        std::vector<Byte>  disk  = WizardryMessagesBuilder::MakeDisk();
        DecodeOptions      options;
        DecodedFile        file;
        std::wstring       error;



        WizardrySaveSlotBuilder::FillSlot (bytes, 0);
        options.diskSectors = disk;

        AssertSucceeded (WizardryRoster::Decode (bytes, MakeFacts ("WERDNA.DATA"), options, file, error));
        Assert::IsTrue  (HasText (file, L"      Items: ACORN, POTION OF MILK (equipped)"));
    }


    TEST_METHOD (Decode_WerdnaData_ListsAGameSavedAtLevelZero)
    {
        std::vector<Byte>  bytes = WizardrySaveSlotBuilder::MakeFile();
        DecodedFile        file;
        std::wstring       error;



        WizardrySaveSlotBuilder::FillLevelZero (bytes, 1);

        AssertSucceeded  (WizardryRoster::Decode (bytes, MakeFacts ("WERDNA.DATA"), DecodeOptions(), file, error));
        Assert::IsTrue   (HasText (file, L"Save slot 2   Level 0"));
        Assert::IsTrue   (HasText (file, L"7 slots are free."));
        Assert::AreEqual (1, file.rosterCharacters);
    }


    TEST_METHOD (Decode_WerdnaData_CountsTheFreeSlots)
    {
        std::vector<Byte>  bytes = WizardrySaveSlotBuilder::MakeFile();
        DecodedFile        file;
        std::wstring       error;



        AssertSucceeded  (WizardryRoster::Decode (bytes, MakeFacts ("WERDNA.DATA"), DecodeOptions(), file, error));
        Assert::IsTrue   (HasText (file, L"8 slots are free."));
        Assert::AreEqual (0, file.rosterCharacters);

        for (int slot = 0; slot < WizardrySaveSlot::kSlots; slot++)
        {
            bool  isLast = slot == WizardrySaveSlot::kSlots - 1;

            WizardrySaveSlotBuilder::FillSlot (bytes, slot);

            if (slot >= WizardrySaveSlot::kSlots - 2)
            {
                file = DecodedFile();
                AssertSucceeded (WizardryRoster::Decode (bytes, MakeFacts ("WERDNA.DATA"), DecodeOptions(), file, error));
                Assert::IsTrue  (HasText (file, isLast ? L"No slots are free." : L"1 slot is free."));
            }
        }
    }


    TEST_METHOD (Matches_ByNameAndRecords)
    {
        std::vector<Byte>  bytes  = MakeRoster();
        std::vector<Byte>  broken = bytes;



        PutWord (broken, WizardryRoster::kCharacterBytes + WizardryRoster::kClassAt, 12);

        Assert::IsTrue  (WizardryRoster::Matches (MakeFacts ("PLAYER.DATA"), bytes));
        Assert::IsFalse (WizardryRoster::Matches (MakeFacts ("PLAYER.INFO"), bytes));
        Assert::IsFalse (WizardryRoster::Matches (MakeFacts ("PLAYER.DATA"), broken), L"no twelfth class");
        Assert::IsTrue  (FileFormatTable::Identify (FileEntry { .name = "PLAYER.DATA" }, VolumeKind::Pascal, bytes) == FileFormat::WizardryRoster);
    }


    //  The characters in use, with the game's labels, and the dead one's
    //  status in red. Slots not in use aren't listed.
    TEST_METHOD (Decode_ListsTheCharactersInUse)
    {
        std::vector<Byte>  bytes = MakeRoster();
        DecodedFile        file;
        std::wstring       error;



        AssertSucceeded (WizardryRoster::Decode (bytes, MakeFacts ("PLAYER.DATA"), DecodeOptions(), file, error));

        Assert::IsTrue   (file.kind == DecodedFile::Kind::Document);
        Assert::AreEqual (std::wstring (L"Wizardry V: Heart of the Maelstrom"), GetTexts (file)[0]);
        Assert::IsTrue   (HasText (file, L"Saved game: 2 characters"));
        Assert::IsTrue   (HasText (file, L"ALDRIC   Level 3 Dwarf Fighter, Good"));
        Assert::IsTrue   (HasText (file, L"Status OK   HP 20/20   Age 20   Gold 12,345   Exp 500"));
        Assert::IsTrue   (HasText (file, L"MIRIEL   Level 2 Elf Mage, Neutral"));
        Assert::IsTrue   (HasText (file, L"Status Dead   HP 0/6   Age 25   Gold 0   Exp 0"));
        Assert::IsFalse  (HasText (file, L"UNSET"));
    }


    //  The roster with ALDRIC out in the maze on level 1, in block 5 at (1, 2), and
    //  MIRIEL, dead, in town.
    static std::vector<Byte> MakeRosterInMaze()
    {
        std::vector<Byte>  bytes = MakeRoster();



        PutWord (bytes, WizardryMaze::kLocationAt, 0x0551);

        return bytes;
    }


    static std::vector<const Paragraph *> GetMaps (const DecodedFile & file)
    {
        std::vector<const Paragraph *>  maps;

        for (const Paragraph & paragraph : file.paragraphs)
        {
            if (!paragraph.picture.empty())
            {
                maps.push_back (&paragraph);
            }
        }

        return maps;
    }


    //  The sides of levels 1 and 3 among the other disks: each level's maps
    //  under a heading, the blocks apart from the rest in another picture,
    //  and the party's square on level 1. Level 2 isn't listed.
    TEST_METHOD (Decode_DrawsEachLevelThatHasItsSide)
    {
        std::vector<Byte>               bytes = MakeRosterInMaze();
        std::vector<std::vector<Byte>>  sides { WizardryMazeBuilder::MakeSide (3), WizardryMazeBuilder::MakeSide (1) };
        DecodeOptions                   options;
        DecodedFile                     file;
        std::wstring                    error;
        std::vector<const Paragraph *>  maps;
        std::vector<std::wstring>       texts;



        options.otherDisks = sides;

        AssertSucceeded (WizardryRoster::Decode (bytes, MakeFacts ("PLAYER.DATA"), options, file, error));

        maps  = GetMaps (file);
        texts = GetTexts (file);

        Assert::IsTrue   (HasText (file, L"Party: Level 1, 8 east, 9 north"));
        Assert::IsTrue   (HasText (file, L"The party   Door   Rock"));
        Assert::IsTrue   (HasText (file, L"Level 1"));
        Assert::IsFalse  (HasText (file, L"Level 2"));
        Assert::IsTrue   (std::find (texts.begin(), texts.end(), L"Level 1") < std::find (texts.begin(), texts.end(), L"Level 3"));
        Assert::AreEqual ((size_t) 4, maps.size(), L"two for each level");
        Assert::IsTrue   (maps[0]->width < maps[0]->height, L"32 by 40 squares");
        Assert::AreEqual (maps[1]->width, maps[1]->height, L"block 15");

        const PictureTip  & party = maps[0]->tips[(size_t) (39 - 18) * 32 + 9];
        const PictureTip  & rock  = maps[0]->tips[(size_t) 39 * 32];

        Assert::AreEqual ((size_t) 2, party.lines.size());
        Assert::AreEqual (std::wstring (L"8 east, 9 north"), party.lines[0].second);
        Assert::AreEqual (std::wstring (L"The party"),       party.lines[1].second);
        Assert::AreEqual (std::wstring (L"1 west, 9 south"), rock.lines[0].second);
        Assert::AreEqual (std::wstring (L"Rock"),            rock.lines[1].second);
        Assert::IsTrue   (maps[0]->pingX >= 0);
        Assert::IsTrue   (maps[1]->pingX < 0 && maps[2]->pingX < 0 && maps[3]->pingX < 0, L"one party");
    }


    //  For the save summary, which reads only the characters.
    TEST_METHOD (Decode_WithoutLevelMaps_HasOnlyTheCharacters)
    {
        std::vector<Byte>               bytes = MakeRosterInMaze();
        std::vector<std::vector<Byte>>  sides { WizardryMazeBuilder::MakeSide (1) };
        DecodeOptions                   options;
        DecodedFile                     file;
        std::wstring                    error;



        options.otherDisks = sides;
        options.levelMaps  = false;

        AssertSucceeded (WizardryRoster::Decode (bytes, MakeFacts ("PLAYER.DATA"), options, file, error));

        Assert::IsTrue  (GetMaps (file).empty());
        Assert::IsFalse (HasText (file, L"Party: Level 1, 8 east, 9 north"));
        Assert::IsTrue  (std::any_of (file.paragraphs.begin(), file.paragraphs.end(), [] (const Paragraph & p) { return p.table != nullptr; }));
    }


    //  Without the side, a line has the party's level and which disk side to
    //  put beside the saved game.
    TEST_METHOD (Decode_PartyInMazeWithoutItsSide_HasTheLevel)
    {
        std::vector<Byte>  bytes = MakeRosterInMaze();
        DecodedFile        file;
        std::wstring       error;



        AssertSucceeded (WizardryRoster::Decode (bytes, MakeFacts ("PLAYER.DATA"), DecodeOptions(), file, error));

        Assert::IsTrue (HasText (file, L"Party: Level 1. To see the map, put the image of disk side B in this folder."));
        Assert::IsTrue (GetMaps (file).empty());
    }


    //  After a quick save the word at 38 is set.
    TEST_METHOD (Decode_PartyQuickSaved_HasTheLevel)
    {
        std::vector<Byte>  bytes = MakeRosterInMaze();
        DecodedFile        file;
        std::wstring       error;



        PutWord (bytes, 38, 1);

        AssertSucceeded (WizardryRoster::Decode (bytes, MakeFacts ("PLAYER.DATA"), DecodeOptions(), file, error));

        Assert::IsTrue (HasText (file, L"Party: Level 1. To see the map, put the image of disk side B in this folder."));
    }


    //  With the party in town, the levels' maps have no party.
    TEST_METHOD (Decode_PartyInTown_DrawsTheLevelsWithoutIt)
    {
        std::vector<Byte>               bytes = MakeRoster();
        std::vector<std::vector<Byte>>  sides { WizardryMazeBuilder::MakeSide (2) };
        DecodeOptions                   options;
        DecodedFile                     file;
        std::wstring                    error;



        options.otherDisks = sides;

        AssertSucceeded (WizardryRoster::Decode (bytes, MakeFacts ("PLAYER.DATA"), options, file, error));

        Assert::IsTrue   (HasText (file, L"Level 2"));
        Assert::IsTrue   (HasText (file, L"Door   Rock"));
        Assert::AreEqual ((size_t) 2, GetMaps (file).size());
        Assert::IsTrue   (GetMaps (file)[0]->pingX < 0);
    }


    //  A party in town has no line, and there is no map without a maze side.
    TEST_METHOD (Decode_PartyInTownWithoutTheSides_HasNoMap)
    {
        std::vector<Byte>  bytes = MakeRoster();
        DecodedFile        file;
        std::wstring       error;



        AssertSucceeded (WizardryRoster::Decode (bytes, MakeFacts ("PLAYER.DATA"), DecodeOptions(), file, error));

        for (const Paragraph & paragraph : file.paragraphs)
        {
            Assert::IsTrue (paragraph.picture.empty());
        }
    }
};
