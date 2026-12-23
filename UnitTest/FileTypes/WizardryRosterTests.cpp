#include "Pch.h"
#include "WizardryMessagesBuilder.h"
#include "WizardrySaveSlotBuilder.h"
#include "../EhmTestHelper.h"
#include "Core/UnicodeSymbols.h"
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
        Assert::IsTrue   (HasText (file, L"Save slot 1   WERDNA   Level 1 Human Mage, Evil"));
        Assert::IsTrue   (HasText (file, L"Status OK   HP 10/10   Age 100   Gold 879   Keys 999,845   Items 4"));
        Assert::IsTrue   (HasText (file, L"Save slot 3   WERDNA   Level 2 Human Mage, Evil"));
        Assert::IsFalse  (HasText (file, L"Save slot 2   WERDNA   Level 0 Human Mage, Evil"));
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

        Assert::IsTrue (HasText (file, L"Summoned groups\tBats (7), Rat (1)"));
        Assert::IsTrue (HasText (file, L"Position\tLevel 10, 9 east, 5 north, facing South"));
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
        Assert::IsTrue  (HasText (file, L"Equipped\tPotion of Milk"));
        Assert::IsTrue  (HasText (file, L"Carried\tAcorn"));

        WizardrySaveSlotBuilder::PutWord (bytes, 0, 58, 0);

        AssertSucceeded (WizardryRoster::Decode (bytes, MakeFacts ("WERDNA.DATA"), options, file, error));
        Assert::IsTrue  (HasText (file, L"Equipped\tNone"));
        Assert::IsTrue  (HasText (file, L"Carried\tNone"));
    }


    TEST_METHOD (Decode_WerdnaData_ListsAGameSavedAtLevelZero)
    {
        std::vector<Byte>  bytes = WizardrySaveSlotBuilder::MakeFile();
        DecodedFile        file;
        std::wstring       error;



        WizardrySaveSlotBuilder::FillLevelZero (bytes, 1);

        AssertSucceeded  (WizardryRoster::Decode (bytes, MakeFacts ("WERDNA.DATA"), DecodeOptions(), file, error));
        Assert::IsTrue   (HasText (file, L"Save slot 2   WERDNA   Level 0 Human Mage, Evil"));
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
        Assert::IsTrue   (HasText (file, L"ALDRIC   Good Dwarf Fighter, level 3"));
        Assert::IsTrue   (HasText (file, L"Status OK   HP 20/20   Gold 12,345"));
        Assert::IsTrue   (HasText (file, L"MIRIEL   Neutral Elf Mage, level 2"));
        Assert::IsTrue   (HasText (file, L"Status Dead   HP 0/6   Gold 0"));
        Assert::IsFalse  (HasText (file, L"UNSET"));
    }


    //  Three attributes to a word, five bits each, from offset 44.
    TEST_METHOD (Decode_ListsTheAttributes)
    {
        std::vector<Byte>  bytes = MakeRoster();
        DecodedFile        file;
        std::wstring       error;
        std::wstring       shorter;



        PutWord (bytes, 44, 16 | (9 << 5) | (6 << 10));
        PutWord (bytes, 46, 8 | (11 << 5) | (18 << 10));

        AssertSucceeded (WizardryRoster::Decode (bytes, MakeFacts ("PLAYER.DATA"), DecodeOptions(), file, error));

        Assert::IsTrue (HasText (file, L"Strength\u00A016   I.Q.\u00A09   Piety\u00A06   Vitality\u00A08   Agility\u00A011   Luck\u00A018"));

        for (const Paragraph & paragraph : FlattenRecordTables (file.paragraphs))
        {
            for (const Run & run : paragraph.shortRuns)
            {
                shorter += run.text;
            }

            if (!shorter.empty())
            {
                break;
            }
        }

        Assert::AreEqual (std::wstring (L"Str\u00A016   I.Q.\u00A09   Pie\u00A06   Vit\u00A08   Agi\u00A011   Luc\u00A018"), shorter);
    }


    TEST_METHOD (Decode_ListsTheMarksAndDeaths)
    {
        std::vector<Byte>  bytes = MakeRoster();
        DecodedFile        file;
        std::wstring       error;



        PutWord (bytes, 162, 34);
        PutWord (bytes, 164, 2);
        PutWord (bytes, 168, 3);

        AssertSucceeded (WizardryRoster::Decode (bytes, MakeFacts ("PLAYER.DATA"), DecodeOptions(), file, error));

        Assert::IsTrue (HasText (file, L"Age\u00A020   Exp\u00A0500   Marks\u00A020,034   RIP\u00A03"));
        Assert::IsTrue (HasText (file, L"Age\u00A025   Exp\u00A00   Marks\u00A00   RIP\u00A00"));
    }


    //  The roster with ALDRIC out in the maze on level 1, in block 5 at (1, 2), and
    //  MIRIEL, dead, in town.
    static std::vector<Byte> MakeRosterInMaze()
    {
        std::vector<Byte>  bytes = MakeRoster();



        PutWord (bytes, WizardryMaze::kLocationAt, 0x0551);

        return bytes;
    }


    //  The run with this text in the roster's cards, or null.
    static const Run * FindRun (const std::vector<Paragraph> & paragraphs, const wchar_t * text)
    {
        for (const Paragraph & paragraph : paragraphs)
        {
            for (const Run & run : paragraph.runs)
            {
                if (run.text == text)
                {
                    return &run;
                }
            }
        }

        return nullptr;
    }


    //  With a square in the maze the status is Out, in the maze, except for
    //  a dead character.
    TEST_METHOD (Decode_PlayerData_HasWhoIsOutInTheMaze)
    {
        std::vector<Byte>       bytes = MakeRosterInMaze();
        DecodedFile             file;
        std::wstring            error;
        std::vector<Paragraph>  cards;
        const Run *             out   = nullptr;



        PutWord (bytes, 2 * WizardryRoster::kCharacterBytes + WizardryMaze::kLocationAt, 0x0551);
        AssertSucceeded (WizardryRoster::Decode (bytes, MakeFacts ("PLAYER.DATA"), DecodeOptions(), file, error));

        cards = FlattenRecordTables (file.paragraphs);
        out   = FindRun (cards, L"Out, in the maze");

        Assert::IsTrue (HasText (file, L"Status Out, in the maze   HP 20/20   Gold 12,345"));
        Assert::IsTrue (HasText (file, L"Status Dead   HP 0/6   Gold 0"));
        Assert::IsTrue (out != nullptr && out->color == RunColor::Bad);
    }


    //  The word at 38 is the active party's flag, and it has no status here.
    TEST_METHOD (Decode_PlayerData_ActivePartyInTownIsOk)
    {
        std::vector<Byte>  bytes = MakeRoster();
        DecodedFile        file;
        std::wstring       error;



        PutWord (bytes, 38, 1);
        AssertSucceeded (WizardryRoster::Decode (bytes, MakeFacts ("PLAYER.DATA"), DecodeOptions(), file, error));

        Assert::IsTrue (HasText (file, L"Status OK   HP 20/20   Gold 12,345"));
    }


    TEST_METHOD (Decode_PlayerData_DeadAndAshesAreRed)
    {
        for (int status : { WizardryCharacter::kStatusDead, WizardryCharacter::kStatusAshes, WizardryCharacter::kStatusStoned })
        {
            std::vector<Byte>       bytes  = MakeRoster();
            DecodedFile             file;
            std::wstring            error;
            std::vector<Paragraph>  cards;
            const Run *             living = nullptr;
            const Run *             dead   = nullptr;
            bool                    isRed  = status != WizardryCharacter::kStatusStoned;

            PutWord (bytes, 2 * WizardryRoster::kCharacterBytes + WizardryRoster::kStatusAt, status);
            AssertSucceeded (WizardryRoster::Decode (bytes, MakeFacts ("PLAYER.DATA"), DecodeOptions(), file, error));

            cards  = FlattenRecordTables (file.paragraphs);
            living = FindRun (cards, L"ALDRIC");
            dead   = FindRun (cards, L"MIRIEL");

            Assert::IsTrue (living != nullptr && living->color == RunColor::Text);
            Assert::IsTrue (dead   != nullptr && dead->color == (isRed ? RunColor::Bad : RunColor::Text));
        }
    }


    TEST_METHOD (Decode_PlayerDataWithTheDisk_ListsTheItems)
    {
        std::vector<Byte>  bytes = MakeRoster();
        std::vector<Byte>  disk  = WizardryVolumeBuilder::MakeDisk();
        DecodeOptions      options;
        DecodedFile        file;
        std::wstring       error;



        WizardryVolumeBuilder::PutItemNames (disk, { { "BROKEN ITEM", "BROKEN ITEM" }, { "SWORD", "LONG SWORD" } });
        PutWord (bytes, WizardryRoster::kItemCountAt,  4);
        PutWord (bytes, WizardryRoster::kItemsAt,      1);
        PutWord (bytes, WizardryRoster::kItemsAt + 2,  3);
        PutWord (bytes, WizardryRoster::kItemsAt + 4,  9);
        PutWord (bytes, WizardryRoster::kItemsAt + 6,  2);
        PutWord (bytes, WizardryRoster::kItemsAt + 8,  1);
        PutWord (bytes, WizardryRoster::kItemsAt + 10, 5);
        PutWord (bytes, WizardryRoster::kItemsAt + 12, 1);

        //  An item the game removed, in the slot past the count.
        PutWord (bytes, WizardryRoster::kItemsAt + 16, 1);
        PutWord (bytes, WizardryRoster::kItemsAt + 18, 7);
        options.diskSectors = disk;

        AssertSucceeded (WizardryRoster::Decode (bytes, MakeFacts ("PLAYER.DATA"), options, file, error));

        Assert::IsTrue (HasText (file, std::wstring (L"Equipped\tLong Sword, Sword ") + s_kpszSkull + L" cursed ? unidentified"));
        Assert::IsTrue (HasText (file, L"Carried\tItem 9, Sword ? unidentified"));
        Assert::IsTrue (HasText (file, L"Equipped\tNone"));
        Assert::IsTrue (HasText (file, L"Carried\tNone"));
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
        Assert::IsTrue   (HasText (file, L"The party   Door   Stairs   Darkness   Rock   Special square"));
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
        Assert::AreEqual (std::wstring (L"The party: ALDRIC"), party.lines[1].second);
        Assert::AreEqual (std::wstring (L"1 west, 9 south"), rock.lines[0].second);
        Assert::AreEqual (std::wstring (L"Rock"),            rock.lines[1].second);
        Assert::IsTrue   (maps[0]->pingX >= 0);
        Assert::IsTrue   (maps[1]->pingX < 0 && maps[2]->pingX < 0 && maps[3]->pingX < 0, L"one party");
    }


    //  Stairs at (129, 129) and a special square at (137, 138), where the
    //  party is. Both have their tooltip lines, and the squares are drawn
    //  differently from an empty one.
    TEST_METHOD (Decode_DrawsAWizardry5LevelsStairsAndSpecialSquares)
    {
        static constexpr int  kColumns = 32;
        static constexpr int  kRows    = 40;

        std::vector<Byte>               bytes = MakeRosterInMaze();
        std::vector<std::vector<Byte>>  sides { WizardryMazeBuilder::MakeSide (1) };
        DecodeOptions                   options;
        DecodedFile                     file;
        std::wstring                    error;
        std::vector<const Paragraph *>  maps;



        WizardryMazeBuilder::PutSpecial (sides[0], 35, 1,  0, 1, 1, 0);
        WizardryMazeBuilder::PutSpecial (sides[0], 62, 15, 5, 1, 2, 15000);
        WizardryMazeBuilder::PutSpecial (sides[0], 63, 9,  0, 5, 5, 723);

        options.otherDisks = sides;

        AssertSucceeded (WizardryRoster::Decode (bytes, MakeFacts ("PLAYER.DATA"), options, file, error));

        maps = GetMaps (file);

        Assert::AreEqual ((size_t) 2, maps.size());

        //  A square's tip and the pixel at its center, by its place.
        auto  getIndex = [] (int x, int y) { return (size_t) (kRows - 1 - (y - 120)) * kColumns + (size_t) (x - 128); };
        auto  getPixel = [&maps] (int x, int y)
        {
            const Paragraph  & map    = *maps[0];
            int                column = map.tipLeft + (x - 128) * map.tipCell + map.tipCell / 2;
            int                row    = map.tipTop + (kRows - 1 - (y - 120)) * map.tipCell + map.tipCell / 2;

            return map.picture[(size_t) row * (size_t) map.width + (size_t) column];
        };

        const PictureTip  & stairs = maps[0]->tips[getIndex (129, 129)];
        const PictureTip  & party  = maps[0]->tips[getIndex (137, 138)];
        const PictureTip  & pit    = maps[0]->tips[getIndex (133, 133)];

        Assert::AreEqual ((size_t) 2, stairs.lines.size());
        Assert::AreEqual (std::wstring (L"0 east, 0 north"),  stairs.lines[0].second);
        Assert::AreEqual (std::wstring (L"Stairs"),           stairs.lines[1].second);
        Assert::AreEqual (stairs.lines[1].first,              getPixel (129, 129));

        Assert::AreEqual ((size_t) 2, pit.lines.size());
        Assert::AreEqual (std::wstring (L"Special square"),   pit.lines[1].second);
        Assert::AreEqual (pit.lines[1].first,                 getPixel (133, 133));
        Assert::IsTrue   (getPixel (130, 130) != getPixel (129, 129) && getPixel (130, 130) != getPixel (133, 133));

        Assert::AreEqual ((size_t) 3, party.lines.size());
        Assert::AreEqual (std::wstring (L"The party: ALDRIC"), party.lines[1].second);
        Assert::AreEqual (std::wstring (L"Special square"),    party.lines[2].second);
    }


    //  Block 0 is dark, since every side in it is open, and block 1 isn't.
    //  The stairs in the dark have the stairs' color and both lines.
    TEST_METHOD (Decode_DrawsAWizardry5LevelsDarkness)
    {
        static constexpr int  kColumns = 32;
        static constexpr int  kRows    = 40;

        std::vector<Byte>               bytes = MakeRosterInMaze();
        std::vector<std::vector<Byte>>  sides { WizardryMazeBuilder::MakeSide (1) };
        DecodeOptions                   options;
        DecodedFile                     file;
        std::wstring                    error;
        std::vector<const Paragraph *>  maps;



        WizardryMazeBuilder::PutSpecial (sides[0], 35, 1, 0, 1, 1, 0);
        WizardryMazeBuilder::PutDark    (sides[0], 0, 0, 2, 2);

        options.otherDisks = sides;

        AssertSucceeded (WizardryRoster::Decode (bytes, MakeFacts ("PLAYER.DATA"), options, file, error));

        maps = GetMaps (file);

        Assert::AreEqual ((size_t) 2, maps.size());

        auto  getTip   = [&maps] (int x, int y) { return maps[0]->tips[(size_t) (kRows - 1 - (y - 120)) * kColumns + (size_t) (x - 128)]; };
        auto  getPixel = [&maps] (int x, int y)
        {
            const Paragraph  & map    = *maps[0];
            int                column = map.tipLeft + (x - 128) * map.tipCell + map.tipCell / 2;
            int                row    = map.tipTop + (kRows - 1 - (y - 120)) * map.tipCell + map.tipCell / 2;

            return map.picture[(size_t) row * (size_t) map.width + (size_t) column];
        };

        const PictureTip  dark   = getTip (132, 132);
        const PictureTip  stairs = getTip (129, 129);

        Assert::AreEqual ((size_t) 2, dark.lines.size());
        Assert::AreEqual (std::wstring (L"Darkness"), dark.lines[1].second);
        Assert::AreEqual (dark.lines[1].first,        getPixel (132, 132));
        Assert::AreEqual ((size_t) 1, getTip (138, 130).lines.size());
        Assert::IsTrue   (getPixel (138, 130) != getPixel (132, 132));

        Assert::AreEqual ((size_t) 3, stairs.lines.size());
        Assert::AreEqual (std::wstring (L"Stairs"),   stairs.lines[1].second);
        Assert::AreEqual (std::wstring (L"Darkness"), stairs.lines[2].second);
        Assert::AreEqual (stairs.lines[1].first,      getPixel (129, 129));
    }


    //  Wizardry IV's slots: 1 and 3 at (9, 5) and 2 at (4, 7) on level 11, 5
    //  on level 2, and the rest free.
    static std::vector<Byte> MakeSlotsInMaze()
    {
        using Slots = WizardrySaveSlotBuilder;

        std::vector<Byte>  bytes = Slots::MakeFile();



        for (int slot : { 0, 1, 2, 4 })
        {
            Slots::FillSlot (bytes, slot);
        }

        Slots::PutWord (bytes, 1, 270, 4);
        Slots::PutWord (bytes, 1, 272, 7);
        Slots::PutWord (bytes, 2, 276, 0);
        Slots::PutWord (bytes, 4, 274, 2);

        return bytes;
    }


    //  Level 11's map, from side B, with its saved games marked. Level 2 has a
    //  saved game and no side, so it has a line. The other levels have
    //  neither.
    TEST_METHOD (Decode_WerdnaData_DrawsTheLevelsWithTheirSlots)
    {
        std::vector<Byte>               disk  = WizardryMazeBuilder::MakeWizardry4Disk();
        std::vector<std::vector<Byte>>  sides { WizardryMazeBuilder::MakeWizardry4Side (2, 262, WizardryMazeBuilder::MakeWizardry4Level()) };
        DecodeOptions                   options;
        DecodedFile                     file;
        std::wstring                    error;
        std::vector<const Paragraph *>  maps;
        auto                            getTip = [&maps] (int x, int y) { return maps[0]->tips[(size_t) (19 - y) * 20 + (size_t) x].lines; };



        options.diskSectors = disk;
        options.otherDisks  = sides;

        AssertSucceeded (WizardryRoster::Decode (MakeSlotsInMaze(), MakeFacts ("WERDNA.DATA"), options, file, error));

        maps = GetMaps (file);

        Assert::AreEqual ((size_t) 1, maps.size());
        Assert::IsTrue   (HasText (file, L"Level 10"));
        Assert::IsTrue   (HasText (file, L"Saved game   Door   Stairs   Darkness   Rock or water   Fight zone   Special square"));
        Assert::IsTrue   (HasText (file, L"Save slot 5 is on level 1. That level's map is on disk side C. Add that side's disk image to this folder to see the map."));
        Assert::IsFalse  (HasText (file, L"Level 0"));

        Assert::AreEqual ((size_t) 4, getTip (9, 5).size());
        Assert::AreEqual (std::wstring (L"9 east, 5 north"),          getTip (9, 5)[0].second);
        Assert::AreEqual (std::wstring (L"Save slot 1, facing South"), getTip (9, 5)[1].second);
        Assert::AreEqual (std::wstring (L"Save slot 3, facing North"), getTip (9, 5)[2].second);
        Assert::AreEqual (std::wstring (L"Door to the east"),          getTip (9, 5)[3].second);
        Assert::AreEqual (std::wstring (L"Save slot 2, facing South"), getTip (4, 7)[1].second);
        Assert::AreEqual (std::wstring (L"Stairs"),                    getTip (1, 0)[1].second);
        Assert::AreEqual ((size_t) 1, getTip (10, 9).size(), L"a free slot's square isn't marked");
        Assert::IsTrue   (maps[0]->GetTipAt (maps[0]->pingX, maps[0]->pingY)->lines == getTip (9, 5), L"the first slot");
    }


    //  The marks for one slot, another slot and two slots are three pictures.
    TEST_METHOD (Decode_WerdnaData_MarksHaveTheSlotsNumbers)
    {
        using Slots = WizardrySaveSlotBuilder;

        std::vector<Byte>                   disk  = WizardryMazeBuilder::MakeWizardry4Disk();
        std::vector<std::vector<Byte>>      sides { WizardryMazeBuilder::MakeWizardry4Side (2, 262, WizardryMazeBuilder::MakeWizardry4Level()) };
        std::set<std::vector<uint32_t>>     pictures;
        std::vector<std::vector<int>>       cases { { 0 }, { 1 }, { 0, 1 } };
        DecodeOptions                       options;



        options.diskSectors = disk;
        options.otherDisks  = sides;

        for (const std::vector<int> & used : cases)
        {
            std::vector<Byte>  bytes = Slots::MakeFile();
            DecodedFile        file;
            std::wstring       error;

            for (int slot : used)
            {
                Slots::FillSlot (bytes, slot);
            }

            AssertSucceeded (WizardryRoster::Decode (bytes, MakeFacts ("WERDNA.DATA"), options, file, error));
            Assert::AreEqual ((size_t) 1, GetMaps (file).size());
            pictures.insert (GetMaps (file)[0]->picture);
        }

        Assert::AreEqual (cases.size(), pictures.size());
    }


    //  With no side of the maze in the folder, one line for each level with a
    //  saved game.
    TEST_METHOD (Decode_WerdnaDataWithoutTheSides_HasTheSidesToAdd)
    {
        std::vector<Byte>  disk = WizardryMazeBuilder::MakeWizardry4Disk();
        DecodeOptions      options;
        DecodedFile        file;
        std::wstring       error;



        options.diskSectors = disk;

        AssertSucceeded (WizardryRoster::Decode (MakeSlotsInMaze(), MakeFacts ("WERDNA.DATA"), options, file, error));

        Assert::IsTrue  (HasText (file, L"Save slots 1, 2, and 3 are on level 10. That level's map is on disk side B. Add that side's disk image to this folder to see the map."));
        Assert::IsTrue  (HasText (file, L"Save slot 5 is on level 1. That level's map is on disk side C. Add that side's disk image to this folder to see the map."));
        Assert::IsFalse (HasText (file, L"Saved game   Door"));
        Assert::IsTrue  (GetMaps (file).empty());
    }


    //  Until the sides are read, each level has its heading, in the order of
    //  the number the game displays, and no line has a side to add.
    TEST_METHOD (Decode_WerdnaDataWithSidesPending_HasEachHeading)
    {
        std::vector<Byte>          disk = WizardryMazeBuilder::MakeWizardry4Disk();
        DecodeOptions              options;
        DecodedFile                file;
        std::wstring               error;
        std::vector<std::wstring>  texts;



        options.diskSectors     = disk;
        options.areSidesPending = true;

        AssertSucceeded (WizardryRoster::Decode (MakeSlotsInMaze(), MakeFacts ("WERDNA.DATA"), options, file, error));

        texts = GetTexts (file);
        std::erase_if (texts, [] (const std::wstring & text) { return !text.starts_with (L"Level "); });

        Assert::AreEqual ((size_t) 14, texts.size());
        Assert::AreEqual (std::wstring (L"Level -2"), texts[0]);
        Assert::AreEqual (std::wstring (L"Level -1"), texts[1]);
        Assert::AreEqual (std::wstring (L"Level 0"),  texts[2]);
        Assert::AreEqual (std::wstring (L"Level 11"), texts[13]);
        Assert::IsFalse  (HasText (file, L"Save slot 5 is on level 1. That level's map is on disk side C. Add that side's disk image to this folder to see the map."));
        Assert::IsTrue   (GetMaps (file).empty());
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


    //  A second party on level 1 and one on level 3, with no side for level 3.
    TEST_METHOD (Decode_SeveralParties_AreEachMarkedWithTheirNumber)
    {
        std::vector<Byte>               bytes = MakeRosterInMaze();
        std::vector<std::vector<Byte>>  sides { WizardryMazeBuilder::MakeSide (1) };
        size_t                          mage  = 2 * WizardryRoster::kCharacterBytes;
        size_t                          extra = 3 * WizardryRoster::kCharacterBytes;
        DecodeOptions                   options;
        DecodedFile                     file;
        std::wstring                    error;
        std::vector<std::wstring>       marked;



        PutWord (bytes, mage  + WizardryMaze::kLocationAt, 0x0550);
        PutName (bytes, extra + WizardryRoster::kNameAt,   "CORA");
        PutWord (bytes, extra + WizardryRoster::kStatusAt, 0);
        PutWord (bytes, extra + WizardryMaze::kLocationAt, 0x0D51);

        options.otherDisks = sides;

        AssertSucceeded (WizardryRoster::Decode (bytes, MakeFacts ("PLAYER.DATA"), options, file, error));

        for (const Paragraph * map : GetMaps (file))
        {
            for (const PictureTip & tip : map->tips)
            {
                if (tip.lines.size() > 1 && tip.lines[1].second.starts_with (L"Party "))
                {
                    marked.push_back (tip.lines[1].second);
                }
            }
        }

        Assert::IsTrue   (HasText (file, L"Party 1: Level 1, 7 east, 9 north"));
        Assert::IsTrue   (HasText (file, L"Party 2: Level 1, 8 east, 9 north"));
        Assert::IsTrue   (HasText (file, L"Party 3: Level 3. That level's map is on disk side D. Add that side's disk image to this folder to see the map."));
        Assert::IsTrue   (HasText (file, L"Party   Door   Stairs   Darkness   Rock   Special square"));
        Assert::AreEqual ((size_t) 2, marked.size());
        Assert::IsTrue   (marked[0].starts_with (L"Party 1: "));
        Assert::AreEqual (std::wstring (L"Party 2: ALDRIC"), marked[1]);
    }


    //  Without the side, a line has the party's level and which disk side to
    //  put beside the saved game.
    TEST_METHOD (Decode_PartyInMazeWithoutItsSide_HasTheLevel)
    {
        std::vector<Byte>  bytes = MakeRosterInMaze();
        DecodedFile        file;
        std::wstring       error;



        AssertSucceeded (WizardryRoster::Decode (bytes, MakeFacts ("PLAYER.DATA"), DecodeOptions(), file, error));

        Assert::IsTrue (HasText (file, L"Party: Level 1. That level's map is on disk side B. Add that side's disk image to this folder to see the map."));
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

        Assert::IsTrue (HasText (file, L"Party: Level 1. That level's map is on disk side B. Add that side's disk image to this folder to see the map."));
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
        Assert::IsTrue   (HasText (file, L"Door   Stairs   Darkness   Rock   Special square"));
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
