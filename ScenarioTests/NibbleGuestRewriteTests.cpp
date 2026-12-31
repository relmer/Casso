#include "Pch.h"

#include "EhmTestHelper.h"
#include "FixtureProvider.h"
#include "GuestSession.h"
#include "MachineIdle.h"
#include "TestMachine.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/Inspector/FieldLocator.h"
#include "Devices/Disk/Inspector/LatchFramer.h"
#include "Devices/Disk/Inspector/TrackCopy.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Machines/Apple2/Common/DiskImageConverter.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Machines/Apple2/Common/ThirteenSectorCodec.h"
#include "Machines/Apple2/Common/TrackstarImageCodec.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  NibbleGuestRewriteTests
//
//  DOS rewrites the same sectors of a .nib disk on every mount: SAVE, save the
//  disk to its file, mount the file again. DOS writes sync wider than the
//  8 cells of a .nib byte, so each write starts and ends off the byte
//  boundaries of the track. Every sector must be in the file after each cycle.
//  DOS must also read back what it wrote before the disk is mounted again. A
//  Trackstar .app disk has the same one byte for each sync nibble.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (NibbleGuestRewriteTests)
{
public:

    static constexpr int           kSlot  = 6;
    static constexpr int           kDrive = 0;

    //  An image format whose file has one byte for each nibble.
    struct ImageKind
    {
        const char *  path;
        DiskFormat    format;
        HRESULT    (* load) (const std::vector<Byte> & raw, DiskImage & out);
    };

    static constexpr ImageKind  kNib = { "C:/disks/rewrite.nib", DiskFormat::Nib, NibbleImageCodec::Load };
    static constexpr ImageKind  kApp = { "C:/disks/rewrite.app", DiskFormat::App, TrackstarImageCodec::Load };

    //  The sectors of one track that DOS can read. A sector whose address
    //  field, data field, checksum or epilogue is bad is not in the count. DOS
    //  returns I/O ERROR for a bad epilogue.
    static size_t CountGoodSectors (const DiskImage & image, int track)
    {
        FramedTrack           framed;
        vector<LocatedField>  fields;
        std::set<int>         sectors;



        LatchFramer::Frame   (*TrackCopy::MakeFromImage (image, track), framed);
        FieldLocator::Locate (framed, FieldMarks::MakeStandard(), fields);

        for (const LocatedField & address : fields)
        {
            if (address.role != FieldRole::Address || !address.isAddressChecksumGood || !address.isEpilogueStandard || address.pairedField < 0)
            {
                continue;
            }

            if (fields[address.pairedField].data.isChecksumGood && fields[address.pairedField].isEpilogueStandard)
            {
                sectors.insert (address.sector);
            }
        }

        return sectors.size();
    }



    static void BootToPrompt (TestMachine & machine, const ImageKind & kind, const std::vector<Byte> & file)
    {
        std::vector<std::string>  rows;



        machine.PowerCycle();
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kSlot, kDrive, kind.path, kind.format, file));

        GuestSession::StartFromPowerOn (machine);
        MachineIdle::RunUntilIdle (machine, GuestSession::kBootCycles);

        Assert::IsTrue (GuestSession::TryPageToPrompt (machine, rows), L"the disk boots DOS to its prompt");
    }



    //  Runs the cycles and checks the tracks the guest wrote after each one.
    static void SaveOnEveryMount (TestMachine & machine, std::vector<Byte> & file, size_t sectorsPerTrack, int cycles)
    {
        std::set<int>      written;
        std::vector<Byte>  saved;
        int                cycle = 0;
        int                track = 0;



        machine.GetDiskStore().SetFlushSink ([&saved] (const std::string &, const std::vector<Byte> & bytes) -> HRESULT
        {
            saved = bytes;
            return S_OK;
        });

        BootToPrompt (machine, kNib, file);
        GuestSession::TypeAndCollect (machine, "NEW");

        for (cycle = 0; cycle < cycles; cycle++)
        {
            DiskImage  image;

            saved.clear();

            GuestSession::TypeAndCollect (machine, std::format ("10 PRINT {}", 10 + cycle));
            TypeWithoutError (machine, "SAVE CASSO");

            AssertSucceeded (machine.GetDiskStore().GetFlusher().Flush (kSlot, kDrive));
            Assert::AreEqual (NibbleImageCodec::kNibImageSize, saved.size(), L"the guest wrote to the disk, and it was saved");
            AssertSucceeded  (NibbleImageCodec::Load (saved, image));

            for (track = 0; track < NibbleImageCodec::kTrackCount; track++)
            {
                size_t  offset = (size_t) track * NibbleImageCodec::kNibTrackSize;

                if (memcmp (&file[offset], &saved[offset], NibbleImageCodec::kNibTrackSize) != 0)
                {
                    written.insert (track);
                }

                if (written.contains (track))
                {
                    Assert::AreEqual (sectorsPerTrack, CountGoodSectors (image, track), std::format (L"cycle {}: every sector of track {} reads", cycle, track).c_str());
                }
            }

            Assert::IsFalse (written.empty(), L"the first save changed at least one track");

            file = saved;

            machine.GetDiskStore().Eject (kSlot, kDrive);
            AssertSucceeded (machine.GetDiskStore().MountFromBytes (kSlot, kDrive, kNib.path, kNib.format, file));
        }
    }



    static std::vector<Byte> MakeDos33Nib()
    {
        DiskImage          built;
        std::vector<Byte>  file;



        AssertSucceeded (Nibblizer::NibblizeDsk (GuestSession::RequireDos33Master(), built));
        AssertSucceeded (NibbleImageCodec::Build (built, NibbleImageCodec::kNibTrackSize, file));

        return file;
    }



    static std::vector<Byte> MakeDos32Nib()
    {
        FixtureProvider    fixtures;
        DiskImage          built;
        std::vector<Byte>  master;
        std::vector<Byte>  file;



        AssertSucceeded (fixtures.OpenFixture ("CiderPress/dos32/3.2.1-master.d13", master));
        AssertSucceeded (ThirteenSectorCodec::Nibblize (master, ThirteenSectorCodec::GetImageVolume (master), built));
        AssertSucceeded (NibbleImageCodec::Build (built, NibbleImageCodec::kNibTrackSize, file));

        return file;
    }



    static std::vector<Byte> MakeApp (const std::vector<Byte> & sectors, const std::string & path)
    {
        std::vector<Byte>  file;
        std::string        reason;



        AssertSucceeded  (DiskImageConverter::Convert (sectors, path, DiskImageFormat::App, file, reason));
        Assert::AreEqual (TrackstarImageCodec::kFortyTrackSize, file.size());

        return file;
    }



    static std::vector<Byte> MakeDos33App()
    {
        return MakeApp (GuestSession::RequireDos33Master(), "C:/disks/dos33.dsk");
    }



    static std::vector<Byte> MakeDos32App()
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  master;



        AssertSucceeded (fixtures.OpenFixture ("CiderPress/dos32/3.2.1-master.d13", master));

        return MakeApp (master, "C:/disks/dos32.d13");
    }



    //  Types a DOS command that must not end in an error.
    static std::vector<std::string> TypeWithoutError (TestMachine & machine, const std::string & line)
    {
        std::vector<std::string>  rows    = GuestSession::TypeAndCollect (machine, line);
        bool                      isError = GuestSession::AnyRowContains (rows, "ERROR") || GuestSession::AnyRowContains (rows, "DISK FULL");



        Assert::IsFalse (isError, std::format (L"{} ends in an error", TextEncoding::Utf8ToWide (line)).c_str());

        return rows;
    }



    //  Every sector of each track the guest wrote to reads in the mounted
    //  disk. Returns the tracks.
    static std::vector<int> AssertWrittenTracksRead (TestMachine & machine, size_t sectorsPerTrack)
    {
        const DiskImage &  image = *machine.GetDiskStore().GetImage (kSlot, kDrive);
        std::vector<int>   written;
        int                track = 0;



        for (track = 0; track < NibbleImageCodec::kTrackCount; track++)
        {
            if (image.GetGuestWriteCount (track) > 0)
            {
                Assert::AreEqual (sectorsPerTrack, CountGoodSectors (image, track), std::format (L"every sector of track {} reads in the mounted disk", track).c_str());
                written.push_back (track);
            }
        }

        Assert::IsFalse (written.empty(), L"the guest wrote to at least one track");

        return written;
    }



    static void LoadProgram (TestMachine & machine, int number)
    {
        std::vector<std::string>  rows;



        GuestSession::TypeAndCollect (machine, "NEW");
        TypeWithoutError (machine, "LOAD CASSO");

        rows = GuestSession::TypeAndCollect (machine, "LIST");
        Assert::IsTrue (GuestSession::AnyRowContains (rows, std::format ("PRINT {}", number)), L"the program loads again");
    }



    //  Saves a program, lists the catalog and loads the program, all in one
    //  mount. The disk is then saved to its file and mounted again, and the
    //  program is loaded from there. The DOS 3.2.1 master has room for only one
    //  more file, so every SAVE is to the same file.
    static void SaveAndLoadInOneMount (TestMachine & machine, const ImageKind & kind, const std::vector<Byte> & file, size_t sectorsPerTrack)
    {
        static constexpr int  kSaves       = 3;
        static constexpr int  kFirstNumber = 70;



        DiskImage                 image;
        std::vector<Byte>         saved;
        std::vector<int>          written;
        std::vector<std::string>  rows;
        int                       number = 0;



        machine.GetDiskStore().SetFlushSink ([&saved] (const std::string &, const std::vector<Byte> & bytes) -> HRESULT
        {
            saved = bytes;
            return S_OK;
        });

        BootToPrompt (machine, kind, file);
        GuestSession::TypeAndCollect (machine, "NEW");

        for (number = kFirstNumber; number < kFirstNumber + kSaves; number++)
        {
            GuestSession::TypeAndCollect (machine, std::format ("10 PRINT {}", number));
            TypeWithoutError (machine, "SAVE CASSO");
            written = AssertWrittenTracksRead (machine, sectorsPerTrack);

            rows = TypeWithoutError (machine, "CATALOG");
            Assert::IsTrue (GuestSession::AnyRowContains (rows, "A 002 CASSO"), L"the catalog lists the program");

            LoadProgram (machine, number);
        }

        machine.GetDiskStore().Eject (kSlot, kDrive);

        Assert::AreEqual (file.size(), saved.size(), L"the disk was saved to its file");
        AssertSucceeded  (kind.load (saved, image));

        for (int track : written)
        {
            Assert::AreEqual (sectorsPerTrack, CountGoodSectors (image, track), std::format (L"every sector of track {} reads in the saved file", track).c_str());
        }

        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kSlot, kDrive, kind.path, kind.format, saved));
        LoadProgram     (machine, kFirstNumber + kSaves - 1);
    }


    TEST_METHOD (Dos33_SavesAndLoadsInOneMount)
    {
        TestMachine  machine ("Apple2e");



        SaveAndLoadInOneMount (machine, kNib, MakeDos33Nib(), NibbleFormat::kSectorsPerTrack);
    }



    TEST_METHOD (Dos32_SavesAndLoadsInOneMount)
    {
        TestMachine  machine ("Apple2Plus");



        SaveAndLoadInOneMount (machine, kNib, MakeDos32Nib(), ThirteenSectorCodec::kSectorsPerTrack);
    }



    //  The //c's drive controller is the IWM, which writes and reads a cell at
    //  a time.
    TEST_METHOD (Dos33_SavesAndLoadsInOneMountOnAnApple2c)
    {
        TestMachine  machine ("Apple2c");



        SaveAndLoadInOneMount (machine, kNib, MakeDos33Nib(), NibbleFormat::kSectorsPerTrack);
    }



    TEST_METHOD (Dos33_SavesAndLoadsInOneMountOfAnApp)
    {
        TestMachine  machine ("Apple2e");



        SaveAndLoadInOneMount (machine, kApp, MakeDos33App(), NibbleFormat::kSectorsPerTrack);
    }



    TEST_METHOD (Dos32_SavesAndLoadsInOneMountOfAnApp)
    {
        TestMachine  machine ("Apple2Plus");



        SaveAndLoadInOneMount (machine, kApp, MakeDos32App(), ThirteenSectorCodec::kSectorsPerTrack);
    }



    //  A .nib file from another program, whose gaps are not the ones Casso
    //  makes.
    TEST_METHOD (Dos32_SavesAndLoadsInOneMountOfADownloadedNib)
    {
        TestMachine        machine ("Apple2Plus");
        FixtureProvider    fixtures;
        std::vector<Byte>  file;



        AssertSucceeded (fixtures.OpenFixture ("CiderPress/nib/dos321-master.nib", file));

        SaveAndLoadInOneMount (machine, kNib, file, ThirteenSectorCodec::kSectorsPerTrack);
    }


    TEST_METHOD (Dos33_EverySectorReadsAfterASaveOnEveryMount)
    {
        static constexpr int  kCycles = 8;



        TestMachine               machine ("Apple2e");
        TestMachine               second  ("Apple2e");
        std::vector<Byte>         file = MakeDos33Nib();
        std::vector<std::string>  rows;



        SaveOnEveryMount (machine, file, NibbleFormat::kSectorsPerTrack, kCycles);

        BootToPrompt (second, kNib, file);

        GuestSession::TypeAndCollect (second, "LOAD CASSO");
        rows = GuestSession::TypeAndCollect (second, "LIST");
        Assert::IsTrue (GuestSession::AnyRowContains (rows, std::format ("PRINT {}", 10 + kCycles - 1)), L"the last program saved loads again");
    }



    TEST_METHOD (Dos32_EverySectorReadsAfterASaveOnEveryMount)
    {
        static constexpr int  kCycles = 3;



        TestMachine        machine ("Apple2Plus");
        std::vector<Byte>  file = MakeDos32Nib();



        SaveOnEveryMount (machine, file, ThirteenSectorCodec::kSectorsPerTrack, kCycles);
    }
};
