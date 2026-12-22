#include "Pch.h"

#include "../EhmTestHelper.h"
#include "Debugger/Reverse/ReplayDiskCopier.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/MountDiagnosis.h"
#include "Devices/Disk/SectorFieldWriter.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Machines/Apple2/Common/Dos33Geometry.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/ThirteenSectorCodec.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ThirteenSectorMountTests
//
//  A .d13 file in a drive: mounted, written by the guest, and saved to its
//  file. A disk with something a .d13 can't store is never saved over it.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ThirteenSectorMountTests)
{
public:

    static constexpr int           kSlot           = 6;
    static constexpr int           kDrive          = 0;
    static constexpr int           kTrack          = 20;
    static constexpr Byte          kSector         = 5;
    static constexpr size_t        kNibbleBits     = 8;
    static constexpr size_t        kMarkBits       = 3 * kNibbleBits;
    static constexpr size_t        kDataNibbles    = 411;
    static constexpr size_t        kEpilogueLength = 3;
    static constexpr const char *  kPath           = "C:\\disks\\dos32.d13";

    //  A store whose one file is `file`, with a record of each path written.
    struct OneFile
    {
        vector<Byte>         file;
        std::vector<string>  written;
        DiskImageStore       store;


        explicit OneFile (vector<Byte> bytes) : file (std::move (bytes))
        {
            store.SetImageReader ([this] (const string &, vector<Byte> & out) -> HRESULT
            {
                out = file;
                return S_OK;
            });

            store.SetFlushSink ([this] (const string & path, const vector<Byte> & bytes) -> HRESULT
            {
                written.push_back (path);

                if (path == kPath)
                {
                    file = bytes;
                }

                return S_OK;
            });
        }
    };


    static vector<Byte> MakeSectors()
    {
        vector<Byte>  sectors (ThirteenSectorCodec::kImageByteSize);

        for (size_t i = 0; i < sectors.size(); i++)
        {
            sectors[i] = (Byte) (i * 7 + (i / ThirteenSectorCodec::kSectorByteSize) * 13);
        }

        return sectors;
    }

    static size_t GetOffset (int track, int sector)
    {
        return ((size_t) track * ThirteenSectorCodec::kSectorsPerTrack + (size_t) sector) * ThirteenSectorCodec::kSectorByteSize;
    }

    static void WriteSector (DiskImage & image, Byte value)
    {
        SectorWrite               write;
        vector<SectorWriteError>  errors;

        write.track  = kTrack;
        write.sector = kSector;
        write.bytes.fill (value);

        AssertSucceeded (SectorFieldWriter::Write (image, std::span<const SectorWrite> (&write, 1), SectorWritePolicy::Strict, errors));
    }

    static Byte ReadNibble (const vector<Byte> & bits, size_t at)
    {
        Byte  value = 0;

        for (size_t i = 0; i < kNibbleBits; i++)
        {
            value = (Byte) ((value << 1) | ((bits[(at + i) / 8] >> (7 - (at + i) % 8)) & 1));
        }

        return value;
    }

    static void WriteNibble (vector<Byte> & bits, size_t at, Byte value)
    {
        for (size_t i = 0; i < kNibbleBits; i++)
        {
            Byte  mask = (Byte) (0x80 >> ((at + i) % 8));
            bool  isOn = ((value >> (7 - i)) & 1) != 0;

            bits[(at + i) / 8] = (Byte) (isOn ? (bits[(at + i) / 8] | mask) : (bits[(at + i) / 8] & ~mask));
        }
    }

    //  The track's first D5 AA AD. Sector 0 is the first one on a track.
    static size_t FindDataMark (const DiskImage & image, int track)
    {
        const vector<Byte> &  bits  = image.GetTrackBits (track);
        size_t                count = image.GetTrackBitCount (track);

        for (size_t at = 0; at + kMarkBits <= count; at++)
        {
            if (ReadNibble (bits, at) == 0xD5 && ReadNibble (bits, at + kNibbleBits) == 0xAA && ReadNibble (bits, at + 2 * kNibbleBits) == 0xAD)
            {
                return at;
            }
        }

        Assert::Fail (L"The track has a data field");
    }

    static void FillWithSync (DiskImage & image, int track, size_t at, size_t nibbles)
    {
        for (size_t i = 0; i < nibbles; i++)
        {
            WriteNibble (image.GetTrackBitsForWrite (track), at + i * kNibbleBits, 0xFF);
        }
    }

    static void BreakDataField (DiskImage & image, int track)
    {
        size_t  at    = FindDataMark (image, track) + kMarkBits + 10 * kNibbleBits;
        Byte    value = ReadNibble (image.GetTrackBits (track), at);

        WriteNibble (image.GetTrackBitsForWrite (track), at, value == 0xAB ? (Byte) 0xAD : (Byte) 0xAB);
    }

    static void CopySixteenSectorTrack (DiskImage & image, int track)
    {
        DiskImage  sixteen;

        sixteen.LoadFromBytes (DiskFormat::Dsk, vector<Byte> (143360, 0), "sixteen.dsk");

        image.GetTrackBitsForWrite (track) = sixteen.GetTrackBits (track);
        image.SetTrackBitCount (track, sixteen.GetTrackBitCount (track));
    }


    TEST_METHOD (Mount_AD13File_LoadsItsSectors)
    {
        OneFile         disk (MakeSectors());
        MountDiagnosis  diagnosis;
        DiskImage     * image = nullptr;
        vector<Byte>    saved;

        AssertSucceeded (disk.store.Mount (kSlot, kDrive, kPath, diagnosis));

        image = disk.store.GetImage (kSlot, kDrive);
        Assert::IsNotNull (image);
        Assert::IsTrue (image->GetSourceFormat() == DiskFormat::D13);
        Assert::IsTrue (ThirteenSectorCodec::IsThirteenSectorBoot (*image));
        Assert::IsFalse (image->IsDirty());

        AssertSucceeded (image->Serialize (saved));
        Assert::IsTrue (saved == disk.file);
    }


    TEST_METHOD (Mount_AD13FileOfAnotherSize_IsDiagnosed)
    {
        OneFile         disk (vector<Byte> (143360, 0));
        MountDiagnosis  diagnosis;

        AssertFailed (disk.store.Mount (kSlot, kDrive, kPath, diagnosis));
        Assert::IsTrue (diagnosis.failure == MountFailure::WrongSizeForFormat);
        Assert::IsTrue (diagnosis.format == DiskFormat::D13);
    }


    TEST_METHOD (GuestWrite_SavesToTheSameFile)
    {
        OneFile         disk (MakeSectors());
        MountDiagnosis  diagnosis;
        vector<Byte>    expected = disk.file;

        std::fill_n (expected.begin() + (ptrdiff_t) GetOffset (kTrack, kSector), ThirteenSectorCodec::kSectorByteSize, (Byte) 0xC5);

        AssertSucceeded (disk.store.Mount (kSlot, kDrive, kPath, diagnosis));
        WriteSector (*disk.store.GetImage (kSlot, kDrive), 0xC5);
        AssertSucceeded (disk.store.GetFlusher().Flush (kSlot, kDrive));

        Assert::AreEqual (size_t (1), disk.written.size());
        Assert::AreEqual (string (kPath), disk.written[0]);
        Assert::IsTrue (expected == disk.file);
        Assert::IsFalse (disk.store.GetImage (kSlot, kDrive)->IsDirty());
    }


    TEST_METHOD (SixteenSectorTrackWritten_LeavesTheFileAndSavesACopy)
    {
        OneFile         disk (MakeSectors());
        MountDiagnosis  diagnosis;
        vector<Byte>    original = disk.file;
        DiskImage     * image    = nullptr;

        AssertSucceeded (disk.store.Mount (kSlot, kDrive, kPath, diagnosis));

        image = disk.store.GetImage (kSlot, kDrive);
        CopySixteenSectorTrack (*image, kTrack);
        image->MarkTrackDirty (kTrack);

        AssertFailed (disk.store.GetFlusher().Flush (kSlot, kDrive));

        Assert::IsTrue (original == disk.file);
        Assert::AreEqual (size_t (1), disk.written.size());
        Assert::AreNotEqual (string (kPath), disk.written[0]);
        Assert::IsTrue (image->IsDirty());
    }


    //  A replay loads a snapshot's tracks over the copy, so a disk that a .d13
    //  can't store gets a copy too.
    TEST_METHOD (SixteenSectorTrackWritten_IsCopiedForAReplay)
    {
        OneFile                  disk (MakeSectors());
        MountDiagnosis           diagnosis;
        ReplayDiskCopier         copier;
        std::vector<ReplayDisk>  copies;
        DiskImage                replayed;
        DiskImage              * image  = nullptr;

        AssertSucceeded (disk.store.Mount (kSlot, kDrive, kPath, diagnosis));

        image = disk.store.GetImage (kSlot, kDrive);
        CopySixteenSectorTrack (*image, kTrack);

        AssertSucceeded (copier.Copy (disk.store, copies));

        Assert::AreEqual (size_t (1), copies.size());
        Assert::IsTrue (copies[0].format == DiskFormat::D13);

        replayed.LoadFromBytes (copies[0].format, *copies[0].image, "");
        Assert::IsTrue (replayed.IsLoaded());
        Assert::AreEqual (image->GetTrackCount(), replayed.GetTrackCount());
        Assert::IsTrue (ThirteenSectorCodec::IsThirteenSectorBoot (replayed));
    }


    TEST_METHOD (Serialize_ADamagedSector_Fails)
    {
        DiskImage     image;
        vector<Byte>  saved;

        AssertSucceeded (ThirteenSectorCodec::Nibblize (MakeSectors(), 254, image));
        AssertSucceeded (ThirteenSectorCodec::Serialize (image, saved));

        BreakDataField (image, kTrack);
        AssertFailed (ThirteenSectorCodec::Serialize (image, saved));
    }


    //  DOS 3.2's INIT writes an address field for each sector and no data
    //  field for one it hasn't filled.
    TEST_METHOD (Serialize_ASectorNeverWritten_SavesAsZeros)
    {
        DiskImage     image;
        vector<Byte>  saved;
        vector<Byte>  expected = MakeSectors();

        AssertSucceeded (ThirteenSectorCodec::Nibblize (expected, 254, image));
        FillWithSync (image, kTrack, FindDataMark (image, kTrack), kMarkBits / kNibbleBits + kDataNibbles + kEpilogueLength);

        AssertSucceeded (ThirteenSectorCodec::Serialize (image, saved));

        std::fill_n (expected.begin() + (ptrdiff_t) GetOffset (kTrack, 0), ThirteenSectorCodec::kSectorByteSize, (Byte) 0);
        Assert::IsTrue (expected == saved);
    }


    TEST_METHOD (Serialize_DataUnderAnotherMark_Fails)
    {
        DiskImage     image;
        vector<Byte>  saved;

        AssertSucceeded (ThirteenSectorCodec::Nibblize (MakeSectors(), 254, image));
        FillWithSync (image, kTrack, FindDataMark (image, kTrack), kMarkBits / kNibbleBits);

        AssertFailed (ThirteenSectorCodec::Serialize (image, saved));
    }


    TEST_METHOD (Serialize_ABlankTrack_SavesAsZeros)
    {
        DiskImage     image;
        vector<Byte>  saved;
        vector<Byte>  expected = MakeSectors();

        AssertSucceeded (ThirteenSectorCodec::Nibblize (expected, 254, image));
        std::ranges::fill (image.GetTrackBitsForWrite (kTrack), (Byte) 0);

        AssertSucceeded (ThirteenSectorCodec::Serialize (image, saved));

        std::fill_n (expected.begin() + (ptrdiff_t) GetOffset (kTrack, 0), ThirteenSectorCodec::kSectorsPerTrack * ThirteenSectorCodec::kSectorByteSize, (Byte) 0);
        Assert::IsTrue (expected == saved);
    }


    TEST_METHOD (GetImageVolume_IsTheVtocsOnADosDisk_And254OnAnyOther)
    {
        vector<Byte>  sectors (ThirteenSectorCodec::kImageByteSize, 0);
        size_t        vtoc = GetOffset (Dos33Geometry::kVtocTrack, 0);

        Assert::AreEqual ((Byte) 254, ThirteenSectorCodec::GetImageVolume (sectors));

        sectors[vtoc + Dos33Geometry::kVtocOffCatalogTrack]    = (Byte) Dos33Geometry::kVtocTrack;
        sectors[vtoc + Dos33Geometry::kVtocOffCatalogSector]   = 12;
        sectors[vtoc + Dos33Geometry::kVtocOffTrackCount]      = 35;
        sectors[vtoc + Dos33Geometry::kVtocOffSectorCount]     = 13;
        sectors[vtoc + Dos33Geometry::kVtocOffSectorBytes + 1] = 1;
        sectors[vtoc + Dos33Skeleton::kVtocOffVolumeNumber]    = 37;

        Assert::AreEqual ((Byte) 37, ThirteenSectorCodec::GetImageVolume (sectors));
    }
};
