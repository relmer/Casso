#include "Pch.h"
#include "../EhmTestHelper.h"
#include "FileTypes/WizardryLevelRules.h"
#include "FileTypes/WizardryVolume.h"
#include "WizardryVolumeBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryVolumeTests
//
//  A Wizardry V file's blocks through SYSTEM.RELOC, and the experience table
//  found from DRAGON.DATA's header.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (WizardryVolumeTests)
{
public:

    using W       = WizardryCharacter;
    using Rules   = WizardryLevelRules;
    using Builder = WizardryVolumeBuilder;


    TEST_METHOD (ReadsBlocksThroughTheSidesMap)
    {
        std::vector<Byte>  disk = Builder::MakeDisk();
        std::vector<Byte>  bytes;

        Builder::PutByte (disk, 184, 0, 0x5A);

        Assert::IsTrue   (WizardryVolume::TryReadBlocks (disk, "DRAGON.DATA", 0, 2, bytes));
        Assert::AreEqual ((size_t) 1024, bytes.size());
        Assert::AreEqual (624, bytes[92] | (bytes[93] << 8));
        Assert::AreEqual (0x5A, (int) bytes[512]);
    }


    TEST_METHOD (ABlockOnAnotherSideIsNotRead)
    {
        std::vector<Byte>  disk = Builder::MakeDisk();
        std::vector<Byte>  bytes;

        //  Blocks 296 to 389 of the volume aren't on side A.
        Assert::IsFalse (WizardryVolume::TryReadBlocks (disk, "DRAGON.DATA", 2, 1, bytes));
        Assert::IsTrue  (bytes.empty());

        Builder::PutWord (disk, 1, 510, 2);

        Assert::IsFalse (WizardryVolume::TryReadBlocks (disk, "DRAGON.DATA", 0, 1, bytes));
    }


    //  Blocks 294 and 295 of the volume are on side A, and 296 isn't.
    TEST_METHOD (AWholeFileHasZerosForBlocksOnOtherSides)
    {
        std::vector<Byte>  disk = Builder::MakeDisk();
        std::vector<Byte>  bytes;

        Assert::IsTrue   (WizardryVolume::TryReadFile (disk, "DRAGON.DATA", bytes));
        Assert::AreEqual ((size_t) (700 - 294) * WizardryVolume::kBlockBytes, bytes.size());
        Assert::AreEqual (624, bytes[92] | (bytes[93] << 8));
        Assert::IsTrue   (std::all_of (bytes.begin() + 1024, bytes.begin() + 1536, [] (Byte b) { return b == 0; }));
        Assert::IsFalse  (WizardryVolume::TryReadFile (disk, "SCENARIO.DATA", bytes));
        Assert::IsFalse  (WizardryVolume::TryReadFile ({}, "DRAGON.DATA", bytes));
    }


    TEST_METHOD (AMissingFileOrBlockPastItsEndIsNotRead)
    {
        std::vector<Byte>  disk = Builder::MakeDisk();
        std::vector<Byte>  bytes;

        Assert::IsFalse (WizardryVolume::TryReadBlocks (disk, "SCENARIO.DATA", 0,   1, bytes));
        Assert::IsFalse (WizardryVolume::TryReadBlocks (disk, "SYSTEM.RELOC",  4,   1, bytes));
        Assert::IsFalse (WizardryVolume::TryReadBlocks ({},   "DRAGON.DATA",   0,   1, bytes));
    }


    TEST_METHOD (AWholeVolumeIsReadWithoutTheMap)
    {
        std::vector<Byte>  disk (Builder::kVolumeBlocks * WizardryVolume::kBlockBytes, 0);
        std::vector<Byte>  bytes;

        Builder::PutWord (disk, Builder::kDirectory, 14, Builder::kVolumeBlocks);
        Builder::PutWord (disk, Builder::kDirectory, 16, 1);
        Builder::PutFile (disk, 1, "DRAGON.DATA", 294, 700);
        Builder::PutByte (disk, 398, 5, 0x77);

        Assert::IsTrue   (WizardryVolume::TryReadBlocks (disk, "DRAGON.DATA", 104, 1, bytes));
        Assert::AreEqual (0x77, (int) bytes[5]);
    }


    TEST_METHOD (FindsWizardry5sExperienceTable)
    {
        Rules::ExperienceTable  table;

        Assert::IsTrue (Rules::TryReadWizardry5Table (Builder::MakeDisk(), table));

        Assert::AreEqual ((uint64_t) 800,     table.entries[W::kClassFighter][1]);
        Assert::AreEqual ((uint64_t) 206'633, table.entries[W::kClassMage][11]);
        Assert::AreEqual ((uint64_t) 303'083, table.entries[W::kClassPriest][12]);
        Assert::AreEqual ((uint64_t) 379'900, table.entries[W::kClassNinja][0]);
    }


    TEST_METHOD (LevelsPastTheTableAddTheStep)
    {
        Rules::ExperienceTable  table;

        Assert::IsTrue (Rules::TryReadWizardry5Table (Builder::MakeDisk(), table));

        Assert::AreEqual ((uint64_t) 1'000,             Rules::GetExperienceForLevel (table, W::kClassMage,    2));
        Assert::AreEqual ((uint64_t) 344'388,           Rules::GetExperienceForLevel (table, W::kClassMage,    13));
        Assert::AreEqual ((uint64_t) 344'388 + 294'388, Rules::GetExperienceForLevel (table, W::kClassMage,    14));
        Assert::AreEqual ((uint64_t) 275'405 + 225'405, Rules::GetExperienceForLevel (table, W::kClassFighter, 14));
        Assert::AreEqual (13, Rules::GetLevelForExperience (table, W::kClassMage, 344'388 + 294'387));
        Assert::AreEqual (14, Rules::GetLevelForExperience (table, W::kClassMage, 344'388 + 294'388));
    }


    TEST_METHOD (AHeaderOfAnotherSizeHasNoTable)
    {
        std::vector<Byte>       disk = Builder::MakeDisk();
        Rules::ExperienceTable  table;

        Builder::PutWord (disk, Builder::kHeaderBlock, Builder::kZoneSizesAt + 14, 512);

        Assert::IsFalse (Rules::TryReadWizardry5Table (disk, table));
    }


    TEST_METHOD (ATableThatReadsAsZerosIsNotUsed)
    {
        std::vector<Byte>       disk = Builder::MakeDisk();
        Rules::ExperienceTable  table;

        for (size_t at = 0; at < WizardryVolume::kBlockBytes; at++)
        {
            Builder::PutByte (disk, Builder::kTableBlock + 1, at, 0);
        }

        Assert::IsFalse  (Rules::TryReadWizardry5Table (disk, table));
        Assert::AreEqual ((uint64_t) 0, table.entries[W::kClassFighter][1]);
    }
};
