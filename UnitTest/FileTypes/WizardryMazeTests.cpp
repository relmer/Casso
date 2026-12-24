#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "FileTypes/WizardryMaze.h"
#include "WizardryMazeBuilder.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMazeTests
//
//  Wizardry V's maze: the square a character's record saves, a level's
//  walls and block origins, places as text, and the disk sides found beside
//  the saved game. Wizardry IV's: the levels found through the map on side A.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (WizardryMazeTests)
{
public:

    static constexpr size_t  kDiskBytes = 143360;


    //  A disk side in block order, as a .po file has it, with its side
    //  number and one byte of its walls block.
    static std::vector<Byte> MakeBlockOrderSide (int side, Byte firstWall)
    {
        std::vector<Byte>  bytes (kDiskBytes, 0);



        bytes[WizardryMaze::kSideBlock * WizardryMaze::kWallsBytes + WizardryMaze::kSideAt] = (Byte) side;
        bytes[WizardryMaze::kWallsBlock * WizardryMaze::kWallsBytes]                        = firstWall;

        return bytes;
    }


    //  The words saved for the four squares the party quit the game on, and
    //  the far corner of the deepest level.
    TEST_METHOD (ReadSquare_DecodesTheSavedWord)
    {
        struct { int word; int x; int y; int level; int block; }  cases[] =
        {
            { 0x0421, 1, 4,  1, 0 },
            { 0x0439, 1, 7,  1, 0 },
            { 0x0513, 3, 2, 1, 4 },
            { 0x0551, 1, 2, 1, 5 },
            { 7 | (7 << 3) | (15 << 6) | (8 << 10), 7, 7, 8, 15 },
        };



        for (const auto & expected : cases)
        {
            WizardryMaze::Square  square = WizardryMaze::ReadSquare (expected.word);

            Assert::AreEqual (expected.x,     square.x);
            Assert::AreEqual (expected.y,     square.y);
            Assert::AreEqual (expected.level, square.level);
            Assert::AreEqual (expected.block, square.block);
        }
    }


    //  Level n is on side n + 1, whatever order the sides come in.
    TEST_METHOD (FindLevel_ReadsTheWallsAndOriginsOfTheLevelsSide)
    {
        std::vector<std::vector<Byte>>  sides { WizardryMazeBuilder::MakeSide (3, 0x44), WizardryMazeBuilder::MakeSide (1, 0x22), WizardryMazeBuilder::MakeSide (2, 0x33) };
        WizardryMaze::Level             level;



        Assert::IsTrue   (WizardryMaze::FindLevel (sides, 2, level));
        Assert::AreEqual ((int) 0x33, (int) level.walls[0]);
        Assert::IsTrue   (WizardryMaze::FindLevel (sides, 1, level));
        Assert::AreEqual ((int) 0x22, (int) level.walls[0]);
        Assert::IsTrue   (level.xOrigins == WizardryMazeBuilder::kXOrigins);
        Assert::IsTrue   (level.yOrigins == WizardryMazeBuilder::kYOrigins);
        Assert::IsFalse  (WizardryMaze::FindLevel (sides, 5, level), L"no side 6");
        Assert::IsFalse  (WizardryMaze::FindLevel (sides, 0, level));
    }


    TEST_METHOD (GetPoint_AddsTheBlocksOrigin)
    {
        WizardryMaze::Level  level = WizardryMazeBuilder::MakeLevel();



        Assert::IsTrue   (WizardryMaze::GetPoint ({ 1, 1, 1, 0 },  level) == WizardryMaze::Point { 129, 129 }, L"the castle stairs");
        Assert::IsTrue   (WizardryMaze::GetPoint ({ 0, 0, 1, 3 },  level) == WizardryMaze::Point { 144, 120 });
        Assert::IsTrue   (WizardryMaze::GetPoint ({ 7, 2, 1, 15 }, level) == WizardryMaze::Point { 27, 22 });
        Assert::AreEqual (3,  WizardryMaze::FindBlock (level, { 151, 127 }));
        Assert::AreEqual (15, WizardryMaze::FindBlock (level, { 20, 20 }));
        Assert::AreEqual (-1, WizardryMaze::FindBlock (level, { 128, 127 }), L"rock south of block 0");
        Assert::AreEqual (-1, WizardryMaze::FindBlock (level, { 152, 128 }), L"rock east of block 2");
    }


    TEST_METHOD (GetPositionText_IsTheLevelAndTheDistanceFromTheStairs)
    {
        WizardryMaze::Level  level = WizardryMazeBuilder::MakeLevel();



        Assert::AreEqual (std::wstring (L"Level 1, 0 east, 0 north"),     WizardryMaze::GetPositionText ({ 1, 1, 1, 0 },  &level));
        Assert::AreEqual (std::wstring (L"Level 1, 1 west, 1 south"),     WizardryMaze::GetPositionText ({ 0, 0, 1, 0 },  &level));
        Assert::AreEqual (std::wstring (L"Level 1, 15 east, 9 south"),    WizardryMaze::GetPositionText ({ 0, 0, 1, 3 },  &level));
        Assert::AreEqual (std::wstring (L"Level 1, 109 west, 109 south"), WizardryMaze::GetPositionText ({ 0, 0, 1, 15 }, &level));
        Assert::AreEqual (std::wstring (L"Level 2"),                      WizardryMaze::GetPositionText ({ 3, 4, 2, 5 },  nullptr), L"no disk side");
        Assert::AreEqual (std::wstring (L"Level 3, 4 east, 5 north"),     WizardryMaze::GetPositionText (3, 4, 5));
    }


    //  A south or west side is the neighbor's north or east side, in another
    //  block too, and a wall where no block is beyond it.
    TEST_METHOD (GetWall_DoesNotWrap)
    {
        WizardryMaze::Level  level = WizardryMazeBuilder::MakeLevel();



        level.walls[2 * 3]                                         = 1 << 4;      // block 0 (3, 2) east: a wall
        level.walls[2 * 7]                                         = 2;           // block 0 (7, 0) east: a door
        level.walls[WizardryMaze::kNorthAt + 2 * (3 * 8 + 4) + 1]  = 3 << 6;      // block 3 (4, 7) north: a hidden door

        Assert::AreEqual (1, WizardryMaze::GetWall (level, { 131, 130 }, WizardryMaze::kEast));
        Assert::AreEqual (1, WizardryMaze::GetWall (level, { 132, 130 }, WizardryMaze::kWest));
        Assert::AreEqual (0, WizardryMaze::GetWall (level, { 131, 130 }, WizardryMaze::kNorth));
        Assert::AreEqual (2, WizardryMaze::GetWall (level, { 136, 128 }, WizardryMaze::kWest),  L"block 1's west side is block 0's east side");
        Assert::AreEqual (3, WizardryMaze::GetWall (level, { 148, 128 }, WizardryMaze::kSouth), L"block 2 is north of block 3");
        Assert::AreEqual (1, WizardryMaze::GetWall (level, { 128, 128 }, WizardryMaze::kWest),  L"no block to the west");
        Assert::AreEqual (1, WizardryMaze::GetWall (level, { 128, 128 }, WizardryMaze::kSouth), L"no block to the south");
        Assert::AreEqual (0, WizardryMaze::GetWall (level, { 128, 128 }, WizardryMaze::kNorth));
        Assert::AreEqual (1, WizardryMaze::GetWall (level, { 50, 50 },   WizardryMaze::kNorth), L"rock");
    }


    //  Entries of level 1: the castle stairs, a rope down, a portal, a
    //  shaft, and a sign. The entry numbers are the game's.
    TEST_METHOD (FindLevel_ReadsTheSpecialSquares)
    {
        using Feature = WizardryMaze::Feature;

        std::vector<std::vector<Byte>>  sides { WizardryMazeBuilder::MakeSide (1) };
        WizardryMaze::Level             level;



        WizardryMazeBuilder::PutSpecial (sides[0], 34, 15, 0,  1, 0, 15010);
        WizardryMazeBuilder::PutSpecial (sides[0], 35, 1,  0,  1, 1, 0);
        WizardryMazeBuilder::PutSpecial (sides[0], 52, 1,  1,  2, 6, 2);
        WizardryMazeBuilder::PutSpecial (sides[0], 54, 1,  1,  5, 2, 5);
        WizardryMazeBuilder::PutSpecial (sides[0], 65, 1,  6,  0, 2, 3);
        WizardryMazeBuilder::PutSpecial (sides[0], 95, 1,  15, 7, 7, 1);

        Assert::IsTrue (WizardryMaze::FindLevel (sides, 1, level));

        Assert::IsTrue (WizardryMaze::GetFeature (level, { 129, 129 }) == Feature::Stairs,  L"the castle stairs");
        Assert::IsTrue (WizardryMaze::GetFeature (level, { 138, 134 }) == Feature::Stairs,  L"a rope");
        Assert::IsTrue (WizardryMaze::GetFeature (level, { 27, 27 })   == Feature::Stairs,  L"a ladder in the last entry");
        Assert::IsTrue (WizardryMaze::GetFeature (level, { 129, 128 }) == Feature::Special, L"a sign");
        Assert::IsTrue (WizardryMaze::GetFeature (level, { 141, 130 }) == Feature::Special, L"a shaft");
        Assert::IsTrue (WizardryMaze::GetFeature (level, { 144, 138 }) == Feature::Special, L"a portal");
        Assert::IsTrue (WizardryMaze::GetFeature (level, { 128, 128 }) == Feature::None,    L"an unused entry is at (0, 0) of block 0");
        Assert::IsTrue (WizardryMaze::GetFeature (level, { 50, 50 })   == Feature::None,    L"rock");
    }


    //  A square with several entries has stairs when one of them is stairs,
    //  wherever it is among them.
    TEST_METHOD (FindLevel_StairsComeBeforeOtherEntriesOnTheirSquare)
    {
        using Feature = WizardryMaze::Feature;

        std::vector<std::vector<Byte>>  sides { WizardryMazeBuilder::MakeSide (1) };
        WizardryMaze::Level             level;



        WizardryMazeBuilder::PutSpecial (sides[0], 0, 15, 2, 3, 4, 15000);
        WizardryMazeBuilder::PutSpecial (sides[0], 1, 1,  2, 3, 4, 1);
        WizardryMazeBuilder::PutSpecial (sides[0], 2, 4,  2, 3, 4, 0);
        WizardryMazeBuilder::PutSpecial (sides[0], 3, 9,  2, 5, 4, 723);
        WizardryMazeBuilder::PutSpecial (sides[0], 4, 4,  2, 5, 4, 0);

        Assert::IsTrue (WizardryMaze::FindLevel (sides, 1, level));
        Assert::IsTrue (WizardryMaze::GetFeature (level, { 147, 132 }) == Feature::Stairs);
        Assert::IsTrue (WizardryMaze::GetFeature (level, { 149, 132 }) == Feature::Special);
    }


    //  In block 1, a wall runs along the east side of x 2 and the north side
    //  of y 3, so darkness from (1, 1) is the 3 by 4 squares in the corner.
    //  The fifth place of block 2 has walls on every side. Darkness doesn't
    //  spread to another block.
    TEST_METHOD (FindLevel_ReadsTheDarkness)
    {
        std::vector<std::vector<Byte>>  sides { WizardryMazeBuilder::MakeSide (1) };
        WizardryMaze::Level             level;
        int                             dark  = 0;



        for (int i = 0; i < 4; i++)
        {
            WizardryMazeBuilder::PutWall (sides[0], 1, 2, i, false);
        }

        for (int i = 0; i < 3; i++)
        {
            WizardryMazeBuilder::PutWall (sides[0], 1, i, 3, true);
        }

        for (auto [x, y, isNorth] : { std::tuple { 6, 7, false }, std::tuple { 5, 7, false }, std::tuple { 6, 6, true } })
        {
            WizardryMazeBuilder::PutWall (sides[0], 2, x, y, isNorth);
        }

        WizardryMazeBuilder::PutDark (sides[0], 1, 0, 1, 1);
        WizardryMazeBuilder::PutDark (sides[0], 2, 4, 6, 7);

        Assert::IsTrue (WizardryMaze::FindLevel (sides, 1, level));

        for (int y = 120; y < 160; y++)
        {
            for (int x = 128; x < 160; x++)
            {
                dark += WizardryMaze::IsDark (level, { x, y }) ? 1 : 0;
            }
        }

        Assert::AreEqual (3 * 4 + 1, dark);
        Assert::IsTrue   (WizardryMaze::IsDark (level, { 136, 128 }));
        Assert::IsTrue   (WizardryMaze::IsDark (level, { 138, 131 }));
        Assert::IsFalse  (WizardryMaze::IsDark (level, { 139, 131 }), L"past the wall");
        Assert::IsFalse  (WizardryMaze::IsDark (level, { 135, 128 }), L"another block");
        Assert::IsTrue   (WizardryMaze::IsDark (level, { 150, 135 }));
        Assert::IsFalse  (WizardryMaze::IsDark (level, { 128, 128 }), L"(0, 0) is an unused place");
        Assert::IsFalse  (WizardryMaze::IsDark (level, { 50, 50 }),   L"rock");
    }


    //  Sides of Wizardry IV have the same side numbers. The level and its
    //  special squares are from the side of Wizardry V in either order.
    TEST_METHOD (FindLevel_SkipsAWizardry4SideInEitherOrder)
    {
        using Feature = WizardryMaze::Feature;

        std::vector<Byte>               side4 = WizardryMazeBuilder::MakeWizardry4SideWithData (2, 262, WizardryMazeBuilder::MakeWizardry4Level());
        std::vector<Byte>               side5 = WizardryMazeBuilder::MakeSide (1, 0x22);
        std::vector<std::vector<Byte>>  orders[2];
        WizardryMaze::Level             level;



        WizardryMazeBuilder::PutSpecial (side5, 35, 1, 0, 1, 1, 0);

        orders[0] = { side4, side5 };
        orders[1] = { side5, side4 };

        for (const std::vector<std::vector<Byte>> & sides : orders)
        {
            Assert::IsTrue   (WizardryMaze::FindLevel (sides, 1, level));
            Assert::AreEqual ((int) 0x22, (int) level.walls[0]);
            Assert::IsTrue   (level.xOrigins == WizardryMazeBuilder::kXOrigins);
            Assert::IsTrue   (WizardryMaze::GetFeature (level, { 129, 129 }) == Feature::Stairs);
            Assert::IsTrue   (WizardryMaze::GetFeature (level, { 130, 130 }) == Feature::None);
        }

        Assert::IsFalse (WizardryMaze::FindLevel (std::vector<std::vector<Byte>> { side4 }, 1, level), L"only Wizardry IV's side");
    }


    //  Blocks of a level can touch and can't overlap.
    TEST_METHOD (FindLevel_RejectsASideWithOverlappingBlocks)
    {
        std::vector<std::vector<Byte>>  sides { WizardryMazeBuilder::MakeSide (1) };
        WizardryMaze::Level             level;



        WizardryMazeBuilder::Put (sides[0], WizardryMaze::kOriginsBlock, WizardryMaze::kXOriginsAt + 15, 120);
        WizardryMazeBuilder::Put (sides[0], WizardryMaze::kOriginsBlock, WizardryMaze::kYOriginsAt + 15, 128);
        Assert::IsTrue  (WizardryMaze::FindLevel (sides, 1, level), L"block 15 touches block 0");

        WizardryMazeBuilder::Put (sides[0], WizardryMaze::kOriginsBlock, WizardryMaze::kXOriginsAt + 15, 121);
        Assert::IsFalse (WizardryMaze::FindLevel (sides, 1, level), L"block 15 overlaps block 0");
    }


    TEST_METHOD (FindClusters_GroupsTheBlocksThatTouch)
    {
        WizardryMaze::Level                 level    = WizardryMazeBuilder::MakeLevel();
        std::vector<WizardryMaze::Cluster>  clusters = WizardryMaze::FindClusters (level);



        Assert::AreEqual ((size_t) 2,  clusters.size());
        Assert::AreEqual ((size_t) 15, clusters[0].blocks.size());
        Assert::AreEqual (128,         clusters[0].left);
        Assert::AreEqual (120,         clusters[0].bottom);
        Assert::AreEqual (32,          clusters[0].width);
        Assert::AreEqual (40,          clusters[0].height);
        Assert::IsTrue   (clusters[1].blocks == std::vector<int> { 15 });
        Assert::AreEqual (8,           clusters[1].width);
        Assert::AreEqual (8,           clusters[1].height);

        level.xOrigins = { 118, 126, 134, 118, 126, 134, 118, 126, 134, 9,  13, 205, 213, 147, 155, 161 };
        level.yOrigins = { 118, 118, 118, 126, 126, 126, 134, 134, 134, 13, 21, 63,  60,  217, 222, 214 };
        clusters       = WizardryMaze::FindClusters (level);

        Assert::AreEqual ((size_t) 4, clusters.size(), L"level 8's blocks");
        Assert::AreEqual ((size_t) 9, clusters[0].blocks.size());
        Assert::IsTrue   (clusters[1].blocks == std::vector<int> { 13, 14, 15 });
        Assert::IsTrue   (clusters[2].blocks == std::vector<int> { 9, 10 });
        Assert::IsTrue   (clusters[3].blocks == std::vector<int> { 11, 12 });
        Assert::AreEqual (16, clusters[3].width);
        Assert::AreEqual (11, clusters[3].height);
    }


    TEST_METHOD (Wizardry4_FindsTheSideOfEachLevel)
    {
        std::vector<Byte>  disk = WizardryMazeBuilder::MakeWizardry4Disk();



        Assert::AreEqual (14, WizardryMaze::CountWizardry4Levels (disk));
        Assert::AreEqual (4,  WizardryMaze::FindWizardry4Side (disk, 1));
        Assert::AreEqual (3,  WizardryMaze::FindWizardry4Side (disk, 2));
        Assert::AreEqual (2,  WizardryMaze::FindWizardry4Side (disk, 11));
        Assert::AreEqual (4,  WizardryMaze::FindWizardry4Side (disk, 13));
        Assert::AreEqual (0,  WizardryMaze::FindWizardry4Side (disk, 12), L"on no side");
        Assert::AreEqual (0,  WizardryMaze::FindWizardry4Side (disk, 0));
        Assert::AreEqual (0,  WizardryMaze::FindWizardry4Side (disk, 15), L"past the last level");
    }


    TEST_METHOD (Wizardry4_AnotherRecordSizeHasNoLevels)
    {
        std::vector<Byte>  disk = WizardryMazeBuilder::MakeWizardry4Disk();



        WizardryVolumeBuilder::PutWord (disk, 218, WizardryMaze::kLevelBytesAt, 894);

        Assert::AreEqual (0, WizardryMaze::CountWizardry4Levels (disk));
        Assert::AreEqual (0, WizardryMaze::CountWizardry4Levels ({}));
        Assert::AreEqual (0, WizardryMaze::FindWizardry4Side (disk, 11));
    }


    //  Level 11 is at block 262 of side B. A side of Wizardry V before it with
    //  the same number has no level there.
    TEST_METHOD (Wizardry4_FindLevel_ReadsTheRecordFromItsSide)
    {
        std::vector<Byte>               disk   = WizardryMazeBuilder::MakeWizardry4Disk();
        std::vector<Byte>               level  = WizardryMazeBuilder::MakeWizardry4Level();
        std::vector<std::vector<Byte>>  sides  { WizardryMazeBuilder::MakeSide (1, 0x22), WizardryMazeBuilder::MakeWizardry4Side (3, 252, level), WizardryMazeBuilder::MakeWizardry4Side (2, 262, level) };
        std::vector<Byte>               record;



        Assert::IsTrue  (WizardryMaze::FindWizardry4Level (disk, sides, 11, record));
        Assert::IsTrue  (record == level);
        Assert::IsTrue  (WizardryMaze::FindWizardry4Level (disk, sides, 2, record));
        Assert::IsFalse (WizardryMaze::FindWizardry4Level (disk, sides, 1, record), L"no side D");
        Assert::IsTrue  (record.empty());
        Assert::IsFalse (WizardryMaze::FindWizardry4Level (disk, sides, 12, record), L"on no side");
        Assert::IsFalse (WizardryMaze::FindWizardry4Level (disk, sides, 0, record));
        Assert::IsFalse (WizardryMaze::FindWizardry4Level (disk, {}, 11, record));
    }


    //  A side of Wizardry V with the same number has other data in the
    //  record's blocks.
    TEST_METHOD (Wizardry4_FindLevel_SkipsAWizardry5SideInEitherOrder)
    {
        std::vector<Byte>               disk  = WizardryMazeBuilder::MakeWizardry4Disk();
        std::vector<Byte>               level = WizardryMazeBuilder::MakeWizardry4Level();
        std::vector<Byte>               side4 = WizardryMazeBuilder::MakeWizardry4SideWithData (2, 262, level);
        std::vector<Byte>               side5 = WizardryMazeBuilder::MakeSide (1, 0x22);
        std::vector<std::vector<Byte>>  orders[2];
        std::vector<Byte>               record;



        for (size_t i = 0; i < WizardryMaze::kWizardry4Bytes; i++)
        {
            WizardryVolumeBuilder::PutByte (side5, 262, i, 0xFF);
        }

        orders[0] = { side4, side5 };
        orders[1] = { side5, side4 };

        for (const std::vector<std::vector<Byte>> & sides : orders)
        {
            Assert::IsTrue (WizardryMaze::FindWizardry4Level (disk, sides, 11, record));
            Assert::IsTrue (record == level);
        }
    }


    TEST_METHOD (Wizardry4_FindLevel_RejectsBytesThatAreNotALevel)
    {
        std::vector<Byte>               disk     = WizardryMazeBuilder::MakeWizardry4Disk();
        std::vector<Byte>               badType  = WizardryMazeBuilder::MakeWizardry4Level();
        std::vector<Byte>               badTail  = badType;
        std::vector<std::vector<Byte>>  sides;
        std::vector<Byte>               record;



        badType[762]  = 0x0D;
        badTail[1000] = 1;

        for (const std::vector<Byte> & bad : { badType, badTail, std::vector<Byte> (WizardryMaze::kWizardry4Bytes, 0) })
        {
            sides = { WizardryMazeBuilder::MakeWizardry4Side (2, 262, bad) };

            Assert::IsFalse (WizardryMaze::FindWizardry4Level (disk, sides, 11, record));
        }
    }


    TEST_METHOD (GetDisplayedLevel_IsTheNumberTheGameDisplays)
    {
        Assert::AreEqual (0,  WizardryMaze::GetDisplayedLevel (1));
        Assert::AreEqual (10, WizardryMaze::GetDisplayedLevel (11));
        Assert::AreEqual (11, WizardryMaze::GetDisplayedLevel (12));
        Assert::AreEqual (-1, WizardryMaze::GetDisplayedLevel (13));
        Assert::AreEqual (-2, WizardryMaze::GetDisplayedLevel (14));
        Assert::AreEqual (14, WizardryMaze::GetDisplayedLevel (15));
    }


    //  The maze sides beside the saved game: other disk images, of any
    //  format, with a maze side's number. The saved game's disk, a file that
    //  isn't a disk image and one too big to be a disk side are passed over.
    TEST_METHOD (FindSides_KeepsTheMazeSidesInTheFolder)
    {
        FakeDiskFileIo                  fileIo;
        std::vector<std::vector<Byte>>  sides;
        std::vector<Byte>               big  (2 * 1024 * 1024, 0);
        std::vector<int>                numbers;



        fileIo.files["C:\\Wiz\\A.po"]   = MakeBlockOrderSide (1, 0x11);
        fileIo.files["C:\\Wiz\\B.po"]   = MakeBlockOrderSide (2, 0x22);
        fileIo.files["C:\\Wiz\\C.dsk"]  = WizardryMazeBuilder::MakeSide (2);
        fileIo.files["C:\\Wiz\\D.txt"]  = MakeBlockOrderSide (4, 0x44);
        fileIo.files["C:\\Wiz\\Big.po"] = big;

        for (const auto & [path, bytes] : fileIo.files)
        {
            fileIo.stamps[path] = FileStamp { bytes.size(), 0 };
        }

        WizardryMaze::FindSides (fileIo, "C:\\Wiz\\A.po", sides);

        for (const std::vector<Byte> & side : sides)
        {
            numbers.push_back (WizardryMaze::GetSide (side));
        }

        Assert::IsTrue   (numbers == std::vector<int> { 2, 3 });
        Assert::AreEqual ((int) 0x22, (int) sides[0][ProDosSkeleton::GetBlockByteOffset (sides[0].size(), WizardryMaze::kWallsBlock, 0)]);
    }


    //  Each file is read once until its size or modification time changes,
    //  including one that isn't a maze side.
    TEST_METHOD (FindSides_ReadsEachFileOnce)
    {
        FakeDiskFileIo                  fileIo;
        std::vector<std::vector<Byte>>  sides;



        fileIo.files["C:\\WizCache\\A.po"] = MakeBlockOrderSide (1, 0x11);
        fileIo.files["C:\\WizCache\\B.po"] = MakeBlockOrderSide (2, 0x22);
        fileIo.files["C:\\WizCache\\S.po"] = MakeBlockOrderSide (1, 0x55);

        for (const auto & [path, bytes] : fileIo.files)
        {
            fileIo.stamps[path] = FileStamp { bytes.size(), 100 };
        }

        Assert::IsFalse (WizardryMaze::AreSidesCached (fileIo, "C:\\WizCache\\A.po"));

        WizardryMaze::FindSides (fileIo, "C:\\WizCache\\A.po", sides);
        Assert::AreEqual (2, fileIo.wholeReads);
        Assert::IsTrue   (WizardryMaze::AreSidesCached (fileIo, "C:\\WizCache\\A.po"));

        WizardryMaze::FindSides (fileIo, "C:\\WizCache\\A.po", sides);
        Assert::AreEqual (2, fileIo.wholeReads, L"both from the cache");
        Assert::AreEqual ((size_t) 1, sides.size());
        Assert::AreEqual (2, WizardryMaze::GetSide (sides[0]));

        fileIo.files["C:\\WizCache\\B.po"]               = MakeBlockOrderSide (3, 0x33);
        fileIo.stamps["C:\\WizCache\\B.po"].modifiedUnix = 101;
        Assert::IsFalse (WizardryMaze::AreSidesCached (fileIo, "C:\\WizCache\\A.po"));

        WizardryMaze::FindSides (fileIo, "C:\\WizCache\\A.po", sides);
        Assert::AreEqual (3, fileIo.wholeReads, L"only the changed file");
        Assert::AreEqual (3, WizardryMaze::GetSide (sides[0]));
    }


    //  A file that can't be read is read again by the next call.
    TEST_METHOD (FindSides_ReadsAFailedFileAgain)
    {
        FakeDiskFileIo                  fileIo;
        std::vector<std::vector<Byte>>  sides;



        fileIo.files["C:\\WizFail\\A.po"]  = MakeBlockOrderSide (1, 0x11);
        fileIo.files["C:\\WizFail\\B.po"]  = MakeBlockOrderSide (2, 0x22);
        fileIo.stamps["C:\\WizFail\\B.po"] = FileStamp { kDiskBytes, 100 };

        fileIo.failNextRead = true;
        WizardryMaze::FindSides (fileIo, "C:\\WizFail\\A.po", sides);
        Assert::IsTrue  (sides.empty());
        Assert::IsFalse (WizardryMaze::AreSidesCached (fileIo, "C:\\WizFail\\A.po"));

        WizardryMaze::FindSides (fileIo, "C:\\WizFail\\A.po", sides);
        Assert::AreEqual ((size_t) 1, sides.size());
    }
};
