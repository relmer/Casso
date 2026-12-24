#include "Pch.h"

#include "../EhmTestHelper.h"
#include "FileTypes/SaveSummary.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "WizardryScenarioBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SaveSummaryTests
//
//  A save's rows for a thumbnail. InfocomSaveTests and WizardryScenarioTests
//  cover reading the saves.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SaveSummaryTests)
{
public:

    //  The heading, a blank row, then each line, a long one wrapped at a
    //  space to rows of at most 40 characters.
    TEST_METHOD (MakeRows_WrapsLongLinesAtASpace)
    {
        std::vector<std::string>  rows;



        SaveSummary::MakeRows ("Infocom saved games", { "1. Zork I, release 88: West of House, score 0 of 350, 1 move", "2. short" }, rows);

        Assert::AreEqual ((size_t) 5, rows.size());
        Assert::AreEqual (std::string ("Infocom saved games"), rows[0]);
        Assert::IsTrue   (rows[1].empty());
        Assert::AreEqual (std::string ("1. Zork I, release 88: West of House,"), rows[2]);
        Assert::AreEqual (std::string ("score 0 of 350, 1 move"), rows[3]);
        Assert::AreEqual (std::string ("2. short"), rows[4]);

        for (const std::string & row : rows)
        {
            Assert::IsTrue (row.size() <= SaveSummary::kColumns);
        }
    }

    //  At most a screen of rows, and no rows for a disk with no save.
    TEST_METHOD (MakeRows_FitsAScreen_AndADiskWithNoSaveHasNoRows)
    {
        std::vector<std::string>  lines (40, "line");
        std::vector<std::string>  rows;
        std::vector<Byte>         blank (143360, 0);



        SaveSummary::MakeRows ("Wizardry saved game", lines, rows);
        Assert::AreEqual (SaveSummary::kRows, rows.size());

        Assert::IsFalse (SaveSummary::Find (blank, rows));
        Assert::IsTrue  (rows.empty());
    }


    //  A Wizardry scenario disk's roster, a table when decoded, is a row for
    //  each character: the name in a column, then L and the level.
    TEST_METHOD (Find_AWizardryRoster_ListsEachCharacter)
    {
        std::vector<std::string>  rows;



        Assert::IsTrue   (SaveSummary::Find (MakeDisk (WizardryScenarioBuilder::MakeScenario()), rows), L"The disk has a save");
        Assert::AreEqual (std::string ("Wizardry saved game"), rows[0]);
        Assert::AreEqual (std::string ("GANDALF     L13 Elf Mage, Evil"), rows[2]);
    }


    //  The party's line and the levels' headings after the roster aren't rows.
    TEST_METHOD (Find_AWizardryPartyInTheMaze_ListsOnlyCharacters)
    {
        std::vector<Byte>         scenario = WizardryScenarioBuilder::MakeScenario();
        size_t                    record   = WizardryScenarioBuilder::kCharacterBlock * WizardryScenario::kBlockBytes;
        std::vector<std::string>  rows;



        WizardryScenarioBuilder::PutWord (scenario, record + 32,  1);
        WizardryScenarioBuilder::PutWord (scenario, record + 200, 1);
        WizardryScenarioBuilder::PutWord (scenario, record + 204, 1);

        Assert::IsTrue   (SaveSummary::Find (MakeDisk (scenario), rows));
        Assert::AreEqual ((size_t) 3, rows.size());
        Assert::AreEqual (std::string ("GANDALF     L13 Elf Mage, Evil"), rows[2]);
    }


    //  A Wizardry scenario disk whose roster is empty is the row "No
    //  characters.", in place of the screen the disk stops at when booted.
    TEST_METHOD (Find_AnEmptyWizardryRoster_SaysItHasNoCharacters)
    {
        std::vector<Byte>         scenario = WizardryScenarioBuilder::MakeScenario();
        std::vector<std::string>  rows;



        //  The only character deleted: its status is LOST.
        WizardryScenarioBuilder::PutWord (scenario, WizardryScenarioBuilder::kCharacterBlock * WizardryScenario::kBlockBytes + kStatusAt, kStatusLost);

        Assert::IsTrue   (SaveSummary::Find (MakeDisk (scenario), rows), L"The disk is a Wizardry scenario");
        Assert::AreEqual (std::string ("Wizardry saved game"), rows[0]);
        Assert::AreEqual (std::string ("No characters."), rows[2]);
        Assert::AreEqual ((size_t) 3, rows.size());
    }

private:

    //  An Apple Pascal disk with `scenario` as its SCENARIO.DATA.
    static std::vector<Byte> MakeDisk (const std::vector<Byte> & scenario)
    {
        std::vector<Byte>  disk (kDiskBytes, 0);
        std::vector<Byte>  withScenario;
        FilePayload        payload;



        PascalVolume::WriteBlank ("WIZ", PascalVolume::MakeDate (1981, 9, 1), disk);

        payload.bytes = scenario;
        payload.type  = PascalVolume::kKindData;

        AssertSucceeded (PascalVolume (disk).Write (FilePath::Parse ("SCENARIO.DATA"), payload, withScenario));

        return withScenario;
    }

    static constexpr size_t  kDiskBytes  = 143360;
    static constexpr size_t  kStatusAt   = 40;     // a character's status word
    static constexpr int     kStatusLost = 7;
};
