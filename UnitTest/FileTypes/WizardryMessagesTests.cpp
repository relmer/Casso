#include "Pch.h"
#include "../EhmTestHelper.h"
#include "WizardryMessagesBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMessagesTests
//
//  Messages by number from WizardryMessagesBuilder's files, and from files
//  with damage.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (WizardryMessagesTests)
{
public:

    using Builder = WizardryMessagesBuilder;


    static std::string ReadText (const WizardryMessages & messages, int number)
    {
        std::string  text;

        AssertSucceeded (messages.Read (number, text));

        return text;
    }


    TEST_METHOD (Read_FindsAMessageInEachRunAndBlock)
    {
        WizardryMessages  messages = Builder::MakeMessages();

        Assert::IsTrue   (messages.IsOpen());
        Assert::AreEqual (std::string ("FIRST"),     ReadText (messages, 1));
        Assert::AreEqual (std::string ("SECOND"),    ReadText (messages, 2));
        Assert::AreEqual (std::string ("Rat"),       ReadText (messages, 13002));
        Assert::AreEqual (std::string ("Bats"),      ReadText (messages, 13047));
        Assert::AreEqual (std::string ("ELSEWHERE"), ReadText (messages, 13500));
        Assert::AreEqual (std::string ("ACORN"),     ReadText (messages, 14071));
    }


    TEST_METHOD (Read_NumberWithNoMessage_Fails)
    {
        WizardryMessages  messages = Builder::MakeMessages();
        std::string       text;

        for (int number : { -1, 0, 3, 13001, 13004, 13045, 13048, 14072, 14074, 40000 })
        {
            HRESULT  hr = messages.Read (number, text);

            Assert::IsTrue (FAILED (hr), std::format (L"message {}", number).c_str());
            Assert::IsTrue (text.empty());
        }
    }


    TEST_METHOD (TryGetName_ByMonsterCountAndItem)
    {
        WizardryMessages  messages = Builder::MakeMessages();
        std::string       monster;
        std::wstring      item;

        Assert::IsTrue   (messages.TryGetMonsterName (11, true, monster));
        Assert::AreEqual (std::string ("Bat"), monster);
        Assert::IsTrue   (messages.TryGetMonsterName (11, false, monster));
        Assert::AreEqual (std::string ("Bats"), monster);
        Assert::IsFalse  (messages.TryGetMonsterName (5, true, monster));
        Assert::IsFalse  (messages.TryGetMonsterName (-1, true, monster));

        Assert::IsTrue   (messages.TryGetItemName (35, item));
        Assert::AreEqual (std::wstring (L"ACORN"), item);
        Assert::IsTrue   (messages.TryGetItemName (36, item));
        Assert::AreEqual (std::wstring (L"POTION OF MILK"), item);
        Assert::IsFalse  (messages.TryGetItemName (37, item));
    }


    //  Character 127 is blank in the game's font, so it has no word.
    TEST_METHOD (TryGetItemName_HasWordsForPictures)
    {
        WizardryMessages  messages;
        std::wstring      item;

        AssertSucceeded (messages.Open (Builder::MakeStrings ({ { { 1, "A" }, { 14003, "\x0B\x09ZAP" }, { 14005, "STAFF\x09ZAP" }, { 14007, "\x0A" }, { 14009, "\x7F" } } }), Builder::MakeTree()));

        Assert::IsTrue   (messages.TryGetItemName (1, item));
        Assert::AreEqual (std::wstring (L"SCROLL OF ZAP"), item);
        Assert::IsTrue   (messages.TryGetItemName (2, item));
        Assert::AreEqual (std::wstring (L"STAFF OF ZAP"), item);
        Assert::IsTrue   (messages.TryGetItemName (3, item));
        Assert::AreEqual (std::wstring (L"POTION"), item);
        Assert::IsFalse  (messages.TryGetItemName (4, item));
    }


    //  Without the mark of the first spell of a spell level. Message 5000 isn't
    //  a spell.
    TEST_METHOD (TryGetSpellName_HasNoMark)
    {
        WizardryMessages  messages = Builder::MakeMessages();
        std::wstring      spell;

        Assert::IsTrue   (messages.TryGetSpellName (1, spell));
        Assert::AreEqual (std::wstring (L"ZAP"), spell);
        Assert::IsTrue   (messages.TryGetSpellName (2, spell));
        Assert::AreEqual (std::wstring (L"FIZZ"), spell);

        for (int none : { -1, 0, 3, WizardryMessages::kSpells + 1 })
        {
            Assert::IsFalse (messages.TryGetSpellName (none, spell));
            Assert::IsTrue  (spell.empty());
        }
    }


    //  Monster 250's number would be item 0's message.
    TEST_METHOD (TryGetName_PastTheLast_Fails)
    {
        WizardryMessages  messages;
        std::string       monster;
        std::wstring      item;

        AssertSucceeded (messages.Open (Builder::MakeStrings ({ { { 1, "A" }, { 14002, "B" }, { 14241, "C" } } }), Builder::MakeTree()));

        Assert::IsFalse (messages.TryGetMonsterName (250, true, monster));
        Assert::IsFalse (messages.TryGetItemName (WizardryMessages::kItems, item));
    }


    TEST_METHOD (Open_BadIndexOrShortFile_Fails)
    {
        std::vector<Byte>  tree    = Builder::MakeTree();
        std::vector<Byte>  good    = Builder::MakeStrings (Builder::MakeText());
        std::vector<Byte>  past    = good;
        std::vector<Byte>  zeros   = good;
        std::vector<Byte>  many    = good;
        WizardryMessages   messages;
        HRESULT            hr      = S_OK;

        WizardryScenarioBuilder::PutWord (past, 0, 4);
        WizardryScenarioBuilder::PutWord (many, 2, 200);
        std::fill (zeros.end() - 512, zeros.end(), (Byte) 0);

        for (const std::vector<Byte> & bytes : { past, zeros, many, std::vector<Byte>(), std::vector<Byte> (512, 0) })
        {
            AssertSucceeded (messages.Open (good, tree));

            hr = messages.Open (bytes, tree);
            Assert::IsTrue  (FAILED (hr));
            Assert::IsFalse (messages.IsOpen());
        }

        hr = messages.Open (good, std::span<const Byte> (tree).first (767));
        Assert::IsTrue (FAILED (hr));
    }


    //  Every byte of the first block's table, changed to each of a few values,
    //  and a tree with no leaves. The reads stay in the block, and a name is
    //  printable or isn't returned.
    TEST_METHOD (Read_DamagedBlockOrTree_StaysInTheBlock)
    {
        std::vector<Byte>  good = Builder::MakeStrings (Builder::MakeText());
        WizardryMessages   messages;
        std::string        text;
        HRESULT            hr   = S_OK;

        for (size_t at = 496; at < 512; at++)
        {
            for (Byte value : { 0x00, 0x01, 0x7F, 0x80, 0xFF })
            {
                std::vector<Byte>  bytes = good;

                bytes[at] = value;
                AssertSucceeded (messages.Open (bytes, Builder::MakeTree()));

                for (int number : { 1, 2, 13002, 13003, 13046, 13047 })
                {
                    hr = messages.Read (number, text);
                    Assert::IsTrue (SUCCEEDED (hr) || text.empty());
                }
            }
        }

        AssertSucceeded (messages.Open (good, std::vector<Byte> (1024, 0)));
        hr = messages.Read (1, text);
        Assert::IsTrue (FAILED (hr));

        //  A size longer than the text of the block.
        good[511 - 2] = 0xFF;
        good[511 - 3] = 0xFF;
        AssertSucceeded (messages.Open (good, Builder::MakeTree()));
        hr = messages.Read (13002, text);
        Assert::IsTrue (FAILED (hr));
    }


    //  The disk doesn't have the second block, so only its messages are
    //  missing.
    TEST_METHOD (OpenDisk_ReadsTheBlocksOnTheSide)
    {
        std::vector<Byte>  disk = Builder::MakeDisk();
        WizardryMessages   messages;
        std::string        text;
        HRESULT            hr   = S_OK;

        AssertSucceeded  (messages.OpenDisk (disk));
        Assert::AreEqual (std::string ("Bat"),   ReadText (messages, 13046));
        Assert::AreEqual (std::string ("ACORN"), ReadText (messages, 14071));

        hr = messages.Read (13500, text);
        Assert::IsTrue (FAILED (hr));
    }


    TEST_METHOD (OpenDisk_WithoutTheFile_Fails)
    {
        WizardryMessages  messages;
        HRESULT           hr = messages.OpenDisk (WizardryVolumeBuilder::MakeDisk());

        Assert::IsTrue  (FAILED (hr));
        hr = messages.OpenDisk ({});
        Assert::IsTrue  (FAILED (hr));
        Assert::IsFalse (messages.IsOpen());
    }
};
