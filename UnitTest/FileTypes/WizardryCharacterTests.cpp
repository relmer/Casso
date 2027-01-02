#include "Pch.h"
#include "../EhmTestHelper.h"
#include "FileTypes/WizardryCharacter.h"
#include "FileTypes/WizardryScenario.h"
#include "WizardryScenarioBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterTests
//
//  A Wizardry V record built from the test save's ALPHA, and the character
//  of WizardryScenarioBuilder's SCENARIO.DATA, decoded and encoded.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (WizardryCharacterTests)
{
public:

    using Game = WizardryCharacter::Game;

    static constexpr size_t  kPlayerBytes = 246;
    static constexpr size_t  kCharacterAt = WizardryScenarioBuilder::kCharacterBlock * WizardryScenario::kBlockBytes;


    //  ALPHA: a Human Fighter, Good, OK, 18 years old, with attributes 16,
    //  8, 5, 8, 8 and 9, password SECRET1, 1,234 gold, 56,789,012 experience
    //  and level 3 of 3, with 7 of 12 hit points.
    static std::vector<Byte> MakePlayer()
    {
        std::vector<Byte>  bytes (kPlayerBytes, 0);

        WizardryScenarioBuilder::PutString (bytes, 0,  "ALPHA");
        WizardryScenarioBuilder::PutString (bytes, 16, "SECRET1");
        WizardryScenarioBuilder::PutWord   (bytes, 32, 1);
        WizardryScenarioBuilder::PutWord   (bytes, 34, 0);
        WizardryScenarioBuilder::PutWord   (bytes, 36, 1);
        WizardryScenarioBuilder::PutWord   (bytes, 40, 0);
        WizardryScenarioBuilder::PutWord   (bytes, 42, 18 * 52 + 7);
        WizardryScenarioBuilder::PutWord   (bytes, 44, 16 | (8 << 5) | (5 << 10) | 0x8000);
        WizardryScenarioBuilder::PutWord   (bytes, 46, 8 | (8 << 5) | (9 << 10) | 0x8000);
        WizardryScenarioBuilder::PutWord   (bytes, 52, 1234);
        WizardryScenarioBuilder::PutWord   (bytes, 92, 9012);
        WizardryScenarioBuilder::PutWord   (bytes, 94, 5678);
        WizardryScenarioBuilder::PutWord   (bytes, 98, 3);
        WizardryScenarioBuilder::PutWord   (bytes, 100, 3);
        WizardryScenarioBuilder::PutWord   (bytes, 102, 7);
        WizardryScenarioBuilder::PutWord   (bytes, 104, 12);

        return bytes;
    }


    static WizardryCharacter Decode (const std::vector<Byte> & bytes, Game game)
    {
        WizardryCharacter  character;

        WizardryCharacter::Decode (bytes, game, 0, character);

        return character;
    }


    TEST_METHOD (DecodesEveryFieldOfAWizardry5Record)
    {
        WizardryCharacter  alpha   = Decode (MakePlayer(), Game::Wizardry5);
        int                stats[] = { 16, 8, 5, 8, 8, 9 };

        Assert::AreEqual (std::wstring (L"ALPHA"),   alpha.name);
        Assert::AreEqual (std::wstring (L"SECRET1"), alpha.password);
        Assert::AreEqual (1, alpha.race);
        Assert::AreEqual (0, alpha.kind);
        Assert::AreEqual (1, alpha.alignment);
        Assert::AreEqual (0, alpha.status);
        Assert::AreEqual (18 * 52 + 7, alpha.ageWeeks);
        Assert::AreEqual ((uint64_t) 1234, alpha.gold);
        Assert::AreEqual ((uint64_t) 56789012, alpha.experience);
        Assert::AreEqual (3, alpha.maxLevel);
        Assert::AreEqual (3, alpha.level);
        Assert::AreEqual (7, alpha.hpLeft);
        Assert::AreEqual (12, alpha.hpMost);
        Assert::IsFalse  (alpha.IsOut (Game::Wizardry5));

        for (int i = 0; i < WizardryCharacter::kAttributeCount; i++)
        {
            Assert::AreEqual (stats[i], alpha.attributes[i]);
        }
    }


    TEST_METHOD (DecodesTheScenarioCharacterAndItsItems)
    {
        std::vector<Byte>  bytes = WizardryScenarioBuilder::MakeScenario();
        WizardryCharacter  gandalf;

        WizardryScenarioBuilder::PutString (bytes, kCharacterAt + 16, "LUNCH");
        WizardryScenarioBuilder::PutWord   (bytes, kCharacterAt + 32, 1);
        WizardryScenarioBuilder::PutWord   (bytes, kCharacterAt + 38, 1000);
        WizardryScenarioBuilder::PutWord   (bytes, kCharacterAt + 130, 13);
        WizardryScenarioBuilder::PutWord   (bytes, kCharacterAt + 200, 4);
        WizardryScenarioBuilder::PutWord   (bytes, kCharacterAt + 202, 5);
        WizardryScenarioBuilder::PutWord   (bytes, kCharacterAt + 204, 2);

        WizardryCharacter::Decode (std::span<const Byte> (bytes).subspan (kCharacterAt, 208), Game::Wizardry1, 0, gandalf);

        Assert::AreEqual (std::wstring (L"GANDALF"), gandalf.name);
        Assert::AreEqual (std::wstring (L"LUNCH"),   gandalf.password);
        Assert::IsTrue   (gandalf.inMaze);
        Assert::AreEqual (2, gandalf.race);
        Assert::AreEqual (1, gandalf.kind);
        Assert::AreEqual (0, gandalf.status);
        Assert::AreEqual (3, gandalf.alignment);
        Assert::AreEqual (1000, gandalf.ageWeeks);
        Assert::AreEqual ((uint64_t) 14321, gandalf.gold);
        Assert::AreEqual ((uint64_t) 2500, gandalf.experience);
        Assert::AreEqual (13, gandalf.level);
        Assert::AreEqual (40, gandalf.hpLeft);
        Assert::AreEqual (52, gandalf.hpMost);
        Assert::AreEqual (4, gandalf.location[0]);
        Assert::AreEqual (5, gandalf.location[1]);
        Assert::AreEqual (2, gandalf.location[2]);
        Assert::AreEqual ((size_t) 2, gandalf.items.size());
        Assert::IsTrue   (gandalf.items[0].equipped);
        Assert::AreEqual (0, gandalf.items[0].item);
        Assert::IsFalse  (gandalf.items[1].equipped);
        Assert::AreEqual (1, gandalf.items[1].item);
    }


    TEST_METHOD (AnUnchangedEncodeKeepsEveryByte)
    {
        std::vector<Byte>  bytes  = MakePlayer();
        std::vector<Byte>  before = bytes;
        WizardryCharacter  alpha  = Decode (bytes, Game::Wizardry5);

        WizardryCharacter::Encode (alpha, alpha, Game::Wizardry5, bytes);

        Assert::IsTrue (bytes == before);
    }


    TEST_METHOD (EveryFieldRoundTrips)
    {
        std::vector<Byte>  bytes  = WizardryScenarioBuilder::MakeScenario();
        std::span<Byte>    record = std::span<Byte> (bytes).subspan (kCharacterAt, 208);
        WizardryCharacter  original;
        WizardryCharacter  edited;
        WizardryCharacter  after;

        WizardryCharacter::Decode (record, Game::Wizardry1, 0, original);

        edited            = original;
        edited.password   = L"Mixed case";
        edited.inMaze     = true;
        edited.ageWeeks   = 30 * 52 + 3;
        edited.status     = 5;
        edited.alignment  = 2;
        edited.gold       = 999'999'999'999ull;
        edited.experience = 123'456'789ull;
        edited.maxLevel   = 40;
        edited.level      = 40;
        edited.hpLeft     = 9;
        edited.hpMost     = 9'999;
        edited.location[0] = 1;
        edited.location[1] = 2;
        edited.location[2] = 3;

        for (int i = 0; i < WizardryCharacter::kAttributeCount; i++)
        {
            edited.attributes[i] = 18 - i;
        }

        WizardryCharacter::Encode (original, edited, Game::Wizardry1, record);
        WizardryCharacter::Decode (record, Game::Wizardry1, 0, after);

        Assert::IsTrue (after == edited);
    }


    //  The word at 206 is the awards, after the x, y and level at 200.
    TEST_METHOD (AnAwardIsNotAMazeLocation)
    {
        std::vector<Byte>  bytes  = WizardryScenarioBuilder::MakeScenario();
        std::span<Byte>    record = std::span<Byte> (bytes).subspan (kCharacterAt, 208);
        WizardryCharacter  gandalf;

        WizardryScenarioBuilder::PutWord (bytes, kCharacterAt + 32,  0);
        WizardryScenarioBuilder::PutWord (bytes, kCharacterAt + 200, 0);
        WizardryScenarioBuilder::PutWord (bytes, kCharacterAt + 202, 0);
        WizardryScenarioBuilder::PutWord (bytes, kCharacterAt + 204, 0);
        WizardryScenarioBuilder::PutWord (bytes, kCharacterAt + 206, 0x2001);

        for (Game game : { Game::Wizardry1, Game::Wizardry2, Game::Wizardry3 })
        {
            WizardryCharacter::Decode (record, game, 0, gandalf);
            Assert::IsFalse (gandalf.IsOut (game));
        }
    }


    TEST_METHOD (TheAwardsAreReadAndNotWritten)
    {
        std::vector<Byte>  bytes  = WizardryScenarioBuilder::MakeScenario();
        std::span<Byte>    record = std::span<Byte> (bytes).subspan (kCharacterAt, 208);
        std::vector<Byte>  before;
        WizardryCharacter  original;
        WizardryCharacter  edited;

        WizardryScenarioBuilder::PutWord (bytes, kCharacterAt + 206, 0xA001);
        before = bytes;

        for (Game game : { Game::Wizardry1, Game::Wizardry2, Game::Wizardry3 })
        {
            WizardryCharacter::Decode (record, game, 0, original);
            Assert::AreEqual (0xA001, original.awards);
            Assert::IsTrue   (original.IsDescendant());

            edited        = original;
            edited.awards = 0;
            Assert::IsFalse (edited.IsDescendant());

            WizardryCharacter::Encode (original, edited, game, record);
            Assert::IsTrue (bytes == before);
        }

        WizardryCharacter::Decode (record, Game::Wizardry4, 0, original);
        Assert::AreEqual (0, original.awards);
    }


    TEST_METHOD (EachAwardHasItsLetterAndMeaning)
    {
        struct { int awards; const wchar_t * text; }  cases[] =
        {
            { 0x0000, L"None" },
            { 0x0001, L"> (completed Wizardry I)" },
            { 0x0020, L"* (Star of Llylgamyn)" },
            { 0x0801, L"> (completed Wizardry I), K (Knight of Llylgamyn)" },
            { 0x2000, L"D (descendant)" },
            { 0x4000, L"G (Keeper of the Staff)" },
            { 0x001E, L"! (bit 1), $ (bit 2), # (bit 3), & (bit 4)" },
            { 0x97C0, L"< (bit 6), ? (bit 7), B (bit 8), C (bit 9), P (bit 10), O (bit 12), @ (bit 15)" },
        };

        for (const auto & each : cases)
        {
            Assert::AreEqual (std::wstring (each.text), WizardryCharacter::GetAwardsText (each.awards));
        }
    }


    //  The marks are three words of four digits, as the gold is.
    TEST_METHOD (Wizardry5sMarksAndDeathsAreReadAndNotWritten)
    {
        std::vector<Byte>  bytes = MakePlayer();
        std::vector<Byte>  before;
        WizardryCharacter  original;
        WizardryCharacter  edited;

        WizardryScenarioBuilder::PutWord (bytes, 162, 34);
        WizardryScenarioBuilder::PutWord (bytes, 164, 2);
        WizardryScenarioBuilder::PutWord (bytes, 168, 3);
        before   = bytes;
        original = Decode (bytes, Game::Wizardry5);

        Assert::AreEqual ((uint64_t) 20034, original.marks);
        Assert::AreEqual (3, original.rip);
        Assert::AreEqual (0, original.awards);

        edited       = original;
        edited.marks = 1;
        edited.rip   = 0;

        WizardryCharacter::Encode (original, edited, Game::Wizardry5, bytes);
        Assert::IsTrue (bytes == before);
    }


    TEST_METHOD (OneFieldChangesOnlyItsBytes)
    {
        std::vector<Byte>  bytes  = WizardryScenarioBuilder::MakeScenario();
        std::vector<Byte>  before = bytes;
        std::span<Byte>    record = std::span<Byte> (bytes).subspan (kCharacterAt, 208);
        WizardryCharacter  original;
        WizardryCharacter  edited;

        WizardryCharacter::Decode (record, Game::Wizardry1, 0, original);

        edited      = original;
        edited.gold = 77;

        WizardryCharacter::Encode (original, edited, Game::Wizardry1, record);

        for (size_t i = 0; i < bytes.size(); i++)
        {
            bool  isGold = i >= kCharacterAt + 52 && i < kCharacterAt + 58;

            if (!isGold)
            {
                Assert::AreEqual ((int) before[i], (int) bytes[i]);
            }
        }

        Assert::AreEqual (77, WizardryScenario::ReadWord (bytes, kCharacterAt + 52));
        Assert::AreEqual (0,  WizardryScenario::ReadWord (bytes, kCharacterAt + 54));
    }


    TEST_METHOD (ANameHasUpTo15CharactersAndNotOnlySpaces)
    {
        Assert::IsTrue  (WizardryCharacter::IsValidName (L"A"));
        Assert::IsTrue  (WizardryCharacter::IsValidName (L"SIR ROBIN #2"));
        Assert::IsTrue  (WizardryCharacter::IsValidName (L"123456789012345"));
        Assert::IsFalse (WizardryCharacter::IsValidName (L"1234567890123456"));
        Assert::IsFalse (WizardryCharacter::IsValidName (L""));
        Assert::IsFalse (WizardryCharacter::IsValidName (L"   "));
        Assert::IsFalse (WizardryCharacter::IsValidName (L"\u00C9LAN"));
    }


    TEST_METHOD (AnAttributeKeepsTheOtherBitsOfItsWord)
    {
        std::vector<Byte>  bytes = MakePlayer();
        WizardryCharacter  alpha = Decode (bytes, Game::Wizardry5);
        WizardryCharacter  edited;

        edited               = alpha;
        edited.attributes[1] = 17;
        edited.attributes[5] = 3;

        WizardryCharacter::Encode (alpha, edited, Game::Wizardry5, bytes);

        Assert::AreEqual ((int) (Word) (16 | (17 << 5) | (5 << 10) | 0x8000), (int) (Word) WizardryScenario::ReadWord (bytes, 44));
        Assert::AreEqual ((int) (Word) (8 | (8 << 5) | (3 << 10) | 0x8000),  (int) (Word) WizardryScenario::ReadWord (bytes, 46));
    }


    TEST_METHOD (AWizardry5PasswordIsStoredInUpperCase)
    {
        std::vector<Byte>  bytes = MakePlayer();
        WizardryCharacter  alpha = Decode (bytes, Game::Wizardry5);
        WizardryCharacter  edited;

        edited          = alpha;
        edited.password = L"gOnE";

        WizardryCharacter::Encode (alpha, edited, Game::Wizardry5, bytes);

        Assert::AreEqual (std::wstring (L"GONE"), Decode (bytes, Game::Wizardry5).password);
    }


    //  Wizardry III and V subtract 32 from each key above 95.
    TEST_METHOD (ATypedPasswordIsConvertedByTheGamesThatConvertIt)
    {
        using W = WizardryCharacter;

        const std::wstring  text = L"Rune7 `{|}~_z";

        Assert::AreEqual (text,                            W::GetTypedPassword (Game::Wizardry1, text));
        Assert::AreEqual (text,                            W::GetTypedPassword (Game::Wizardry2, text));
        Assert::AreEqual (std::wstring (L"RUNE7 @[\\]^_Z"), W::GetTypedPassword (Game::Wizardry3, text));
        Assert::AreEqual (std::wstring (L"RUNE7 @[\\]^_Z"), W::GetTypedPassword (Game::Wizardry5, text));
    }


    TEST_METHOD (APasswordNotEditedIsNotConverted)
    {
        std::vector<Byte>  bytes = MakePlayer();
        WizardryCharacter  alpha;
        WizardryCharacter  edited;

        WizardryScenarioBuilder::PutString (bytes, 16, "Rune7");
        alpha       = Decode (bytes, Game::Wizardry5);
        edited      = alpha;
        edited.gold = 5;

        WizardryCharacter::Encode (alpha, edited, Game::Wizardry5, bytes);

        Assert::AreEqual (std::wstring (L"Rune7"), Decode (bytes, Game::Wizardry5).password);
    }


    //  Wizardry V's possessions are an item number and a word of flags.
    TEST_METHOD (Wizardry5sEquippedItemHasBit0OfItsFlags)
    {
        std::vector<Byte>  bytes = MakePlayer();
        WizardryCharacter  alpha;

        WizardryScenarioBuilder::PutWord (bytes, 58, 2);
        WizardryScenarioBuilder::PutWord (bytes, 60, 7);
        WizardryScenarioBuilder::PutWord (bytes, 62, 3);
        WizardryScenarioBuilder::PutWord (bytes, 64, 8);
        WizardryScenarioBuilder::PutWord (bytes, 66, 2);

        alpha = Decode (bytes, Game::Wizardry5);

        Assert::AreEqual ((size_t) 2, alpha.items.size());
        Assert::IsTrue   (alpha.items[0].equipped);
        Assert::IsFalse  (alpha.items[1].equipped);
    }


    //  Each flag word is one the game wrote or displayed.
    TEST_METHOD (Wizardry5sItemFlagsHaveTheStates)
    {
        struct { int flags; bool equipped; bool cursed; bool identified; }  cases[] =
        {
            { 0x0000, false, false, false }, { 0x0002, false, false, true  }, { 0x0003, true, false, true },
            { 0x000B, true,  false, true  }, { 0x0005, true,  true,  false }, { 0x000D, true, true,  false }, { 0x000F, true, true, true },
        };

        for (const auto & each : cases)
        {
            std::vector<Byte>  bytes = MakePlayer();
            WizardryCharacter  alpha;

            WizardryScenarioBuilder::PutWord (bytes, 58, 1);
            WizardryScenarioBuilder::PutWord (bytes, 60, 7);
            WizardryScenarioBuilder::PutWord (bytes, 62, each.flags);

            alpha = Decode (bytes, Game::Wizardry5);

            Assert::AreEqual (each.equipped,   alpha.items[0].equipped);
            Assert::AreEqual (each.cursed,     alpha.items[0].cursed);
            Assert::AreEqual (each.identified, alpha.items[0].identified);
        }
    }


    //  The data of an item the game removed can be in the slot after the last.
    TEST_METHOD (ASlotPastTheItemCountIsNotRead)
    {
        struct { Game game; size_t itemBytes; size_t numberAt; size_t equippedAt; }  cases[] =
        {
            { Game::Wizardry1, 8, 6, 0 }, { Game::Wizardry2, 8, 6, 0 }, { Game::Wizardry3, 8, 6, 0 }, { Game::Wizardry4, 8, 6, 0 }, { Game::Wizardry5, 4, 0, 2 },
        };

        for (const auto & each : cases)
        {
            std::vector<Byte>  bytes (kPlayerBytes, 0);
            WizardryCharacter  alpha;

            WizardryScenarioBuilder::PutWord (bytes, 58, 2);

            for (size_t i = 0; i < 3; i++)
            {
                WizardryScenarioBuilder::PutWord (bytes, 60 + i * each.itemBytes + each.numberAt,   70 + (int) i);
                WizardryScenarioBuilder::PutWord (bytes, 60 + i * each.itemBytes + each.equippedAt, 1);
            }

            alpha = Decode (bytes, each.game);

            Assert::AreEqual ((size_t) 2, alpha.items.size());
            Assert::AreEqual (71, alpha.items[1].item);
            Assert::IsTrue   (alpha.items[1].equipped);
        }
    }


    TEST_METHOD (AClearedPasswordHasNoLength)
    {
        std::vector<Byte>  bytes = MakePlayer();
        WizardryCharacter  alpha = Decode (bytes, Game::Wizardry5);
        WizardryCharacter  edited;

        edited          = alpha;
        edited.password = L"";

        WizardryCharacter::Encode (alpha, edited, Game::Wizardry5, bytes);

        Assert::AreEqual (0, (int) bytes[16]);
        Assert::AreEqual (0, (int) bytes[17]);
    }


    TEST_METHOD (DecodesEveryRecordOfAFile)
    {
        std::vector<Byte>               bytes  = WizardryScenarioBuilder::MakeScenario();
        std::vector<Byte>               player = MakePlayer();
        Game                            game   = Game::Wizardry5;
        std::vector<WizardryCharacter>  records;
        std::vector<size_t>             offsets;

        Assert::IsTrue (WizardryCharacter::DecodeFile (bytes, false, game, records, offsets));
        Assert::IsTrue (game == Game::Wizardry1);
        Assert::AreEqual ((size_t) 2, records.size());
        Assert::AreEqual (kCharacterAt, offsets[0]);
        Assert::AreEqual (kCharacterAt + 208, offsets[1]);
        Assert::AreEqual (2, WizardryCharacter::CountListed (bytes, false));

        WizardryScenarioBuilder::PutString (bytes, kCharacterAt + 208, "UNSET");
        WizardryScenarioBuilder::PutWord   (bytes, kCharacterAt + 208 + 40, 7);
        Assert::AreEqual (1, WizardryCharacter::CountListed (bytes, false));

        player.resize (2 * kPlayerBytes, 0);
        WizardryScenarioBuilder::PutString (player, kPlayerBytes + 0,  "UNSET");
        WizardryScenarioBuilder::PutString (player, kPlayerBytes + 16, "UNSET");
        WizardryScenarioBuilder::PutWord   (player, kPlayerBytes + 40, 7);

        Assert::IsTrue (WizardryCharacter::DecodeFile (player, true, game, records, offsets));
        Assert::IsTrue (game == Game::Wizardry5);
        Assert::AreEqual ((size_t) 2, records.size());
        Assert::AreEqual (1, WizardryCharacter::CountListed (player, true));
    }


    TEST_METHOD (TheScenarioNameSelectsTheGame)
    {
        Assert::IsTrue (WizardryCharacter::GetScenarioGame (L"PROVING GROUNDS OF THE MAD OVERLORD!") == Game::Wizardry1);
        Assert::IsTrue (WizardryCharacter::GetScenarioGame (L"THE KNIGHT OF DIAMONDS")              == Game::Wizardry2);
        Assert::IsTrue (WizardryCharacter::GetScenarioGame (L"THE LEGACY OF LLYLGAMYN")             == Game::Wizardry3);
        Assert::IsTrue (WizardryCharacter::GetScenarioGame (L"SOMETHING ELSE")                      == Game::Wizardry1);
    }


    //  Fighter and Mage any; Priest not Neutral; Thief not Good; Bishop not
    //  Neutral; Samurai not Evil; Lord Good; Ninja Evil.
    TEST_METHOD (EachClassAllowsItsAlignments)
    {
        using W = WizardryCharacter;

        std::vector<int>  any     = { W::kAlignGood, W::kAlignNeutral, W::kAlignEvil };
        std::vector<int>  notNeut = { W::kAlignGood, W::kAlignEvil };
        std::vector<int>  notGood = { W::kAlignNeutral, W::kAlignEvil };
        std::vector<int>  notEvil = { W::kAlignGood, W::kAlignNeutral };

        Assert::IsTrue (W::GetAllowedAlignments (W::kClassFighter) == any);
        Assert::IsTrue (W::GetAllowedAlignments (W::kClassMage)    == any);
        Assert::IsTrue (W::GetAllowedAlignments (W::kClassPriest)  == notNeut);
        Assert::IsTrue (W::GetAllowedAlignments (W::kClassThief)   == notGood);
        Assert::IsTrue (W::GetAllowedAlignments (W::kClassBishop)  == notNeut);
        Assert::IsTrue (W::GetAllowedAlignments (W::kClassSamurai) == notEvil);
        Assert::IsTrue (W::GetAllowedAlignments (W::kClassLord)    == std::vector<int> { W::kAlignGood });
        Assert::IsTrue (W::GetAllowedAlignments (W::kClassNinja)   == std::vector<int> { W::kAlignEvil });
        Assert::IsFalse (W::IsAlignmentAllowed (W::kClassFighter, W::kAlignUnaligned));
    }


    TEST_METHOD (TheRangesMatchTheGame)
    {
        using W = WizardryCharacter;

        Assert::IsTrue  (W::IsValidPassword (L""));
        Assert::IsTrue  (W::IsValidPassword (L"RENEE' 0123456"));
        Assert::IsTrue  (W::IsValidPassword (L"123456789012345"));
        Assert::IsFalse (W::IsValidPassword (L"1234567890123456"));
        Assert::IsFalse (W::IsValidPassword (L"TAB\t"));
        Assert::IsFalse (W::IsValidPassword (L"\x00E9t\x00E9"));

        Assert::AreEqual (3,  W::kAttributeMin);
        Assert::AreEqual (18, W::kAttributeMax);
        Assert::AreEqual (14, W::kAgeYearsMin);
        Assert::AreEqual (99, W::kAgeYearsMax);
        Assert::AreEqual ((uint64_t) 999'999'999'999ull, W::kAmountMax);
        Assert::AreEqual (1,     W::kLevelMin);
        Assert::AreEqual (9'999, W::kLevelMax);
        Assert::AreEqual (1,     W::kHpMostMin);
        Assert::AreEqual (9'999, W::kHpMax);
    }


    //  The known spells are four words from offset 138, then the mage's and
    //  the priest's spell points, seven words each from 146 and 160.
    TEST_METHOD (DecodesTheSpellsAndSpellPoints)
    {
        std::vector<Byte>  bytes  = WizardryScenarioBuilder::MakeScenario();
        WizardryCharacter  gandalf;

        WizardryScenarioBuilder::PutWord (bytes, kCharacterAt + 138, (1 << 1) | (1 << 3));
        WizardryScenarioBuilder::PutWord (bytes, kCharacterAt + 140, 1 << (22 - 16));
        WizardryScenarioBuilder::PutWord (bytes, kCharacterAt + 144, 1 << (50 - 48));
        WizardryScenarioBuilder::PutWord (bytes, kCharacterAt + 146, 3);
        WizardryScenarioBuilder::PutWord (bytes, kCharacterAt + 158, 9);
        WizardryScenarioBuilder::PutWord (bytes, kCharacterAt + 160, 5);
        WizardryScenarioBuilder::PutWord (bytes, kCharacterAt + 172, 2);

        WizardryCharacter::Decode (std::span<const Byte> (bytes).subspan (kCharacterAt, 208), Game::Wizardry1, 0, gandalf);

        Assert::IsTrue  (gandalf.IsSpellKnown (1));
        Assert::IsFalse (gandalf.IsSpellKnown (2));
        Assert::IsTrue  (gandalf.IsSpellKnown (3));
        Assert::IsTrue  (gandalf.IsSpellKnown (22));
        Assert::IsTrue  (gandalf.IsSpellKnown (50));
        Assert::AreEqual (3, gandalf.mageSp[0]);
        Assert::AreEqual (9, gandalf.mageSp[6]);
        Assert::AreEqual (5, gandalf.priestSp[0]);
        Assert::AreEqual (2, gandalf.priestSp[6]);
    }


    TEST_METHOD (ASpellChangesOnlyItsWordAndTheSpellPoints)
    {
        std::vector<Byte>  bytes  = WizardryScenarioBuilder::MakeScenario();
        std::vector<Byte>  before = bytes;
        std::span<Byte>    record = std::span<Byte> (bytes).subspan (kCharacterAt, 208);
        WizardryCharacter  original;
        WizardryCharacter  edited;
        WizardryCharacter  after;

        WizardryCharacter::Decode (record, Game::Wizardry1, 0, original);

        edited = original;
        edited.SetSpellKnown (23, true);
        edited.priestSp[1] = 4;

        WizardryCharacter::Encode (original, edited, Game::Wizardry1, record);

        for (size_t i = 0; i < bytes.size(); i++)
        {
            bool  isSpellWord = i >= kCharacterAt + 140 && i < kCharacterAt + 142;
            bool  isPoints    = i >= kCharacterAt + 162 && i < kCharacterAt + 164;

            if (!isSpellWord && !isPoints)
            {
                Assert::AreEqual ((int) before[i], (int) bytes[i]);
            }
        }

        WizardryCharacter::Decode (record, Game::Wizardry1, 0, after);

        Assert::IsTrue (after == edited);
    }


    //  The game's BRAVO, a level 1 Elf Mage who knows KATINO and HALITO.
    static std::vector<Byte> MakeBravo()
    {
        std::vector<Byte>  bytes (kPlayerBytes, 0);

        WizardryScenarioBuilder::PutString (bytes, 0,  "BRAVO");
        WizardryScenarioBuilder::PutWord   (bytes, 32, 2);
        WizardryScenarioBuilder::PutWord   (bytes, 34, 1);
        WizardryScenarioBuilder::PutWord   (bytes, 36, 2);
        WizardryScenarioBuilder::PutWord   (bytes, 42, 0x03DE);
        WizardryScenarioBuilder::PutWord   (bytes, 44, 0x2E47);
        WizardryScenarioBuilder::PutWord   (bytes, 46, 0x1926);
        WizardryScenarioBuilder::PutWord   (bytes, 98,  1);
        WizardryScenarioBuilder::PutWord   (bytes, 100, 1);
        WizardryScenarioBuilder::PutWord   (bytes, 102, 4);
        WizardryScenarioBuilder::PutWord   (bytes, 104, 4);

        bytes[106] = 0x06;
        bytes[114] = 0x02;
        bytes[132] = 0x0A;

        return bytes;
    }


    TEST_METHOD (DecodesTheSpellsOfAWizardry5Record)
    {
        WizardryCharacter  bravo = Decode (MakeBravo(), Game::Wizardry5);

        Assert::AreEqual (std::wstring (L"BRAVO"), bravo.name);
        Assert::AreEqual (2, bravo.race);
        Assert::AreEqual (1, bravo.kind);
        Assert::AreEqual (1, bravo.maxLevel);
        Assert::AreEqual ((uint64_t) 6, bravo.spellsKnown);
        Assert::AreEqual (2, bravo.mageSp[0]);
        Assert::AreEqual (0, bravo.mageSp[1]);
        Assert::AreEqual (0, bravo.priestSp[0]);
    }


    //  Every byte around the edited ones is 0xEE, to find any other write.
    TEST_METHOD (AWizardry5EditChangesOnlyItsSpellBytes)
    {
        std::vector<Byte>  bytes = MakeBravo();
        std::vector<Byte>  expected;
        WizardryCharacter  bravo;
        WizardryCharacter  edited;

        std::fill (bytes.begin() + 115, bytes.end(), (Byte) 0xEE);

        expected      = bytes;
        expected[98]  = 13;
        expected[100] = 13;
        expected[109] = 0x40;
        expected[113] = 0x80;
        expected[114] = 9;
        expected[120] = 1;
        expected[122] = 3;
        expected[128] = 8;

        bravo  = Decode (bytes, Game::Wizardry5);
        edited = bravo;

        edited.level       = 13;
        edited.maxLevel    = 13;
        edited.mageSp[0]   = 9;
        edited.mageSp[6]   = 1;
        edited.priestSp[0] = 3;
        edited.priestSp[6] = 8;
        edited.SetSpellKnown (30, true);
        edited.SetSpellKnown (63, true);

        WizardryCharacter::Encode (bravo, edited, Game::Wizardry5, bytes);

        Assert::IsTrue (bytes == expected);

        bravo = Decode (bytes, Game::Wizardry5);

        Assert::IsTrue   (bravo.IsSpellKnown (30) && bravo.IsSpellKnown (63) && bravo.IsSpellKnown (1));
        Assert::AreEqual (1, bravo.mageSp[6]);
        Assert::AreEqual (8, bravo.priestSp[6]);
        Assert::AreEqual (0xEE, bravo.mageSp[1]);
    }


    //  The level is bits 10 to 13 of the word at 170. The word at 38 is the
    //  active party's flag, in the maze or not.
    TEST_METHOD (AWizardry5MazeLevelIsBits10To13)
    {
        struct { int word; int level; }  cases[] = { { 0, 0 }, { 0x03FF, 0 }, { 0x0400, 1 }, { 0x0551, 1 }, { 0x2000, 8 }, { 0x3FFF, 15 } };

        for (const auto & expected : cases)
        {
            for (int flag : { 0, 1 })
            {
                std::vector<Byte>  bytes = MakePlayer();
                WizardryCharacter  alpha;

                WizardryScenarioBuilder::PutWord (bytes, 38,  flag);
                WizardryScenarioBuilder::PutWord (bytes, 170, expected.word);

                alpha = Decode (bytes, Game::Wizardry5);

                Assert::AreEqual (expected.level, alpha.GetMazeLevel (Game::Wizardry5));
                Assert::AreEqual (expected.level != 0, alpha.IsOut (Game::Wizardry5));
                Assert::AreEqual (flag != 0, alpha.inParty);
                Assert::IsFalse  (alpha.inMaze);
            }
        }
    }


    TEST_METHOD (AWizardry5LocationChangesOnlyItsBytes)
    {
        std::vector<Byte>  bytes = MakePlayer();
        std::vector<Byte>  expected;
        WizardryCharacter  original;
        WizardryCharacter  edited;

        std::fill (bytes.begin() + 130, bytes.end(), (Byte) 0xEE);
        bytes[38] = 1;

        original = Decode (bytes, Game::Wizardry5);
        edited   = original;
        expected = bytes;

        edited.inParty     = false;
        edited.location[0] = 0x0551;
        std::fill (std::begin (edited.mazeState), std::end (edited.mazeState), (Byte) 0x11);

        expected[38]  = 0;
        expected[39]  = 0;
        expected[170] = 0x51;
        expected[171] = 0x05;
        std::fill (expected.begin() + 206, expected.begin() + 230, (Byte) 0x11);

        WizardryCharacter::Encode (original, edited, Game::Wizardry5, bytes);

        Assert::IsTrue (bytes == expected);
        Assert::IsTrue (Decode (bytes, Game::Wizardry5) == edited);
    }


    TEST_METHOD (AWizardry5SwimIsReadAndNotWritten)
    {
        std::vector<Byte>  record (WizardryCharacter::GetRecordBytes (WizardryCharacter::Game::Wizardry5), 0);
        std::vector<Byte>  before;
        WizardryCharacter  character;
        WizardryCharacter  edited;



        record[192] = 200;
        before      = record;

        WizardryCharacter::Decode (record, WizardryCharacter::Game::Wizardry5, 0, character);
        Assert::AreEqual (200, character.swim);

        edited      = character;
        edited.swim = 1;
        WizardryCharacter::Encode (character, edited, WizardryCharacter::Game::Wizardry5, record);
        Assert::IsTrue (record == before);
    }
};
