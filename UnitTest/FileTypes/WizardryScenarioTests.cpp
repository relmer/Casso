#include "Pch.h"
#include "../EhmTestHelper.h"
#include "Core/TextEncoding.h"
#include "FileTypes/FileFormatTable.h"
#include "FileTypes/WizardryScenario.h"
#include "FileTypes/WizardryText.h"
#include "Core/UnicodeSymbols.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "WizardryScenarioBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenarioTests
//
//  WizardryScenarioBuilder's SCENARIO.DATA, decoded. The real scenarios are in
//  ScenarioTests/GameDataTests.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (WizardryScenarioTests)
{
public:

    static FileFacts MakeFacts (const char * name)
    {
        FileFacts  facts;



        facts.volume = VolumeKind::Pascal;
        facts.name   = name;

        return facts;
    }


    static std::wstring GetText (const Paragraph & paragraph)
    {
        std::wstring  text;

        for (const Run & run : paragraph.runs)
        {
            text += run.text;
        }

        return text;
    }


    //  Each paragraph's text, its runs joined, the roster's table as its
    //  cards and details.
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


    //  The paragraph whose text is `text`, which must be there.
    static Paragraph FindParagraph (const DecodedFile & file, const std::wstring & text)
    {
        std::vector<std::wstring>  texts = GetTexts (file);
        auto                       found = std::find (texts.begin(), texts.end(), text);

        Assert::IsTrue (found != texts.end(), text.c_str());

        return FlattenRecordTables (file.paragraphs)[(size_t) (found - texts.begin())];
    }


    //  The roster's table, which must be there.
    static const RecordTable & FindRoster (const DecodedFile & file)
    {
        auto  table = std::find_if (file.paragraphs.begin(), file.paragraphs.end(), [] (const Paragraph & p) { return p.table != nullptr; });

        Assert::IsTrue (table != file.paragraphs.end(), L"The roster is a table");

        return *table->table;
    }


    TEST_METHOD (Matches_ByNameAndTableOfContents)
    {
        std::vector<Byte>  bytes  = WizardryScenarioBuilder::MakeScenario();
        std::vector<Byte>  broken = bytes;



        WizardryScenarioBuilder::PutWord (broken, 42 + 2 * WizardryScenario::kZoneMonster, 7);

        Assert::IsTrue  (WizardryScenario::Matches (MakeFacts ("SCENARIO.DATA"), bytes));
        Assert::IsFalse (WizardryScenario::Matches (MakeFacts ("SCENARIO.MESGS"), bytes));
        Assert::IsFalse (WizardryScenario::Matches (MakeFacts ("SCENARIO.DATA"), broken), L"seven monsters don't fit two blocks");
    }


    //  The saved game: a block for each character, with its items under it
    //  by name and marked, and none of the scenario's monsters or items. A
    //  deleted character isn't listed.
    TEST_METHOD (Decode_ListsTheRosterWithEachCharactersItems)
    {
        std::vector<Byte>  bytes = WizardryScenarioBuilder::MakeScenario();
        DecodedFile        file;
        std::wstring       error;



        AssertSucceeded (WizardryScenario::Decode (bytes, MakeFacts ("SCENARIO.DATA"), DecodeOptions(), file, error));

        Assert::IsTrue   (file.kind == DecodedFile::Kind::Document);
        Assert::AreEqual (std::wstring (L"Wizardry: TEST SCENARIO"), GetTexts (file)[0]);
        Assert::AreEqual (std::wstring (L"Saved game: 1 character"), GetTexts (file)[1]);

        const Paragraph &  gandalf = FindParagraph (file, L"GANDALF   Evil Elf Mage, level 13");
        const Paragraph &  sword   = FindParagraph (file, L"Equipped\tLong Sword");
        const Paragraph &  armor   = FindParagraph (file, L"Carried\tArmor ? unidentified");

        Assert::IsTrue (gandalf.runs[0].bold);
        Assert::IsTrue (HasText (file, L"Status OK   HP 40/52   Gold 14,321"));
        Assert::IsTrue (sword.runs[0].color == RunColor::Muted && sword.runs.size() == 3, L"a label, and an item with no state");
        Assert::IsTrue (armor.runs[2].italic && armor.runs[2].color == RunColor::Muted, L"one not identified is gray italics, by its unknown name");
        Assert::IsTrue (armor.runs[4].color == RunColor::Muted);
        Assert::IsFalse (HasText (file, L"DELETED"));
        Assert::IsTrue  (HasText (file, L"Level 1"), L"The level's map is there with no character in the maze");
        Assert::IsFalse (std::any_of (file.paragraphs.begin(), file.paragraphs.end(), [] (const Paragraph & p) { return p.pingX >= 0; }), L"and has no party");
        Assert::IsTrue  (file.notes.empty());
    }


    //  An equipped item in the slot past the count is left from an item the
    //  character no longer has.
    TEST_METHOD (Decode_ListsOnlyTheItemsInTheCount)
    {
        std::vector<Byte>  bytes     = WizardryScenarioBuilder::MakeScenario();
        size_t             character = WizardryScenarioBuilder::kCharacterBlock * WizardryScenario::kBlockBytes;
        DecodedFile        file;
        std::wstring       error;



        WizardryScenarioBuilder::PutWord (bytes, character + 60 + 2 * 8,     1);
        WizardryScenarioBuilder::PutWord (bytes, character + 60 + 2 * 8 + 4, 1);

        AssertSucceeded (WizardryScenario::Decode (bytes, MakeFacts ("SCENARIO.DATA"), DecodeOptions(), file, error));

        Assert::IsTrue (HasText (file, L"Equipped\tLong Sword"));
        Assert::IsTrue (HasText (file, L"Carried\tArmor ? unidentified"));
    }


    //  A character's saved square on a level: that level is drawn as a
    //  picture with the party's square marked.
    TEST_METHOD (Decode_DrawsTheLevelThePartyIsOn)
    {
        std::vector<Byte>  bytes     = WizardryScenarioBuilder::MakeScenario();
        size_t             character = WizardryScenarioBuilder::kCharacterBlock * WizardryScenario::kBlockBytes;
        DecodedFile        file;
        std::wstring       error;



        WizardryScenarioBuilder::PutWord (bytes, character + 40,  5);
        WizardryScenarioBuilder::PutWord (bytes, character + 200, 1);
        WizardryScenarioBuilder::PutWord (bytes, character + 202, 0);
        WizardryScenarioBuilder::PutWord (bytes, character + 204, 1);

        AssertSucceeded (WizardryScenario::Decode (bytes, MakeFacts ("SCENARIO.DATA"), DecodeOptions(), file, error));

        auto  map = std::find_if (file.paragraphs.begin(), file.paragraphs.end(), [] (const Paragraph & p) { return !p.picture.empty(); });

        Assert::IsTrue   (HasText (file, L"Party: Level 1, 1 east, 0 north"));
        Assert::IsTrue   (map != file.paragraphs.end());
        Assert::IsTrue   (map->canZoom, L"The map zooms and pans");
        Assert::IsTrue   (map->pingX > map->width / 16 && map->pingX < map->width / 8 && map->pingY > map->height - map->height / 16,
                          L"The ping is at the party's square, the second from the left in the bottom row");
        Assert::AreEqual (map->width, map->height);
        Assert::IsTrue   (FindParagraph (file, L"Status Dead   HP 40/52   Gold 14,321").runs[1].color == RunColor::Bad);
        Assert::IsTrue   (FindParagraph (file, L"GANDALF   Evil Elf Mage, level 13").runs[0].color == RunColor::Bad, L"A dead character's name is red");
        Assert::IsTrue   (FindRoster (file).records[0].cells[0].color == RunColor::Bad, L"in the table too");
        Assert::IsTrue   (map > std::find_if (file.paragraphs.begin(), file.paragraphs.end(), [] (const Paragraph & p) { return p.table != nullptr; }),
                          L"The map is below the roster");
        Assert::IsFalse  (HasText (file, L"The party is the gold circle."), L"No legend: the map has tips");
    }


    //  A map for each level in order, with the party on its level only.
    TEST_METHOD (Decode_DrawsEveryLevel)
    {
        std::vector<Byte>          bytes     = WizardryScenarioBuilder::MakeScenarioWithLevels (3);
        size_t                     character = WizardryScenarioBuilder::kCharacterBlock * WizardryScenario::kBlockBytes;
        DecodedFile                file;
        std::wstring               error;
        std::vector<std::wstring>  headings;
        std::vector<bool>          hasParty;



        WizardryScenarioBuilder::PutWord (bytes, character + 32,  1);
        WizardryScenarioBuilder::PutWord (bytes, character + 200, 4);
        WizardryScenarioBuilder::PutWord (bytes, character + 202, 5);
        WizardryScenarioBuilder::PutWord (bytes, character + 204, 2);

        AssertSucceeded (WizardryScenario::Decode (bytes, MakeFacts ("SCENARIO.DATA"), DecodeOptions(), file, error));

        for (size_t i = 1; i < file.paragraphs.size(); i++)
        {
            if (!file.paragraphs[i].picture.empty())
            {
                headings.push_back (GetText (file.paragraphs[i - 1]));
                hasParty.push_back (file.paragraphs[i].pingX >= 0);
            }
        }

        Assert::IsTrue (HasText (file, L"Party: Level 2, 4 east, 5 north"));
        Assert::IsTrue (headings == std::vector<std::wstring> { L"Level 1", L"Level 2", L"Level 3" });
        Assert::IsTrue (hasParty == std::vector<bool> { false, true, false });
        Assert::IsTrue (file.notes.empty());

        bytes.resize (bytes.size() - 2 * WizardryScenario::kBlockBytes);
        AssertSucceeded (WizardryScenario::Decode (bytes, MakeFacts ("SCENARIO.DATA"), DecodeOptions(), file, error));

        Assert::IsTrue (file.notes == std::vector<std::wstring> { L"The file ends before maze level 3." });
    }


    //  Each square of the map has a tip: where it is, what is on it, and its
    //  doors, each but the place with the color the map draws it in.
    TEST_METHOD (Decode_TheMapsSquaresHaveTips)
    {
        std::vector<Byte>  bytes     = WizardryScenarioBuilder::MakeScenario();
        size_t             character = WizardryScenarioBuilder::kCharacterBlock * WizardryScenario::kBlockBytes;
        DecodedFile        file;
        std::wstring       error;
        constexpr int      kCell     = 24;
        constexpr int      kBorder   = 4;



        WizardryScenarioBuilder::PutWord (bytes, character + 40,  5);
        WizardryScenarioBuilder::PutWord (bytes, character + 200, 1);
        WizardryScenarioBuilder::PutWord (bytes, character + 202, 0);
        WizardryScenarioBuilder::PutWord (bytes, character + 204, 1);

        AssertSucceeded (WizardryScenario::Decode (bytes, MakeFacts ("SCENARIO.DATA"), DecodeOptions(), file, error));

        auto  map = std::find_if (file.paragraphs.begin(), file.paragraphs.end(), [] (const Paragraph & p) { return !p.picture.empty(); });

        const PictureTip *  door   = map->GetTipAt (kBorder + kCell / 2,         kBorder + 19 * kCell + kCell / 2);
        const PictureTip *  stairs = map->GetTipAt (kBorder + kCell + kCell / 2, kBorder + 19 * kCell + kCell / 2);
        const PictureTip *  fight  = map->GetTipAt (kBorder + kCell / 2,         kBorder + 18 * kCell + kCell / 2);

        Assert::IsNotNull (door);
        Assert::AreEqual  (std::wstring (L"0 east, 0 north"), door->lines[0].second);
        Assert::AreEqual  (0u, door->lines[0].first, L"The place has no swatch");
        Assert::AreEqual  (std::wstring (L"Door to the east"), door->lines[1].second);
        Assert::AreNotEqual (0u, door->lines[1].first, L"and a door has its color");

        Assert::AreEqual  (std::wstring (L"The party: GANDALF"), stairs->lines[1].second);
        Assert::AreEqual  (std::wstring (L"Stairs"),    stairs->lines[2].second);
        Assert::AreEqual  (std::wstring (L"Fight zone"), fight->lines[1].second);
        Assert::IsNull    (map->GetTipAt (1, 1), L"The border has no tip");
    }


    //  The square at (x, y)'s center, and a point a few pixels in from its
    //  west side, in a map RenderLevel drew.
    static uint32_t Pixel (const std::vector<uint32_t> & bgra, int width, int x, int y, int dx, int dy)
    {
        constexpr int  kCell   = 24;
        constexpr int  kBorder = 4;

        return bgra[(size_t) (kBorder + (19 - y) * kCell + dy) * (size_t) width + (size_t) (kBorder + x * kCell + dx)];
    }


    static void PutCharacter (std::vector<Byte> & bytes, int index, const char * name, int x, int y, int level)
    {
        size_t  at = WizardryScenarioBuilder::kCharacterBlock * WizardryScenario::kBlockBytes + (size_t) index * WizardryScenario::kCharacterBytes;



        WizardryScenarioBuilder::PutString (bytes, at, name);
        WizardryScenarioBuilder::PutWord   (bytes, at + 40,  5);
        WizardryScenarioBuilder::PutWord   (bytes, at + 200, x);
        WizardryScenarioBuilder::PutWord   (bytes, at + 202, y);
        WizardryScenarioBuilder::PutWord   (bytes, at + 204, level);
    }


    //  The parties are numbered by level and square, not in the roster's
    //  order. BELLA and DORA are on one square.
    TEST_METHOD (Decode_SeveralParties_AreEachMarkedWithTheirNumber)
    {
        std::vector<Byte>               bytes = WizardryScenarioBuilder::MakeScenarioWithLevels (2);
        DecodedFile                     file;
        std::wstring                    error;
        std::vector<const Paragraph *>  maps;
        auto                            tip   = [&maps] (size_t map, int x, int y) { return maps[map]->tips[(size_t) (19 - y) * 20 + (size_t) x].lines; };



        WizardryScenarioBuilder::PutWord (bytes, 58 + 2 * WizardryScenario::kZoneCharacter, 4);
        PutCharacter (bytes, 0, "ALAN",  4, 5, 2);
        PutCharacter (bytes, 1, "BELLA", 7, 3, 1);
        PutCharacter (bytes, 2, "CARL",  2, 9, 1);
        PutCharacter (bytes, 3, "DORA",  7, 3, 1);

        AssertSucceeded (WizardryScenario::Decode (bytes, MakeFacts ("SCENARIO.DATA"), DecodeOptions(), file, error));

        for (const Paragraph & paragraph : file.paragraphs)
        {
            if (!paragraph.picture.empty())
            {
                maps.push_back (&paragraph);
            }
        }

        Assert::IsTrue   (HasText (file, L"Party 1: Level 1, 2 east, 9 north"));
        Assert::IsTrue   (HasText (file, L"Party 2: Level 1, 7 east, 3 north"));
        Assert::IsTrue   (HasText (file, L"Party 3: Level 2, 4 east, 5 north"));
        Assert::IsTrue   (HasText (file, L"Party   Door   Stairs   Darkness   Rock or water   Fight zone   Special square"));
        Assert::AreEqual ((size_t) 2, maps.size());
        Assert::AreEqual (std::wstring (L"Party 1: CARL"),        tip (0, 2, 9)[1].second);
        Assert::AreEqual (std::wstring (L"Party 2: BELLA, DORA"), tip (0, 7, 3)[1].second);
        Assert::AreEqual (std::wstring (L"Party 3: ALAN"),        tip (1, 4, 5)[1].second);
        Assert::AreEqual (0xFF12B05Au, tip (0, 7, 3)[1].first, L"the circle's color");
        Assert::AreEqual (4 + 2 * 24 + 12, maps[0]->pingX, L"the first party on the level");

        //  The middle of the 1 and of the 2, and a dot beside the 1 that the
        //  2 has. The circles are green.
        Assert::AreEqual (0xFFFFFFFFu, Pixel (maps[0]->picture, maps[0]->width, 2, 9, 12, 12));
        Assert::AreEqual (0xFF12B05Au, Pixel (maps[0]->picture, maps[0]->width, 2, 9, 9,  12));
        Assert::AreEqual (0xFFFFFFFFu, Pixel (maps[0]->picture, maps[0]->width, 7, 3, 9,  12));
        Assert::AreEqual (0xFF12B05Au, Pixel (maps[0]->picture, maps[0]->width, 7, 3, 12, 6));
    }


    //  The only party has no number, and a long list of members has a line
    //  for each six.
    TEST_METHOD (MakeLevelMap_OneParty_HasNoNumberAndListsItsMembers)
    {
        std::vector<Byte>          bytes = WizardryScenarioBuilder::MakeScenario();
        WizardryScenario::Contents contents;
        WizardryScenario::Party    party;
        Paragraph                  map;



        party.square = { 5, 5, 1, 0 };
        party.names  = { L"A", L"B", L"C", L"D", L"E", L"F", L"G" };

        Assert::IsTrue (WizardryScenario::ReadContents (bytes, contents));
        Assert::IsTrue (WizardryScenario::MakeLevelMap (bytes, contents, 1, { party }, map));

        const PictureTip &  tip = map.tips[(size_t) (19 - 5) * 20 + 5];

        Assert::AreEqual ((size_t) 3, tip.lines.size());
        Assert::AreEqual (std::wstring (L"The party: A, B, C, D, E, F,"), tip.lines[1].second);
        Assert::AreEqual (std::wstring (L"G"), tip.lines[2].second);
        Assert::AreEqual (0u, tip.lines[2].first);
        Assert::AreEqual (0xFF12B05Au, Pixel (map.picture, map.width, 5, 5, 12, 12), L"no number in the circle");
    }


    //  A number of two digits is drawn in the middle of the circle.
    TEST_METHOD (MakeLevelMap_PartyTen_HasBothDigits)
    {
        std::vector<Byte>          bytes = WizardryScenarioBuilder::MakeScenario();
        WizardryScenario::Contents contents;
        WizardryScenario::Party    party;
        Paragraph                  map;



        party.number = 10;
        party.square = { 5, 5, 1, 0 };
        party.names  = { L"A" };

        Assert::IsTrue   (WizardryScenario::ReadContents (bytes, contents));
        Assert::IsTrue   (WizardryScenario::MakeLevelMap (bytes, contents, 1, { party }, map));
        Assert::AreEqual (0xFFFFFFFFu, Pixel (map.picture, map.width, 5, 5, 8,  12), L"the 1");
        Assert::AreEqual (0xFFFFFFFFu, Pixel (map.picture, map.width, 5, 5, 13, 12), L"the left of the 0");
        Assert::AreEqual (0xFF12B05Au, Pixel (map.picture, map.width, 5, 5, 15, 12), L"the middle of the 0");
        Assert::AreEqual (0xFFFFFFFFu, Pixel (map.picture, map.width, 5, 5, 17, 12), L"the right of the 0");
    }


    //  Wizardry III adds 1000 to the item number of what a new character buys.
    //  Such a character in an active party has the in-maze flag and no square,
    //  and there is a line about that.
    TEST_METHOD (Decode_ItemNumberPast1000_AndAnActiveParty)
    {
        std::vector<Byte>  bytes     = WizardryScenarioBuilder::MakeScenario();
        size_t             character = WizardryScenarioBuilder::kCharacterBlock * WizardryScenario::kBlockBytes;
        DecodedFile        file;
        std::wstring       error;



        WizardryScenarioBuilder::PutWord (bytes, character + 32, 1);
        WizardryScenarioBuilder::PutWord (bytes, character + 66, 1000);

        AssertSucceeded (WizardryScenario::Decode (bytes, MakeFacts ("SCENARIO.DATA"), DecodeOptions(), file, error));

        Assert::IsTrue (HasText (file, L"Equipped\tLong Sword"), L"Item 1000 is item 0");
        Assert::IsTrue (HasText (file, L"Status In a party   HP 40/52   Gold 14,321"));
        Assert::IsTrue (HasText (file, L"A party was active when the disk was last saved, in the castle or in the maze, and no square is saved for it. To return it to town, choose Recover in the boot disk's Utilities menu."));
    }


    TEST_METHOD (Decode_TheInMazeFlagWithASquareIsOut)
    {
        std::vector<Byte>  bytes     = WizardryScenarioBuilder::MakeScenario();
        size_t             character = WizardryScenarioBuilder::kCharacterBlock * WizardryScenario::kBlockBytes;
        DecodedFile        file;
        std::wstring       error;



        WizardryScenarioBuilder::PutWord (bytes, character + 32,  1);
        WizardryScenarioBuilder::PutWord (bytes, character + 204, 1);

        AssertSucceeded (WizardryScenario::Decode (bytes, MakeFacts ("SCENARIO.DATA"), DecodeOptions(), file, error));

        Assert::IsTrue (HasText (file, L"Status Out, in the maze   HP 40/52   Gold 14,321"));
    }


    //  The builder's level has a door between (0, 0) and (1, 0), an open side
    //  between (0, 0) and (0, 1), and walls around the edge.
    TEST_METHOD (FindRoom_StopsAtWallsAndDoors)
    {
        std::vector<Byte>           bytes = WizardryScenarioBuilder::MakeScenario();
        size_t                      maze  = WizardryScenarioBuilder::kMazeBlock * WizardryScenario::kBlockBytes;
        WizardryScenario::Contents  contents;
        std::vector<bool>           room;



        WizardryScenarioBuilder::PutPacked (bytes, maze + 360, 6, 2, 0, 0, 1);

        Assert::IsTrue (WizardryScenario::ReadContents (bytes, contents));

        room = WizardryScenario::FindRoom (bytes, contents, 1, 0, 0);
        Assert::AreEqual ((size_t) (WizardryScenario::kMazeSide * WizardryScenario::kMazeSide), room.size());
        Assert::AreEqual ((ptrdiff_t) 1, std::count (room.begin(), room.end(), true), L"a door, and walls on the other sides");
        Assert::IsTrue   (room[0]);

        room = WizardryScenario::FindRoom (bytes, contents, 1, 5, 5);
        Assert::AreEqual ((ptrdiff_t) room.size(), std::count (room.begin(), room.end(), true), L"the south side of (0, 1) is open");

        Assert::IsTrue (WizardryScenario::FindRoom (bytes, contents, 2, 0, 0).empty());
        Assert::IsTrue (WizardryScenario::FindRoom (bytes, contents, 1, -1, 0).empty());
    }


    //  The roster as a table: a column for each of the character's facts,
    //  and the inventory under the character in either form.
    TEST_METHOD (Decode_TheRosterIsATable)
    {
        std::vector<Byte>  bytes = WizardryScenarioBuilder::MakeScenario();
        DecodedFile        file;
        std::wstring       error;



        AssertSucceeded (WizardryScenario::Decode (bytes, MakeFacts ("SCENARIO.DATA"), DecodeOptions(), file, error));

        const RecordTable &  roster = FindRoster (file);

        Assert::AreEqual ((size_t) 10, roster.headings.size());
        Assert::AreEqual (std::wstring (L"Age"), roster.headings[7]);
        Assert::AreEqual (std::wstring (L"Name"), roster.headings[0]);
        Assert::AreEqual ((size_t) 1, roster.records.size(), L"The deleted character isn't a record");
        Assert::AreEqual (std::wstring (L"GANDALF"), roster.records[0].cells[0].text);
        Assert::IsTrue   (roster.records[0].cells[0].bold);
        Assert::AreEqual (std::wstring (L"Mage"),  roster.records[0].cells[3].text);
        Assert::AreEqual (std::wstring (L"40/52"), roster.records[0].cells[6].text);
        Assert::AreEqual ((size_t) 4, roster.records[0].details.size(), L"The attributes, the age and experience, and a line for each list of items");
    }


    //  A line before the items, only for a character with an award.
    TEST_METHOD (Decode_ListsTheAwardsOfACharacterWithAny)
    {
        std::vector<Byte>  bytes  = WizardryScenarioBuilder::MakeScenario();
        size_t             awards = WizardryScenarioBuilder::kCharacterBlock * WizardryScenario::kBlockBytes + 206;
        DecodedFile        file;
        std::wstring       error;



        WizardryScenarioBuilder::PutWord (bytes, awards, 0x0803);
        AssertSucceeded (WizardryScenario::Decode (bytes, MakeFacts ("SCENARIO.DATA"), DecodeOptions(), file, error));

        Assert::IsTrue   (HasText (file, L"Awards\t> (completed Wizardry I), ! (bit 1), K (Knight of Llylgamyn)"));
        Assert::AreEqual ((size_t) 5, FindRoster (file).records[0].details.size());
        Assert::AreEqual (std::wstring (L"Awards"), FindRoster (file).records[0].details[2].runs[0].text);

        WizardryScenarioBuilder::PutWord (bytes, awards, 0);
        AssertSucceeded (WizardryScenario::Decode (bytes, MakeFacts ("SCENARIO.DATA"), DecodeOptions(), file, error));

        Assert::AreEqual ((size_t) 4, FindRoster (file).records[0].details.size());
    }


    TEST_METHOD (GetItemCase_HasACapitalForEachWord)
    {
        Assert::AreEqual (std::wstring (L"Sword of Fire"),   WizardryText::GetItemCase (L"SWORD OF FIRE"));
        Assert::AreEqual (std::wstring (L"Chain Mail +1"),   WizardryText::GetItemCase (L"CHAIN MAIL +1"));
        Assert::AreEqual (std::wstring (L"Anti-Magic Ring"), WizardryText::GetItemCase (L"ANTI-MAGIC RING"));
        Assert::AreEqual (std::wstring (L"Blade Cusinart'"), WizardryText::GetItemCase (L"BLADE CUSINART'"));
        Assert::AreEqual (std::wstring (L"Werdna's Amulet"), WizardryText::GetItemCase (L"WERDNA'S AMULET"));
        Assert::AreEqual (std::wstring (L"Scroll II"),       WizardryText::GetItemCase (L"SCROLL II"));
        Assert::AreEqual (std::wstring (L"Item 9"),          WizardryText::GetItemCase (L"Item 9"));
    }


    TEST_METHOD (ToTitleCase)
    {
        Assert::AreEqual (std::wstring (L"Human"),  WizardryScenario::ToTitleCase (L"HUMAN"));
        Assert::AreEqual (std::wstring (L"P-lyze"), WizardryScenario::ToTitleCase (L"P-LYZE"));
        Assert::AreEqual (std::wstring (L"OK"),     WizardryScenario::ToTitleCase (L"OK"));
    }


    TEST_METHOD (RenderLevel_DrawsWallsDoorsStairsFightZones)
    {
        std::vector<Byte>      bytes  = WizardryScenarioBuilder::MakeScenario();
        std::vector<uint32_t>  bgra;
        int                    width  = 0;
        int                    height = 0;



        WizardryScenario::RenderLevel (std::span<const Byte> (bytes).subspan (WizardryScenarioBuilder::kMazeBlock * WizardryScenario::kBlockBytes, WizardryScenario::kMazeBytes), bgra, width, height);

        Assert::AreEqual (24 * 20 + 9, width);
        Assert::AreEqual (0xFF202020u, Pixel (bgra, width, 0,  0, 0,  12), L"the wall west of (0, 0)");
        Assert::AreEqual (0xFFC0601Au, Pixel (bgra, width, 0,  0, 24, 12), L"the door east of (0, 0), brown in the middle");
        Assert::AreEqual (0xFFCFE0FFu, Pixel (bgra, width, 1,  0, 8,  8),  L"the stairs at (1, 0)");
        Assert::AreEqual (0xFFFBE0E0u, Pixel (bgra, width, 0,  1, 8,  8),  L"the fight zone at (0, 1)");
        Assert::AreEqual (0xFFFFFFFFu, Pixel (bgra, width, 10, 10, 12, 12), L"an empty square");
    }


    TEST_METHOD (GetTitle_TheRomanNumeralAndTheTitle)
    {
        Assert::AreEqual (std::wstring (L"Wizardry I: Proving Grounds of the Mad Overlord"), WizardryScenario::GetTitle (L"PROVING GROUNDS OF THE MAD OVERLORD!"));
        Assert::AreEqual (std::wstring (L"Wizardry II: The Knight of Diamonds"),             WizardryScenario::GetTitle (L"THE KNIGHT OF DIAMONDS"));
        Assert::AreEqual (std::wstring (L"Wizardry III: Legacy of Llylgamyn"),               WizardryScenario::GetTitle (L"THE LEGACY OF LLYLGAMYN"));
        Assert::AreEqual (std::wstring (L"Wizardry: A NEW SCENARIO"),                        WizardryScenario::GetTitle (L"A NEW SCENARIO"));
    }


    TEST_METHOD (Identify_FindsTheScenarioRow)
    {
        std::vector<Byte>  bytes = WizardryScenarioBuilder::MakeScenario();
        FileEntry          entry;



        entry.name = "SCENARIO.DATA";
        entry.type = 5;

        Assert::IsTrue   (FileFormatTable::Identify (entry, VolumeKind::Pascal, bytes) == FileFormat::WizardryScenario);
        Assert::AreEqual (L".Wizardry.rtf", FileFormatTable::GetSuffix (FileFormat::WizardryScenario));
    }
};
