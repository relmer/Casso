#include "Pch.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Floppy35/Gcr35Track.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/Woz35Builder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35DriveTests
//
//  The Sony mechanism's registers and commands, disk sizes, and written
//  tracks decoded back into the image.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Sony35DriveTests)
{
public:

    static constexpr const char *  kPath       = "d.po";
    static constexpr int       kRegDiskIn   = 0x2;
    static constexpr int       kRegMotor    = 0x8;
    static constexpr int       kRegTrack0   = 0xA;
    static constexpr int       kRegReady    = 0xB;
    static constexpr int       kRegProtect  = 0x6;
    static constexpr int       kCmdIn       = 0x0;
    static constexpr int       kCmdOut      = 0x1;
    static constexpr int       kCmdStep     = 0x4;
    static constexpr int       kCmdMotorOn  = 0x8;
    static constexpr int       kCmdMotorOff = 0x9;
    static constexpr int       kCmdEject    = 0xD;
    static constexpr uint64_t  kSecondNs    = 1'000'000'000;


    static void SelectRegister (Sony35Drive & drive, int reg, bool lstrb)
    {
        drive.SetSel ((reg & 2) != 0);
        drive.SetPhases ((reg & 4) != 0, (reg & 8) != 0, (reg & 1) != 0, lstrb);
    }


    static bool Sense (Sony35Drive & drive, int reg)
    {
        SelectRegister (drive, reg, false);

        return drive.GetSense();
    }


    static void Command (Sony35Drive & drive, int command)
    {
        SelectRegister (drive, command, false);
        SelectRegister (drive, command, true);
        SelectRegister (drive, command, false);
    }


    static void Insert (FakeDiskFileIo & io, Sony35Drive & drive, size_t blocks, Byte fill = 0)
    {
        std::vector<Byte>  image (blocks * Gcr35Track::kDataBytes, fill);
        std::wstring       error;



        io.files[kPath]  = image;
        io.stamps[kPath] = FileStamp { image.size(), 1 };

        Assert::AreEqual (S_OK, drive.Insert (io, kPath, {}, error));
    }


    //  The SuperDrive's lines are low on an 800K drive: not a SuperDrive, not
    //  in MFM mode, no index pulse, no 1.44 MB disk. The disk switched line
    //  is set by an insert and cleared by its command.
    TEST_METHOD (SuperDriveLines_ReadLowOnAnEightHundredKDrive)
    {
        constexpr int  kRegIndex0     = 0x1;
        constexpr int  kRegIndex1     = 0x3;
        constexpr int  kRegSuperDrive = 0x5;
        constexpr int  kRegMfmMode    = 0x7;
        constexpr int  kRegSwitched   = 0xC;
        constexpr int  kRegHighDens   = 0xF;
        constexpr int  kCmdClear      = 0x3;

        FakeDiskFileIo  io;
        Sony35Drive     drive (0);



        Insert (io, drive, Gcr35Track::kBlocksTwoSides);

        for (int reg : { kRegIndex0, kRegIndex1, kRegSuperDrive, kRegMfmMode, kRegHighDens })
        {
            Assert::IsFalse (Sense (drive, reg), std::format (L"register {:X}", reg).c_str());
        }

        Assert::IsTrue (Sense (drive, kRegSwitched), L"set by the insert");
        Command (drive, kCmdClear);
        Assert::IsFalse (Sense (drive, kRegSwitched), L"cleared by the command");
    }


    TEST_METHOD (Activity_SetByACellOnATurningDisk)
    {
        FakeDiskFileIo  io;
        Sony35Drive     drive (0);



        (void) drive.ReadCell (0);
        Assert::IsFalse (drive.ConsumeActivity(), L"no disk, nothing turns");

        Insert (io, drive, Gcr35Track::kBlocksTwoSides);
        Command (drive, kCmdMotorOn);
        (void) drive.ConsumeActivity();
        (void) drive.ReadCell (0);

        Assert::IsTrue  (drive.ConsumeActivity());
        Assert::IsFalse (drive.ConsumeActivity(), L"the flag clears once read");

        drive.SetRealSpeed (true);
        (void) drive.ReadCell (0);
        Assert::IsFalse (drive.ConsumeActivity(), L"a drive set to load at real speed");
    }


    //  A head step, the motor-on command and a status read count, as on the
    //  //c Plus the accelerator slows for each of them.
    TEST_METHOD (Activity_SetByACommandOrAStatusRead)
    {
        FakeDiskFileIo  io;
        Sony35Drive     drive (0);



        Insert (io, drive, Gcr35Track::kBlocksTwoSides);

        Command (drive, kCmdMotorOn);
        Assert::IsTrue (drive.ConsumeActivity(), L"motor on");

        Command (drive, kCmdStep);
        Assert::IsTrue (drive.ConsumeActivity(), L"a head step");

        (void) drive.GetSense();
        Assert::IsTrue (drive.ConsumeActivity(), L"a status read");
    }


    TEST_METHOD (Activity_NotSetWhenEmptyStoppedOrAtRealSpeed)
    {
        FakeDiskFileIo  io;
        Sony35Drive     empty (0);
        Sony35Drive     drive (0);



        Command (empty, kCmdMotorOn);
        Command (empty, kCmdStep);
        (void) empty.GetSense();
        Assert::IsFalse (empty.ConsumeActivity(), L"an empty drive");

        Insert (io, drive, Gcr35Track::kBlocksTwoSides);
        Command (drive, kCmdStep);
        (void) drive.GetSense();
        Assert::IsFalse (drive.ConsumeActivity(), L"the motor is off");

        drive.SetRealSpeed (true);
        Command (drive, kCmdMotorOn);
        Command (drive, kCmdStep);
        (void) drive.GetSense();
        Assert::IsFalse (drive.ConsumeActivity(), L"a drive set to load at real speed");
    }


    TEST_METHOD (DiskInPlace_FollowsInsertAndEject)
    {
        FakeDiskFileIo  io;
        Sony35Drive     drive (0);



        Assert::IsTrue (Sense (drive, kRegDiskIn), L"no disk reads 1");

        Insert (io, drive, Gcr35Track::kBlocksTwoSides);
        Assert::IsFalse (Sense (drive, kRegDiskIn));
        Assert::IsTrue  (Sense (drive, kRegProtect), L"a writable disk reads 1");

        Command (drive, kCmdEject);
        Assert::IsFalse (Sense (drive, kRegDiskIn), L"the eject takes time");

        drive.Advance (kSecondNs);
        Assert::IsTrue (Sense (drive, kRegDiskIn));
        Assert::IsFalse (drive.HasDisk());
    }


    //  An insert and an eject by the guest each report the image's path.
    TEST_METHOD (LoadListener_GetsThePathOfEachDisk)
    {
        FakeDiskFileIo            io;
        Sony35Drive               drive (0);
        std::vector<std::string>  loads;



        drive.SetLoadListener ([&loads] (bool isLoaded, const std::string & path) { loads.push_back ((isLoaded ? "in " : "out ") + path); });

        Insert  (io, drive, Gcr35Track::kBlocksTwoSides);
        Command (drive, kCmdEject);
        drive.Advance (kSecondNs);

        Assert::IsTrue (loads == std::vector<std::string> { std::string ("in ") + kPath, std::string ("out ") + kPath });
    }


    TEST_METHOD (Insert_RejectsOtherSizes)
    {
        FakeDiskFileIo     io;
        Sony35Drive        drive (0);
        std::vector<Byte>  image (280 * Gcr35Track::kDataBytes, 0);
        std::wstring       error;



        io.files[kPath]  = image;
        io.stamps[kPath] = FileStamp { image.size(), 1 };

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_BAD_FORMAT), drive.Insert (io, kPath, {}, error));
        Assert::IsFalse (drive.HasDisk());
        Assert::IsFalse (error.empty());
    }


    TEST_METHOD (Motor_ReadyAfterSpinUp)
    {
        FakeDiskFileIo  io;
        Sony35Drive     drive (0);



        Insert (io, drive, Gcr35Track::kBlocksTwoSides);

        Command (drive, kCmdMotorOn);
        Assert::IsFalse (Sense (drive, kRegMotor), L"motor on reads 0");
        Assert::IsTrue  (Sense (drive, kRegReady), L"not ready while it spins up");

        drive.Advance (kSecondNs);
        Assert::IsFalse (Sense (drive, kRegReady));

        Command (drive, kCmdMotorOff);
        Assert::IsTrue (Sense (drive, kRegMotor));
    }


    //  The operations a drive reports, in order.
    struct EventLog : public IFloppy35EventSink
    {
        void  OnFloppy35Event (const Floppy35Event & event) override { ops.push_back (event.op); }

        std::vector<Floppy35Op>  ops;
    };


    //  WITHOUT A DISK THE SPINDLE DOESN'T TURN: the motor-on command is
    //  latched, and the register reads it, but the motor starts only when a
    //  disk is in. An eject stops the motor before the disk comes out.
    TEST_METHOD (Motor_TurnsOnlyWithADisk)
    {
        FakeDiskFileIo  io;
        Sony35Drive     drive (0);
        EventLog        log;



        drive.SetFloppy35EventSink (&log);

        Command (drive, kCmdMotorOn);
        Assert::IsFalse (Sense (drive, kRegMotor), L"the command is latched");
        Assert::IsFalse (drive.IsMotorOn(), L"an empty drive's spindle doesn't turn");
        Assert::IsTrue (log.ops.empty(), L"no motor event for an empty drive");

        Insert (io, drive, Gcr35Track::kBlocksTwoSides);
        Assert::IsTrue (drive.IsMotorOn(), L"the latched command starts the motor once a disk is in");

        Command (drive, kCmdEject);
        drive.Advance (kSecondNs);

        Assert::IsFalse (drive.IsMotorOn());
        Assert::IsTrue (log.ops == std::vector<Floppy35Op> { Floppy35Op::Insert, Floppy35Op::MotorOn, Floppy35Op::MotorOff, Floppy35Op::Eject });
    }


    //  A SECOND AFTER THE DRIVE IS DISABLED its motor stops and the motor-on
    //  latch clears, so the controller turns it on again the next time it
    //  enables the drive. A drive enabled again within the second goes on
    //  turning.
    TEST_METHOD (Motor_StopsASecondAfterTheDriveIsDisabled)
    {
        FakeDiskFileIo  io;
        Sony35Drive     drive (0);
        EventLog        log;



        Insert (io, drive, Gcr35Track::kBlocksTwoSides);
        drive.SetFloppy35EventSink (&log);
        drive.SetEnabled (true);

        Command (drive, kCmdMotorOn);
        Assert::IsTrue (drive.IsMotorOn());

        drive.SetEnabled (false);
        drive.Advance (kSecondNs / 2);
        drive.SetEnabled (true);
        drive.Advance (kSecondNs);
        Assert::IsTrue (drive.IsMotorOn(), L"enabled again within the second, the motor turns");

        drive.SetEnabled (false);
        drive.Advance (kSecondNs / 2);
        Assert::IsTrue (drive.IsMotorOn(), L"half a second after the drive is disabled, the motor turns");
        Command (drive, kCmdMotorOff);
        Assert::IsTrue (drive.IsMotorOn(), L"a disabled drive doesn't take the motor-off command");

        drive.Advance (kSecondNs / 2);

        Assert::IsFalse (drive.IsMotorOn(), L"a second after, the motor stops");
        Assert::IsTrue (Sense (drive, kRegMotor), L"the latch reads off");
        Assert::IsTrue (log.ops == std::vector<Floppy35Op> { Floppy35Op::MotorOn, Floppy35Op::MotorOff });
    }


    TEST_METHOD (Step_MovesInAndOut)
    {
        Sony35Drive  drive (0);



        Assert::IsFalse (Sense (drive, kRegTrack0), L"track 0 reads 0");

        Command (drive, kCmdIn);
        Command (drive, kCmdStep);
        Command (drive, kCmdStep);
        Assert::AreEqual (2, drive.GetTrack());
        Assert::IsTrue (Sense (drive, kRegTrack0));

        Command (drive, kCmdOut);
        Command (drive, kCmdStep);
        Command (drive, kCmdStep);
        Command (drive, kCmdStep);
        Assert::AreEqual (0, drive.GetTrack(), L"the head stops at track 0");
    }


    //  The bits read off track 0 are the GCR of the image's first twelve
    //  blocks.
    TEST_METHOD (ReadCell_StreamsTheImageTrack)
    {
        FakeDiskFileIo     io;
        Sony35Drive        drive (0);
        std::vector<Byte>  bits;
        std::vector<Byte>  decoded;
        std::vector<bool>  found;



        Insert (io, drive, Gcr35Track::kBlocksTwoSides, 0xA5);
        Command (drive, kCmdMotorOn);

        bits.resize (Gcr35Track::GetTrackBits (0));

        for (Byte & bit : bits)
        {
            bit = drive.ReadCell (0);
        }

        Gcr35Track::DecodeTrack (0, 0, bits, decoded, found);

        Assert::AreEqual ((size_t) 12, (size_t) std::count (found.begin(), found.end(), true));
        Assert::IsTrue (std::all_of (decoded.begin(), decoded.end(), [] (Byte b) { return b == 0xA5; }));
    }


    //  The events a drive reports, whole.
    struct FullEventLog : public IFloppy35EventSink
    {
        void  OnFloppy35Event (const Floppy35Event & event) override { events.push_back (event); }

        std::vector<Floppy35Event>  events;
    };


    //  A turn of track 0 read cell by cell passes each of its twelve sectors'
    //  address fields and data fields once, each with the sector's number, in
    //  the 2:1 interleave's order.
    TEST_METHOD (ReadCell_ReportsEachSectorsAddressAndDataFields)
    {
        FakeDiskFileIo     io;
        Sony35Drive        drive (0);
        FullEventLog       log;
        std::vector<Byte>  addresses;
        std::vector<Byte>  data;



        Insert (io, drive, Gcr35Track::kBlocksTwoSides);
        Command (drive, kCmdMotorOn);
        drive.SetFloppy35EventSink (&log);

        for (size_t cell = 0; cell < Gcr35Track::GetTrackBits (0); cell++)
        {
            (void) drive.ReadCell (0);
        }

        for (const Floppy35Event & event : log.events)
        {
            if (event.op == Floppy35Op::AddressMark)
            {
                addresses.push_back (event.sector);
            }
            else if (event.op == Floppy35Op::DataRead)
            {
                data.push_back (event.sector);
            }
        }

        std::vector<Byte>  expected;

        for (int sector : Gcr35Track::GetInterleave (12))
        {
            expected.push_back ((Byte) sector);
        }

        Assert::AreEqual ((size_t) 12, addresses.size());
        Assert::IsTrue (data == addresses, L"each address field's sector has its data field next");
        auto  start = std::find (expected.begin(), expected.end(), addresses[0]);

        Assert::IsTrue (start != expected.end());
        std::rotate (expected.begin(), start, expected.end());
        Assert::IsTrue (addresses == expected, L"the sectors in the interleave's order");
    }


    //  THE DISK TURNS WHILE NO CELL IS READ: time that passes with the motor
    //  on moves the head along the track by a cell each 2 microseconds, as
    //  when a UniDisk's IWM is on the bus.
    TEST_METHOD (Advance_TurnsTheDiskWhileNoCellIsRead)
    {
        constexpr size_t  kSkipped = 1000;

        FakeDiskFileIo     io;
        Sony35Drive        drive (0);
        std::vector<Byte>  track (Gcr35Track::GetTrackBits (0));
        std::vector<Byte>  read (64);
        std::vector<Byte>  expected (64);



        Insert (io, drive, Gcr35Track::kBlocksTwoSides, 0x3C);
        Command (drive, kCmdMotorOn);

        //  A whole turn, which leaves the head where it started.
        for (Byte & bit : track)
        {
            bit = drive.ReadCell (0);
        }

        drive.Advance (kSkipped * Sony35Drive::kCellNs);
        drive.Advance (0);

        for (size_t i = 0; i < read.size(); i++)
        {
            read[i]     = drive.ReadCell (0);
            expected[i] = track[(kSkipped + i) % track.size()];
        }

        Assert::IsTrue (read == expected);
    }


    //  A ONE-SIDED DISK TURNS WHILE SIDE 1 IS SELECTED: the cells read 0,
    //  and the disk moves past them, as the //c Plus's firmware selects side
    //  1 to read the drive's status between reads.
    TEST_METHOD (ReadCell_OnAOneSidedDisksSideOne_TurnsTheDisk)
    {
        constexpr size_t  kOnSideOne = 700;

        FakeDiskFileIo     io;
        Sony35Drive        drive (0);
        std::vector<Byte>  track (Gcr35Track::GetTrackBits (0));
        Byte               bit   = 0;



        Insert (io, drive, Gcr35Track::kBlocksOneSide, 0x3C);
        Command (drive, kCmdMotorOn);

        for (Byte & each : track)
        {
            each = drive.ReadCell (0);
        }

        drive.SetSel (true);

        for (size_t i = 0; i < kOnSideOne; i++)
        {
            bit |= drive.ReadCell (0);
        }

        drive.SetSel (false);

        Assert::AreEqual<int> (0, bit, L"side 1's cells read 0");
        Assert::AreEqual (track[kOnSideOne], drive.ReadCell (0), L"and the disk turned past them");
    }


    //  Time the controller spends reading cells doesn't turn the disk again.
    TEST_METHOD (Advance_DoesNotTurnTheDiskForCellsRead)
    {
        constexpr size_t  kCells = 500;

        FakeDiskFileIo     io;
        Sony35Drive        drive (0);
        std::vector<Byte>  track (Gcr35Track::GetTrackBits (0));
        Byte               next = 0;



        Insert (io, drive, Gcr35Track::kBlocksTwoSides, 0x3C);
        Command (drive, kCmdMotorOn);

        //  A whole turn, which leaves the head where it started.
        for (Byte & bit : track)
        {
            bit = drive.ReadCell (0);
        }

        drive.Advance (kCells * Sony35Drive::kCellNs);

        for (size_t i = 0; i < kCells; i++)
        {
            (void) drive.ReadCell (0);
        }

        drive.Advance (0);
        next = drive.ReadCell (0);

        Assert::AreEqual (track[kCells], next);
    }


    //  THE CONTROLLER'S CELLS ARE CONSECUTIVE: the controller starts its cells
    //  when it enables the drive, partway through one of the turning disk's,
    //  and no cell is passed over between two of them.
    TEST_METHOD (Advance_AfterAnEnablePartwayThroughACell_PassesOverNoCell)
    {
        constexpr size_t    kCells  = 500;
        constexpr uint64_t  kSpanNs = 1500;

        FakeDiskFileIo     io;
        Sony35Drive        drive (0);
        std::vector<Byte>  track (Gcr35Track::GetTrackBits (0));
        std::vector<Byte>  read;
        uint64_t           carry = 0;



        Insert (io, drive, Gcr35Track::kBlocksTwoSides, 0x3C);
        Command (drive, kCmdMotorOn);

        //  A whole turn, which leaves the head where it started.
        for (Byte & bit : track)
        {
            bit = drive.ReadCell (0);
        }

        drive.SetEnabled (false);
        drive.Advance (kSpanNs);
        drive.SetEnabled (true);

        while (read.size() < kCells)
        {
            drive.Advance (kSpanNs);
            carry += kSpanNs;

            if (carry >= Sony35Drive::kCellNs)
            {
                carry -= Sony35Drive::kCellNs;
                read.push_back (drive.ReadCell (0));
            }
        }

        track.resize (kCells);
        Assert::IsTrue (read == track);
    }


    static void InsertWoz (FakeDiskFileIo & io, Sony35Drive & drive, const std::vector<Byte> & woz)
    {
        std::wstring  error;



        io.files[kPath]  = woz;
        io.stamps[kPath] = FileStamp { woz.size(), 1 };

        Assert::AreEqual (S_OK, drive.Insert (io, kPath, {}, error));
    }


    static void ReadRevolution (Sony35Drive & drive, std::vector<Byte> & outBits)
    {
        outBits.resize (Gcr35Track::GetTrackBits (0));

        for (Byte & bit : outBits)
        {
            bit = drive.ReadCell (0);
        }
    }


    //  A 3.5-INCH WOZ IMAGE'S TRACKS are its bit streams, TMAP entry track *
    //  2 + side.
    TEST_METHOD (WozImage_ReadsItsTracks)
    {
        FakeDiskFileIo     io;
        Sony35Drive        drive (0);
        std::vector<Byte>  bits;
        std::vector<Byte>  decoded;
        std::vector<bool>  found;



        InsertWoz (io, drive, Woz35Builder::Build (std::vector<Byte> (Gcr35Track::kBlocksTwoSides * Gcr35Track::kDataBytes, 0x6B)));
        Assert::IsTrue (drive.IsWoz());

        Command (drive, kCmdMotorOn);
        drive.SetSel (true);
        ReadRevolution (drive, bits);

        Gcr35Track::DecodeTrack (0, 1, bits, decoded, found);

        Assert::AreEqual ((size_t) 12, (size_t) std::count (found.begin(), found.end(), true));
        Assert::IsTrue (std::all_of (decoded.begin(), decoded.end(), [] (Byte b) { return b == 0x6B; }));
    }


    //  A track written to a WOZ image is in the WOZ file once the motor
    //  stops, and the file is a 3.5-inch WOZ.
    TEST_METHOD (WozImage_WriteGoesBackToTheFile)
    {
        FakeDiskFileIo          io;
        Sony35Drive             drive (0);
        std::vector<Byte>       data (12 * Gcr35Track::kDataBytes, 0x2E);
        std::vector<Byte>       bits;
        std::vector<Byte>       decoded;
        std::vector<bool>       found;
        WozLoader::Description  about;
        DiskImage               reloaded;
        int                     slot = 0;



        InsertWoz (io, drive, Woz35Builder::Build (std::vector<Byte> (Gcr35Track::kBlocksTwoSides * Gcr35Track::kDataBytes, 0x00)));
        Command (drive, kCmdMotorOn);

        Gcr35Track::BuildTrack (0, 0, Gcr35Track::kFormatTwoSides, data, bits);

        for (Byte bit : bits)
        {
            drive.WriteCell (bit, 0);
        }

        Command (drive, kCmdMotorOff);

        WozLoader::Describe (io.files[kPath], about);
        Assert::AreEqual (WozLoader::kDiskType35, about.diskType);

        reloaded.LoadFromBytes (DiskFormat::Woz, io.files[kPath], "");
        slot = reloaded.GetMappedSlot (0);
        Assert::IsTrue (slot >= 0);

        bits.assign (reloaded.GetTrackBitCount (slot), 0);

        for (size_t i = 0; i < bits.size(); i++)
        {
            bits[i] = reloaded.ReadBit (slot, i);
        }

        Gcr35Track::DecodeTrack (0, 0, bits, decoded, found);
        Assert::AreEqual ((size_t) 12, (size_t) std::count (found.begin(), found.end(), true));
        Assert::AreEqual ((Byte) 0x2E, decoded[0]);
    }


    TEST_METHOD (WozImage_RejectsA525Disk)
    {
        FakeDiskFileIo     io;
        Sony35Drive        drive (0);
        std::vector<Byte>  woz = Woz35Builder::Build (std::vector<Byte> (Gcr35Track::kBlocksTwoSides * Gcr35Track::kDataBytes, 0), {}, WozLoader::kDiskType525);
        std::wstring       error;



        io.files[kPath]  = woz;
        io.stamps[kPath] = FileStamp { woz.size(), 1 };

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_BAD_FORMAT), drive.Insert (io, kPath, {}, error));
        Assert::IsFalse (drive.HasDisk());
    }


    //  A 400K disk has side 0 only: its tracks are marked one-sided, and the
    //  other head reads only zeros.
    TEST_METHOD (OneSidedDisk_HasSideZeroOnly)
    {
        FakeDiskFileIo     io;
        Sony35Drive        drive (0);
        std::vector<Byte>  bits (Gcr35Track::GetTrackBits (0));
        std::vector<Byte>  decoded;
        std::vector<bool>  found;



        Insert (io, drive, Gcr35Track::kBlocksOneSide, 0x77);
        Command (drive, kCmdMotorOn);

        for (Byte & bit : bits)
        {
            bit = drive.ReadCell (0);
        }

        Gcr35Track::DecodeTrack (0, 0, bits, decoded, found);
        Assert::AreEqual ((size_t) 12, (size_t) std::count (found.begin(), found.end(), true));

        drive.SetSel (true);

        for (Byte & bit : bits)
        {
            bit = drive.ReadCell (0);
        }

        Assert::IsTrue (std::all_of (bits.begin(), bits.end(), [] (Byte b) { return b == 0; }));
    }


    //  A track written through WriteCell is in the image once the motor turns
    //  off.
    TEST_METHOD (WriteCell_ReachesImageOnMotorOff)
    {
        FakeDiskFileIo     io;
        Sony35Drive        drive (0);
        std::vector<Byte>  data (12 * Gcr35Track::kDataBytes, 0x3C);
        std::vector<Byte>  bits;



        Insert (io, drive, Gcr35Track::kBlocksTwoSides);
        Command (drive, kCmdMotorOn);

        Gcr35Track::BuildTrack (0, 0, Gcr35Track::kFormatTwoSides, data, bits);

        for (Byte bit : bits)
        {
            drive.WriteCell (bit, 0);
        }

        Assert::AreEqual ((Byte) 0, io.files[kPath][0], L"the write is cached until the motor stops");

        Command (drive, kCmdMotorOff);

        Assert::AreEqual ((Byte) 0x3C, io.files[kPath][0]);
        Assert::AreEqual ((Byte) 0x3C, io.files[kPath][12 * Gcr35Track::kDataBytes - 1]);
        Assert::AreEqual ((Byte) 0,    io.files[kPath][12 * Gcr35Track::kDataBytes], L"side 1 is untouched");
    }

    //  A WRITE AND A READ HAVE THE SECTOR'S BYTES AT THE TIME: each sector
    //  written has an event with what was written, a second write of the track
    //  has the new bytes, and a read has what is on the disk then.
    TEST_METHOD (SectorEventsHaveTheirBytes)
    {
        struct SectorLog : public IFloppy35EventSink
        {
            void  OnFloppy35Event (const Floppy35Event & event) override
            {
                if (event.op == Floppy35Op::DataRead || event.op == Floppy35Op::DataWrite)
                {
                    sectors.push_back ({ event.op, event.sector, std::vector<Byte> (event.data.begin(), event.data.end()) });
                }
            }

            std::vector<std::tuple<Floppy35Op, Byte, std::vector<Byte>>>  sectors;
        };

        constexpr size_t   kSectors = 12;
        FakeDiskFileIo     io;
        Sony35Drive        drive (0);
        SectorLog          log;
        std::vector<Byte>  bits;
        size_t             i     = 0;



        Insert (io, drive, Gcr35Track::kBlocksTwoSides);
        Command (drive, kCmdMotorOn);
        drive.SetFloppy35EventSink (&log);

        for (Byte value : { (Byte) 0x3C, (Byte) 0x5A })
        {
            Gcr35Track::BuildTrack (0, 0, Gcr35Track::kFormatTwoSides, std::vector<Byte> (kSectors * Gcr35Track::kDataBytes, value), bits);

            for (Byte bit : bits)
            {
                drive.WriteCell (bit, 0);
            }
        }

        for (i = 0; i < bits.size(); i++)
        {
            (void) drive.ReadCell (0);
        }

        Assert::IsTrue (log.sectors.size() >= 3 * kSectors, std::format (L"{} sector events", log.sectors.size()).c_str());

        for (i = 0; i < log.sectors.size(); i++)
        {
            const auto  & [op, sector, bytes] = log.sectors[i];

            Assert::IsTrue (op == ((i < 2 * kSectors) ? Floppy35Op::DataWrite : Floppy35Op::DataRead), std::format (L"event {}", i).c_str());
            Assert::IsTrue (sector < kSectors, std::format (L"event {}: sector {}", i, sector).c_str());
            Assert::IsTrue (bytes == std::vector<Byte> (Gcr35Track::kDataBytes, (i < kSectors) ? (Byte) 0x3C : (Byte) 0x5A), std::format (L"event {}'s bytes", i).c_str());
        }
    }


    //  A state saved at each stage of a drive's work loads into a drive with
    //  the same disk, or into an empty one after an eject: the motor starting,
    //  the head stepping, a read stopped at any of the first cells, a write,
    //  the motor stopping, and an eject.
    TEST_METHOD (StateSavedAtEachStageLoads)
    {
        constexpr int       kCells  = 1200;
        constexpr int       kStride = 37;
        FakeDiskFileIo      io;
        EventLog            log;
        Sony35Drive         drive (0);
        uint64_t            now   = 0;



        Insert (io, drive, Gcr35Track::kBlocksOneSide, 0x5A);
        drive.SetFloppy35EventSink (&log);
        CheckAReload (drive, L"a disk in, the motor off");

        Command (drive, kCmdMotorOn);
        CheckAReload (drive, L"the motor starting");
        drive.Advance (kSecondNs);

        Command (drive, kCmdStep);
        CheckAReload (drive, L"the head stepping");
        drive.Advance (kSecondNs);

        for (bool isSideOne : { false, true })
        {
            drive.SetSel (isSideOne);

            for (int i = 0; i < kCells; i++)
            {
                (void) drive.ReadCell (now += Sony35Drive::kCellNs);

                if (i % kStride == 0)
                {
                    CheckAReload (drive, std::format (L"cell {} read, side {}", i, isSideOne ? 1 : 0));
                }
            }
        }

        drive.SetSel (false);

        for (int i = 0; i < kCells; i++)
        {
            drive.WriteCell ((Byte) (i & 1), now += Sony35Drive::kCellNs);
        }

        CheckAReload (drive, L"a track written");

        Command (drive, kCmdMotorOff);
        CheckAReload (drive, L"the motor off");

        Command (drive, kCmdEject);
        CheckAReload (drive, L"the eject under way");
        drive.Advance (kSecondNs);
        Assert::IsFalse (drive.HasDisk());
        CheckAReload (drive, L"after the eject of a one-sided disk");
    }


    //  A written track always has cells, and the head's place is found by
    //  dividing by how many. The state here is in the format without a
    //  section, for an empty drive.
    TEST_METHOD (StateWithAnEmptyTrackFails)
    {
        constexpr int  kFlags = 9;
        constexpr int  kTimes = 5;
        Sony35Drive    drive (0);
        StateWriter    writer;



        for (int i = 0; i < kFlags; i++)
        {
            writer.WriteBool (false);
        }

        writer.WriteUInt32 (0);
        writer.WriteUInt32 (1);

        for (int i = 0; i < kTimes; i++)
        {
            writer.WriteUInt64 (0);
        }

        // One written track, the first, with no cells.
        writer.WriteUInt32 (1);
        writer.WriteUInt32 (0);
        writer.WriteUInt32 (0);
        writer.WriteBool   (false);
        BlockDeviceMedia::SaveEmptyState (writer);

        StateReader  reader (writer.GetBytes());

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), drive.LoadState (reader));
    }


    static void CheckAReload (Sony35Drive & drive, const std::wstring & label)
    {
        FakeDiskFileIo  io;
        Sony35Drive     target (0);
        StateWriter     saved;
        StateWriter     again;



        if (drive.HasDisk())
        {
            Insert (io, target, Gcr35Track::kBlocksOneSide, 0x5A);
        }

        Assert::AreEqual (S_OK, drive.SaveState (saved), label.c_str());

        StateReader  reader (saved.GetBytes());

        Assert::AreEqual (S_OK, target.LoadState (reader), label.c_str());
        Assert::AreEqual (S_OK, target.SaveState (again),  label.c_str());
        Assert::IsTrue   (saved.GetBytes() == again.GetBytes(), label.c_str());
    }
};
