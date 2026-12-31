#include "Pch.h"

#include "Ui/Debugger/Panes/DiskLanes.h"
#include "Ui/Debugger/Panes/DiskLogText.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLanesTests
//
//  Each drive's lane on the disk log's graph, from the log's rows.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskLanesTests)
{
    using Rows = DiskLanes::Rows;

    static constexpr uint64_t  kLast = 1'000'000;


    static DiskLogRow  Row (uint64_t cycle, Disk2EventType type, int drive = 0)
    {
        DiskLogRow  row;



        row.position    = cycle;
        row.cycle       = cycle;
        row.event.type  = type;
        row.event.cycle = cycle;
        row.event.slot  = 6;
        row.event.drive = (int8_t) drive;

        return row;
    }


    static DiskLogRow  Sector (uint64_t cycle, Disk2EventType type, int track, int sector)
    {
        DiskLogRow  row = Row (cycle, type);



        row.event.payload.dataMark = { track, sector, 254, 256 };
        return row;
    }


    static DiskLogRow  Block (uint64_t cycle, BlockDeviceOp op, uint32_t block)
    {
        DiskLogRow  row = Row (cycle, Disk2EventType::BlockDrive);



        row.event.slot          = 7;
        row.event.payload.block = { block, 1, 6, BlockDeviceKind::Scsi, op, 0 };
        return row;
    }


    static std::vector<CommLane>  Build (const Rows & rows, uint64_t first = 0, uint64_t last = kLast, uint64_t before = UINT64_MAX)
    {
        std::vector<CommLane>  lanes;



        DiskLanes::Build (rows, before, first, last, lanes);
        return lanes;
    }


    static void  AssertInOrder (const CommLane & lane)
    {
        for (size_t i = 0; i < lane.segments.size(); i++)
        {
            Assert::IsTrue (lane.segments[i].first < lane.segments[i].last, L"a segment has a length");
            Assert::IsTrue (i == 0 || lane.segments[i - 1].last <= lane.segments[i].first, L"and is after the one before it");
        }
    }


public:

    //  The motor on, a sector read, one written, and the motor off.
    TEST_METHOD (AFloppyDrivesLaneHasItsMotorReadsAndWrites)
    {
        std::vector<CommLane>  lanes = Build ({ Row    (100'000, Disk2EventType::MotorEngaged),
                                                Sector (300'000, Disk2EventType::DataRead,  17, 3),
                                                Sector (500'000, Disk2EventType::DataWrite, 17, 4),
                                                Row    (700'000, Disk2EventType::MotorDisengaged) });
        const CommSegment    * read  = nullptr;
        const CommSegment    * write = nullptr;
        const CommSegment    * idle  = nullptr;



        Assert::AreEqual<size_t> (1, lanes.size());
        Assert::AreEqual (L"5.25-inch drive 1", lanes[0].name.c_str());
        AssertInOrder    (lanes[0]);

        read  = CommGraph::FindSegment (lanes[0], 295'000);
        write = CommGraph::FindSegment (lanes[0], 495'000);
        idle  = CommGraph::FindSegment (lanes[0], 200'000);

        Assert::IsNotNull (read);
        Assert::AreEqual  (L"reading track 17, sector 3", read->note.c_str());
        Assert::IsTrue    (read->argb == DiskLanes::kReadArgb);
        Assert::AreEqual  (28 + 17 * 4, read->level, L"the first track is a fifth of the way up");

        Assert::IsNotNull (write);
        Assert::AreEqual  (L"writing track 17, sector 4", write->note.c_str());
        Assert::IsTrue    (write->argb == DiskLanes::kWriteArgb);

        Assert::IsNotNull (idle);
        Assert::AreEqual  (L"motor on, track 17", idle->note.c_str());
        Assert::IsNull    (CommGraph::FindSegment (lanes[0], 50'000),  L"off before it turned on");
        Assert::IsNull    (CommGraph::FindSegment (lanes[0], 800'000), L"and after it turned off");
    }


    //  The log can begin with the motor on.
    TEST_METHOD (AMotorTurnedOffWasOnSinceTheLogsStart)
    {
        std::vector<CommLane>  lanes = Build ({ Row (100'000, Disk2EventType::DiskInserted), Row (400'000, Disk2EventType::MotorDisengaged) });



        Assert::IsNotNull (CommGraph::FindSegment (lanes[0], 300'000));
        Assert::IsNull    (CommGraph::FindSegment (lanes[0], 500'000));
    }


    TEST_METHOD (SelectingTheOtherDriveMovesTheMotorToIt)
    {
        DiskLogRow             select = Row (300'000, Disk2EventType::DriveSelect, 1);
        std::vector<CommLane>  lanes  = Build ({ Row (100'000, Disk2EventType::MotorEngaged), select });



        Assert::AreEqual<size_t> (2, lanes.size());
        Assert::IsNotNull (CommGraph::FindSegment (lanes[0], 200'000));
        Assert::IsNull    (CommGraph::FindSegment (lanes[0], 400'000));
        Assert::IsNull    (CommGraph::FindSegment (lanes[1], 200'000));
        Assert::IsNotNull (CommGraph::FindSegment (lanes[1], 400'000));
    }


    //  A hard disk's lane is as high as its last block in the log.
    TEST_METHOD (AHardDisksLaneHasAMarkForEachTransfer)
    {
        std::vector<CommLane>  lanes = Build ({ Block (100'000, BlockDeviceOp::Read, 2), Block (500'000, BlockDeviceOp::Write, 999) });



        Assert::AreEqual  (1199, lanes[0].maxLevel);
        Assert::AreEqual  (200 + 2, lanes[0].segments[0].level);
        Assert::AreEqual  (L"idle", lanes[0].restNote.c_str());
        Assert::AreEqual<size_t> (2, lanes[0].segments.size());
        Assert::AreEqual  (L"reading block 2",   lanes[0].segments[0].note.c_str());
        Assert::AreEqual  (L"writing block 999", lanes[0].segments[1].note.c_str());
        Assert::AreEqual  (1199, lanes[0].segments[1].level);
    }


    //  A write in the same place as a read has the write's color.
    TEST_METHOD (AWriteIsNotHiddenByARead)
    {
        std::vector<CommLane>  lanes = Build ({ Block (100'000, BlockDeviceOp::Write, 2), Block (100'000, BlockDeviceOp::Read, 3) });



        Assert::AreEqual<size_t> (1, lanes[0].segments.size());
        Assert::IsTrue (lanes[0].segments[0].argb == DiskLanes::kWriteArgb);
    }


    //  Insertions, file changes, and errors are of the lane's full height, over
    //  what the drive was doing.
    TEST_METHOD (MarksAreOverTheLanesOtherSegments)
    {
        static constexpr std::string_view  kPath   = "C:\\Disks\\Work.dsk";
        DiskLogRow                         changed = Row (300'000, Disk2EventType::FileChanged);
        std::vector<CommLane>              lanes;
        const CommSegment                * mark    = nullptr;



        changed.event.payload.file = { 0, (uint8_t) ChangeAction::ReloadInPlace };
        changed.data               = std::make_shared<const std::vector<Byte>> (kPath.begin(), kPath.end());

        lanes = Build ({ Row (100'000, Disk2EventType::MotorEngaged), changed, Row (302'000, Disk2EventType::DiskInserted), Sector (600'000, Disk2EventType::DataChecksumError, 5, 1) });
        AssertInOrder (lanes[0]);

        mark = CommGraph::FindSegment (lanes[0], 300'500);
        Assert::IsNotNull (mark);
        Assert::IsTrue    (mark->argb == DiskLanes::kChangedArgb);
        Assert::AreEqual  (lanes[0].maxLevel, mark->level);
        Assert::AreEqual  (L"file changed outside Casso: Work.dsk. Casso loaded the new version.", mark->note.c_str());

        mark = CommGraph::FindSegment (lanes[0], 302'500);
        Assert::IsNotNull (mark);
        Assert::AreEqual  (L"disk inserted", mark->note.c_str());

        mark = CommGraph::FindSegment (lanes[0], 600'500);
        Assert::IsNotNull (mark);
        Assert::IsTrue    (mark->argb == DiskLanes::kErrorArgb);
        Assert::IsNotNull (CommGraph::FindSegment (lanes[0], 400'000), L"the motor is on after the marks");
    }


    //  With a long time on the graph, a run of sectors of a track is one
    //  segment.
    TEST_METHOD (ALongTimeHasFewSegments)
    {
        constexpr uint64_t     kLong = 1'000'000'000;
        Rows                   rows  = { Row (1, Disk2EventType::MotorEngaged) };
        std::vector<CommLane>  lanes;



        for (int i = 1; i < 10'000; i++)
        {
            rows.push_back (Sector ((uint64_t) i * 12'000, Disk2EventType::DataRead, 17, i % 16));
        }

        lanes = Build (rows, 0, kLong);

        AssertInOrder  (lanes[0]);
        Assert::IsTrue (lanes[0].segments.size() < 10);
    }


    //  Rows past the machine's position aren't in the lanes, and neither is a
    //  drive with no other rows.
    TEST_METHOD (RowsPastThePositionAreNotUsed)
    {
        std::vector<CommLane>  lanes = Build ({ Block (100'000, BlockDeviceOp::Read, 2), Row (500'000, Disk2EventType::DiskInserted) }, 0, kLast, 400'000);



        Assert::AreEqual<size_t> (1, lanes.size());
    }


    TEST_METHOD (DrivesWithTheSameNameHaveTheirSlots)
    {
        DiskLogRow             other = Row (200'000, Disk2EventType::DiskInserted);
        std::vector<CommLane>  lanes;



        other.event.slot = 5;
        lanes            = Build ({ Row (100'000, Disk2EventType::DiskInserted), other });

        Assert::AreEqual (L"S5 5.25-inch drive 1", lanes[0].name.c_str());
        Assert::AreEqual (L"S6 5.25-inch drive 1", lanes[1].name.c_str());
    }


    //  A change in the file of a disk that is in a 3.5-inch or hard drive is in
    //  that drive's lane.
    TEST_METHOD (AFileChangeIsInItsDrivesLane)
    {
        DiskLogRow             floppy = Row (100'000, Disk2EventType::FileChanged);
        DiskLogRow             hard   = Row (200'000, Disk2EventType::FileChanged);
        std::vector<CommLane>  lanes;



        floppy.event.slot         = 0;
        floppy.event.payload.file = { 0, (uint8_t) ChangeAction::Ask, Disk2EventType::Floppy35 };
        hard.event.slot           = 7;
        hard.event.drive          = -1;
        hard.event.payload.file   = { 0, (uint8_t) ChangeAction::Ask, Disk2EventType::BlockDrive, BlockDeviceKind::Scsi, 3 };

        lanes = Build ({ floppy, hard });

        Assert::AreEqual ((size_t) 2, lanes.size());
        Assert::IsTrue   (lanes[0].name.contains (L"3.5-inch drive 1"), lanes[0].name.c_str());
        Assert::IsTrue   (lanes[1].name.contains (L"SCSI ID 3"),        lanes[1].name.c_str());
        Assert::AreEqual (std::wstring (L"idle"), lanes[1].restNote);
    }


    TEST_METHOD (AFileChangesTextHasTheFilesTime)
    {
        static constexpr std::string_view  kPath = "C:\\Disks\\Work.dsk";
        DiskLogRow                         row   = Row (1, Disk2EventType::FileChanged);
        std::vector<Byte>                  bytes (kPath.begin(), kPath.end());
        std::wstring                       text;



        row.event.payload.file = { 0x01DC345678ABCDEF, (uint8_t) ChangeAction::Ask };
        text                   = DiskLogText::GetDetail (row.event, &bytes);

        Assert::IsTrue (text.starts_with (L"Work.dsk, saved "), text.c_str());
        Assert::IsTrue (text.ends_with (L". Casso asked which version to use."), text.c_str());
    }
};
