#include "Pch.h"

#include "ApplesoftTokenizer.h"
#include "DemoAssets.h"
#include "GuestSession.h"
#include "RomBasicRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BasicCorpusFixtureTests
//
//  The construct corpus against the only oracle that is not our code:
//  Applesoft itself. The committed listing is typed into an Apple //e's ROM
//  BASIC, and the bytes the ROM stored between TXTTAB and VARTAB must be
//  byte-identical to the committed tokens BasicCorpusTests checks the
//  tokenizer against.
//
//  This test is also the source of the committed tokens. On a mismatch it
//  writes the bytes Applesoft stored to the test log as hex, and those bytes
//  are the only ones construct-corpus.tok is ever regenerated from. The
//  tokenizer's output would make BasicCorpusTests circular. See
//  UnitTest/Fixtures/Basic/construct-inventory.md.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BasicCorpusFixtureTests)
{
public:

    //  Applesoft's start of program and start of variables, which is the byte
    //  after the program's final null link.
    static constexpr Word  kTxtTab = 0x0067;
    static constexpr Word  kVarTab = 0x0069;

    //  The committed listing is dozens of lines, so fewer than this means it
    //  was truncated.
    static constexpr ptrdiff_t  kLeastCorpusLines = 20;

    //  What a stored line has ahead of its body: the link and the number.
    static constexpr size_t  kLineHeaderBytes = 4;


    //  The program through its final null link. VARTAB is one byte past the
    //  program on a real machine, and that byte isn't part of the program.
    static std::vector<Byte> TrimToTheNullLink (const std::vector<Byte> & stored)
    {
        size_t  at = 0;



        while (at + 1 < stored.size() && !(stored[at] == 0 && stored[at + 1] == 0))
        {
            at += kLineHeaderBytes;

            while (at < stored.size() && stored[at] != 0)
            {
                at++;
            }

            at++;
        }

        Assert::IsTrue (at + 1 < stored.size(), L"the stored program ends on a null link before VARTAB");

        return std::vector<Byte> (stored.begin(), stored.begin() + (ptrdiff_t) (at + 2));
    }


    static void LogHex (const std::vector<Byte> & bytes)
    {
        constexpr size_t  kBytesPerRow = 32;

        std::string  text;



        for (size_t i = 0; i < bytes.size(); i++)
        {
            text += std::format ("{:02X}{}", bytes[i], (i + 1) % kBytesPerRow == 0 ? "\n" : " ");
        }

        Logger::WriteMessage ((text + "\n").c_str());
    }


    TEST_METHOD (TheCommittedFixture_IsWhatApplesoftStoresForTheCommittedListing)
    {
        RomBasicRig        rig ("Apple2e");
        std::string        listing  = DemoAssets::GetText (IDR_BASIC_CORPUS_SRC);
        std::vector<Byte>  expected = DemoAssets::Copy (IDR_BASIC_CORPUS_TOK);
        std::vector<Byte>  stored;
        Word               txtTab   = 0;
        Word               varTab   = 0;



        Assert::IsTrue (std::ranges::count (listing, '\n') >= kLeastCorpusLines, L"the listing is the whole corpus");

        rig.Type ("NEW\n" + listing, false);

        txtTab = rig.ReadWord (kTxtTab);
        varTab = rig.ReadWord (kVarTab);

        Assert::AreEqual ((int) ApplesoftTokenizer::kProgramBase, (int) txtTab, L"Applesoft's program is at the base the tokenizer builds links for");
        Assert::IsTrue (varTab > txtTab, L"Applesoft has a program");

        stored = TrimToTheNullLink (GuestSession::GuestBytesAt (rig.GetMachine(), txtTab, (size_t) (varTab - txtTab)));

        if (stored != expected)
        {
            LogHex (stored);
        }

        Assert::IsTrue (stored == expected,
            L"Applesoft's bytes for the corpus differ from the committed fixture. Its bytes are in the log as hex. "
            L"If the listing changed, review them and write them over UnitTest/Fixtures/Basic/construct-corpus.tok. "
            L"If it didn't, the machine and the fixture disagree, and the fixture must not be regenerated.");
    }
};
