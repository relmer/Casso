#include "Pch.h"

#include "Core/MemoryBus.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/SiderCard.h"
#include "Devices/BlockDevice/XebecS1410.h"
#include "../EmuTests/FakeDiskFileIo.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  XebecS1410Tests
//
//  The Sider's controller over an in-memory image: each command with its
//  data, the status and message bytes, the sense data after an error, and
//  the events of reads, writes and formats.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (XebecS1410Tests)
{
public:

    static constexpr int       kSlot      = 7;
    static constexpr uint16_t  kCylinders = 4;
    static constexpr Byte      kHeads     = 2;
    static constexpr uint32_t  kSectors   = kCylinders * kHeads * XebecS1410::kSectorsPerTrack;
    static constexpr size_t    kSector    = XebecS1410::kSectorBytes;


    class Sink : public IBlockDeviceEventSink
    {
    public:
        void OnBlockDeviceEvent (const BlockDeviceEvent & event) override { events.push_back (event); }

        std::vector<BlockDeviceEvent>  events;
    };


    //  An image whose every byte is its sector number's low byte.
    static void Attach (FakeDiskFileIo & io, XebecS1410 & drive, uint32_t sectors = kSectors)
    {
        std::vector<Byte>  image ((size_t) sectors * kSector);
        std::wstring       error;



        for (size_t i = 0; i < image.size(); i++)
        {
            image[i] = (Byte) (i / kSector);
        }

        io.files["s.img"]  = image;
        io.stamps["s.img"] = FileStamp { image.size(), 1 };

        Assert::AreEqual (S_OK, drive.GetMedia().Attach (io, "s.img", sectors / 2, {}, error));
    }


    static void SendCommand (XebecS1410 & drive, Byte code, uint32_t sector = 0, Byte count = 1, Byte lun = 0)
    {
        Byte  bytes[] = { code, (Byte) ((lun << 5) | ((sector >> 16) & 0x1F)), (Byte) (sector >> 8), (Byte) sector, count, 0 };



        drive.Select (XebecS1410::kIdBit);
        Assert::IsTrue (drive.GetPhase() == SasiPhase::Command, L"selection starts the command phase");

        for (Byte value : bytes)
        {
            Assert::IsTrue (drive.IsRequesting(), L"REQ for each command byte");
            drive.WriteByte (value);
        }
    }


    static std::vector<Byte> ReadData (XebecS1410 & drive)
    {
        std::vector<Byte>  data;



        while (drive.GetPhase() == SasiPhase::DataIn)
        {
            data.push_back (drive.ReadByte());
        }

        return data;
    }


    static void WriteData (XebecS1410 & drive, const std::vector<Byte> & data)
    {
        for (Byte value : data)
        {
            Assert::IsTrue (drive.GetPhase() == SasiPhase::DataOut, L"the data out phase lasts for the command's bytes");
            drive.WriteByte (value);
        }
    }


    //  The status byte, then the message byte of 0, then idle.
    static Byte Finish (XebecS1410 & drive)
    {
        Byte  status = 0;



        Assert::IsTrue (drive.GetPhase() == SasiPhase::Status, L"the status phase");
        status = drive.ReadByte();
        Assert::IsTrue (drive.GetPhase() == SasiPhase::Message, L"the message phase");
        Assert::AreEqual ((Byte) 0, drive.ReadByte());
        Assert::IsTrue (drive.GetPhase() == SasiPhase::Idle);

        return status;
    }


    static std::vector<Byte> RequestSense (XebecS1410 & drive)
    {
        std::vector<Byte>  sense;



        SendCommand (drive, XebecS1410::kCmdRequestSense, 0, 0);
        sense = ReadData (drive);
        Assert::AreEqual ((Byte) 0, Finish (drive));

        return sense;
    }


    TEST_METHOD (TestDriveReady_Succeeds)
    {
        FakeDiskFileIo  io;
        XebecS1410      drive (kSlot, kCylinders, kHeads);



        Attach (io, drive);
        SendCommand (drive, XebecS1410::kCmdTestDriveReady);
        Assert::AreEqual ((Byte) 0, Finish (drive));
    }


    TEST_METHOD (Selection_NeedsTheIdBit)
    {
        XebecS1410  drive (kSlot, kCylinders, kHeads);



        drive.Select (0x02);
        Assert::IsTrue (drive.GetPhase() == SasiPhase::Idle);
        Assert::IsFalse (drive.IsRequesting());
    }


    //  A READ of the 21-bit sector and the count moves the sectors' bytes.
    TEST_METHOD (Read_MovesTheSectors)
    {
        FakeDiskFileIo     io;
        XebecS1410         drive (kSlot, kCylinders, kHeads);
        std::vector<Byte>  data;



        Attach (io, drive);
        SendCommand (drive, XebecS1410::kCmdRead, 5, 3);
        data = ReadData (drive);

        Assert::AreEqual (3 * kSector, data.size());
        Assert::AreEqual ((Byte) 5, data[0]);
        Assert::AreEqual ((Byte) 6, data[kSector]);
        Assert::AreEqual ((Byte) 7, data[2 * kSector + kSector - 1]);
        Assert::AreEqual ((Byte) 0, Finish (drive));
    }


    //  A COUNT OF 0 is 256 sectors.
    TEST_METHOD (Read_CountZero_Is256Sectors)
    {
        FakeDiskFileIo     io;
        XebecS1410         drive (kSlot, kCylinders, kHeads);
        std::vector<Byte>  data;



        Attach (io, drive);
        SendCommand (drive, XebecS1410::kCmdRead, 0, 0);
        data = ReadData (drive);

        Assert::AreEqual (256 * kSector, data.size());
        Assert::AreEqual ((Byte) 255, data.back());
        Assert::AreEqual ((Byte) 0, Finish (drive));
    }


    //  THE SECTOR NUMBER'S HIGH BITS are in command byte 1, under the unit.
    TEST_METHOD (Read_SectorUses21Bits)
    {
        FakeDiskFileIo     io;
        XebecS1410         drive (kSlot, 0x400, 0x20);
        std::vector<Byte>  data;
        uint32_t           sector = 0x10203;



        Attach (io, drive, sector + 1);
        SendCommand (drive, XebecS1410::kCmdRead, sector, 1);
        data = ReadData (drive);

        Assert::AreEqual ((Byte) 0x03, data[0]);
        Assert::AreEqual ((Byte) 0, Finish (drive));
    }


    TEST_METHOD (Write_ChangesTheSectors)
    {
        FakeDiskFileIo     io;
        XebecS1410         drive (kSlot, kCylinders, kHeads);
        std::vector<Byte>  data (2 * kSector, 0xA5);



        Attach (io, drive);
        SendCommand (drive, XebecS1410::kCmdWrite, 9, 2);
        WriteData (drive, data);
        Assert::AreEqual ((Byte) 0, Finish (drive));

        Assert::AreEqual ((Byte) 0x08, io.files["s.img"][9 * kSector - 1], L"the sector before is the same");
        Assert::AreEqual ((Byte) 0xA5, io.files["s.img"][9 * kSector]);
        Assert::AreEqual ((Byte) 0xA5, io.files["s.img"][11 * kSector - 1]);
        Assert::AreEqual ((Byte) 0x0B, io.files["s.img"][11 * kSector], L"the sector after is the same");
    }


    //  PAST THE END: the error bit, and request sense returns the illegal
    //  address code with the address valid and the sector.
    TEST_METHOD (Read_PastTheEnd_Fails)
    {
        FakeDiskFileIo     io;
        XebecS1410         drive (kSlot, kCylinders, kHeads);
        std::vector<Byte>  sense;



        Attach (io, drive);
        SendCommand (drive, XebecS1410::kCmdRead, kSectors - 1, 2);
        Assert::AreEqual (XebecS1410::kStatusError, Finish (drive));

        sense = RequestSense (drive);
        Assert::AreEqual (XebecS1410::kSenseBytes, sense.size());
        Assert::AreEqual ((Byte) (XebecS1410::kSenseIllegalAddress | XebecS1410::kSenseAddressValid), sense[0]);
        Assert::AreEqual ((Byte) 0, sense[1]);
        Assert::AreEqual ((Byte) ((kSectors - 1) >> 8), sense[2]);
        Assert::AreEqual ((Byte) (kSectors - 1), sense[3]);

        sense = RequestSense (drive);
        Assert::AreEqual ((Byte) 0, sense[0], L"request sense clears the error");
    }


    //  THE 10 MB MODEL is 612 cylinders of 2 heads, so its last sector is
    //  readable and the one after it is past the end.
    TEST_METHOD (TenMegabyteModel_LastSectorIsTheImageEnd)
    {
        constexpr uint32_t  kTenMbSectors = BlockDeviceMedia::kSider10MbBlocks * 2;
        FakeDiskFileIo      io;
        MemoryBus           bus;
        SiderCard           card (kSlot, bus);
        XebecS1410        & drive = card.GetDrive();
        std::vector<Byte>   data;



        card.SetDriveModel (kpszSider10Device);
        Assert::AreEqual ((uint16_t) 612, drive.GetCylinders());
        Assert::AreEqual ((Byte) 2, drive.GetHeads());
        Assert::AreEqual (kTenMbSectors, drive.GetSectorCount());

        Attach (io, drive, kTenMbSectors);
        SendCommand (drive, XebecS1410::kCmdRead, kTenMbSectors - 1, 1);
        data = ReadData (drive);
        Assert::AreEqual (kSector, data.size());
        Assert::AreEqual ((Byte) (kTenMbSectors - 1), data[0]);
        Assert::AreEqual ((Byte) 0, Finish (drive));

        SendCommand (drive, XebecS1410::kCmdRead, kTenMbSectors, 1);
        Assert::AreEqual (XebecS1410::kStatusError, Finish (drive));
    }


    TEST_METHOD (NoImage_IsNotReady)
    {
        XebecS1410         drive (kSlot, kCylinders, kHeads);
        std::vector<Byte>  sense;



        SendCommand (drive, XebecS1410::kCmdTestDriveReady);
        Assert::AreEqual (XebecS1410::kStatusError, Finish (drive));
        sense = RequestSense (drive);
        Assert::AreEqual (XebecS1410::kSenseNotReady, sense[0]);

        SendCommand (drive, XebecS1410::kCmdRead, 0, 1);
        Assert::AreEqual (XebecS1410::kStatusError, Finish (drive), L"a read completes with no data");
    }


    TEST_METHOD (OtherUnit_IsNotReady)
    {
        FakeDiskFileIo  io;
        XebecS1410      drive (kSlot, kCylinders, kHeads);



        Attach (io, drive);
        SendCommand (drive, XebecS1410::kCmdTestDriveReady, 0, 0, 1);
        Assert::AreEqual (XebecS1410::kStatusError, Finish (drive));
    }


    TEST_METHOD (UnknownCommand_IsInvalid)
    {
        FakeDiskFileIo  io;
        XebecS1410      drive (kSlot, kCylinders, kHeads);



        Attach (io, drive);
        SendCommand (drive, 0x1F);
        Assert::AreEqual (XebecS1410::kStatusError, Finish (drive));
        Assert::AreEqual (XebecS1410::kSenseInvalidCommand, RequestSense (drive)[0]);
    }


    //  INITIALIZE DRIVE CHARACTERISTICS takes 8 bytes and sets the size.
    TEST_METHOD (InitializeDrive_ChangesTheSize)
    {
        FakeDiskFileIo  io;
        XebecS1410      drive (kSlot, kCylinders, kHeads);



        Attach (io, drive);
        SendCommand (drive, XebecS1410::kCmdInitializeDrive, 0, 0);
        WriteData (drive, { 0x00, 0x02, 0x01, 0x00, 0x02, 0x00, 0x02, 0x0B });
        Assert::AreEqual ((Byte) 0, Finish (drive));

        Assert::AreEqual ((uint16_t) 2, drive.GetCylinders());
        Assert::AreEqual ((Byte) 1, drive.GetHeads());
        Assert::AreEqual (64u, drive.GetSectorCount());

        SendCommand (drive, XebecS1410::kCmdRead, 64, 1);
        Assert::AreEqual (XebecS1410::kStatusError, Finish (drive), L"past the new size");

        SendCommand (drive, XebecS1410::kCmdReadEccBurst, 0, 0);
        Assert::AreEqual ((size_t) 1, ReadData (drive).size());
        Finish (drive);
    }


    TEST_METHOD (FormatDrive_FillsFromTheSector)
    {
        FakeDiskFileIo  io;
        XebecS1410      drive (kSlot, kCylinders, kHeads);
        Sink            sink;



        Attach (io, drive);
        drive.SetBlockDeviceEventSink (&sink);
        SendCommand (drive, XebecS1410::kCmdFormatDrive, 100, 16);
        Assert::AreEqual ((Byte) 0, Finish (drive));

        Assert::AreEqual ((Byte) 99, io.files["s.img"][100 * kSector - 1]);
        Assert::AreEqual (XebecS1410::kFormatFill, io.files["s.img"][100 * kSector]);
        Assert::AreEqual (XebecS1410::kFormatFill, io.files["s.img"].back());

        Assert::AreEqual ((size_t) 1, sink.events.size());
        Assert::IsTrue (sink.events[0].op == BlockDeviceOp::Format);
    }


    TEST_METHOD (FormatTrack_FillsTheTrack)
    {
        FakeDiskFileIo  io;
        XebecS1410      drive (kSlot, kCylinders, kHeads);



        Attach (io, drive);
        SendCommand (drive, XebecS1410::kCmdFormatTrack, 40, 16);
        Assert::AreEqual ((Byte) 0, Finish (drive));

        Assert::AreEqual ((Byte) 31, io.files["s.img"][32 * kSector - 1]);
        Assert::AreEqual (XebecS1410::kFormatFill, io.files["s.img"][32 * kSector]);
        Assert::AreEqual (XebecS1410::kFormatFill, io.files["s.img"][64 * kSector - 1]);
        Assert::AreEqual ((Byte) 64, io.files["s.img"][64 * kSector]);
    }


    //  READ LONG AND WRITE LONG move the sector and 4 ECC bytes.
    TEST_METHOD (ReadLongAndWriteLong_MoveEccBytes)
    {
        FakeDiskFileIo     io;
        XebecS1410         drive (kSlot, kCylinders, kHeads);
        std::vector<Byte>  data;



        Attach (io, drive);
        SendCommand (drive, XebecS1410::kCmdReadLong, 3, 1);
        data = ReadData (drive);
        Assert::AreEqual (kSector + XebecS1410::kEccBytes, data.size());
        Assert::AreEqual ((Byte) 3, data[0]);
        Assert::AreEqual ((Byte) 0, data.back());
        Finish (drive);

        SendCommand (drive, XebecS1410::kCmdWriteLong, 3, 1);
        WriteData (drive, std::vector<Byte> (kSector + XebecS1410::kEccBytes, 0x5A));
        Assert::AreEqual ((Byte) 0, Finish (drive));
        Assert::AreEqual ((Byte) 0x5A, io.files["s.img"][4 * kSector - 1]);
        Assert::AreEqual ((Byte) 4, io.files["s.img"][4 * kSector]);
    }


    TEST_METHOD (SectorBuffer_WriteThenRead)
    {
        XebecS1410         drive (kSlot, kCylinders, kHeads);
        std::vector<Byte>  data (kSector);



        for (size_t i = 0; i < kSector; i++)
        {
            data[i] = (Byte) (i ^ 0x33);
        }

        SendCommand (drive, XebecS1410::kCmdWriteBuffer, 0, 0);
        WriteData (drive, data);
        Assert::AreEqual ((Byte) 0, Finish (drive));

        SendCommand (drive, XebecS1410::kCmdReadBuffer, 0, 0);
        Assert::IsTrue (data == ReadData (drive));
        Assert::AreEqual ((Byte) 0, Finish (drive));
    }


    TEST_METHOD (Diagnostics_Succeed)
    {
        XebecS1410  drive (kSlot, kCylinders, kHeads);



        for (Byte code : { XebecS1410::kCmdRamDiagnostic, XebecS1410::kCmdDriveDiagnostic, XebecS1410::kCmdControllerDiagnose })
        {
            SendCommand (drive, code, 0, 0);
            Assert::AreEqual ((Byte) 0, Finish (drive));
        }
    }


    //  RESET returns the controller to idle from each phase.
    TEST_METHOD (Reset_FromEachPhase_IsIdle)
    {
        FakeDiskFileIo  io;
        XebecS1410      drive (kSlot, kCylinders, kHeads);



        Attach (io, drive);

        drive.Select (XebecS1410::kIdBit);
        drive.ResetController();
        Assert::IsTrue (drive.GetPhase() == SasiPhase::Idle, L"from command");

        SendCommand (drive, XebecS1410::kCmdRead, 0, 1);
        drive.ReadByte();
        drive.ResetController();
        Assert::IsTrue (drive.GetPhase() == SasiPhase::Idle, L"from data in");

        SendCommand (drive, XebecS1410::kCmdWrite, 0, 1);
        drive.WriteByte (0xEE);
        drive.ResetController();
        Assert::IsTrue (drive.GetPhase() == SasiPhase::Idle, L"from data out");
        Assert::AreEqual ((Byte) 0, io.files["s.img"][0], L"the partial write is dropped");

        SendCommand (drive, XebecS1410::kCmdTestDriveReady);
        drive.ResetController();
        Assert::IsTrue (drive.GetPhase() == SasiPhase::Idle, L"from status");

        SendCommand (drive, XebecS1410::kCmdTestDriveReady);
        drive.ReadByte();
        drive.ResetController();
        Assert::IsTrue (drive.GetPhase() == SasiPhase::Idle, L"from message");
    }


    //  ONE EVENT per completed read and write, with the kind, the slot, the
    //  first block and the blocks.
    TEST_METHOD (Events_ReadAndWrite)
    {
        FakeDiskFileIo  io;
        XebecS1410      drive (kSlot, kCylinders, kHeads);
        Sink            sink;



        Attach (io, drive);
        drive.SetBlockDeviceEventSink (&sink);

        SendCommand (drive, XebecS1410::kCmdRead, 5, 4);
        ReadData (drive);
        Finish (drive);

        SendCommand (drive, XebecS1410::kCmdWrite, 8, 2);
        WriteData (drive, std::vector<Byte> (2 * kSector, 0));
        Finish (drive);

        Assert::AreEqual ((size_t) 2, sink.events.size());
        Assert::IsTrue   (sink.events[0].kind == BlockDeviceKind::Sider);
        Assert::IsTrue   (sink.events[0].op == BlockDeviceOp::Read);
        Assert::AreEqual ((Byte) kSlot, sink.events[0].slot);
        Assert::AreEqual (2u, sink.events[0].firstBlock);
        Assert::AreEqual (3u, sink.events[0].blockCount);
        Assert::IsTrue   (sink.events[1].op == BlockDeviceOp::Write);
        Assert::AreEqual (4u, sink.events[1].firstBlock);
        Assert::AreEqual (1u, sink.events[1].blockCount);
        Assert::AreEqual ((Byte) 0, sink.events[1].result);
    }


    //  A READ SETS THE ACTIVITY CYCLE for the desk's lamp, with no sink.
    TEST_METHOD (Read_SetsTheActivityCycle)
    {
        FakeDiskFileIo  io;
        XebecS1410      drive (kSlot, kCylinders, kHeads);
        uint64_t        clock = 1234;



        Attach (io, drive);
        drive.SetClock (&clock);
        Assert::AreEqual ((uint64_t) 0, drive.GetLastActivityCycle(), L"none before the first");

        SendCommand (drive, XebecS1410::kCmdRead, 5, 1);
        ReadData (drive);
        Finish (drive);

        Assert::AreEqual ((uint64_t) 1234, drive.GetLastActivityCycle());
    }

    //  WITH REAL TIMING, REQ WAITS FOR THE DRIVE after a read's command, and
    //  without it the data is there at once.
    TEST_METHOD (RealTiming_HoldsOffReqUntilTheDriveIsReady)
    {
        FakeDiskFileIo  io;
        XebecS1410      drive (kSlot, kCylinders, kHeads);
        uint64_t        clock = 0;



        Attach (io, drive);
        drive.SetClock (&clock);

        SendCommand (drive, XebecS1410::kCmdRead, 0, 1);
        Assert::IsTrue (drive.IsRequesting(), L"no wait with real timing off");
        ReadData (drive);
        Finish (drive);

        drive.SetRealTiming (true, 1'000'000);
        SendCommand (drive, XebecS1410::kCmdRead, kHeads * XebecS1410::kSectorsPerTrack, 1);
        Assert::IsTrue  (drive.GetPhase() == SasiPhase::DataIn);
        Assert::IsFalse (drive.IsRequesting(), L"the seek to cylinder 1 is under way");

        clock = 1'000'000;
        Assert::IsTrue  (drive.IsRequesting(), L"the drive is ready a second later");
        ReadData (drive);
        Finish (drive);
    }
};
