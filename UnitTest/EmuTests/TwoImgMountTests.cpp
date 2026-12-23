#include "Pch.h"
#include "../EhmTestHelper.h"

#include "Core/TextEncoding.h"
#include "Devices/Disk/Containers/TwoImgContainer.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/MountDiagnosis.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/Store/ExternalChangeMonitor.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TwoImgMountTests
//
//  A 5.25-inch 2IMG image in a Disk II: the disk a guest reads for each
//  payload format, the header's volume number and write-protect flag, and the
//  file a guest's writes produce.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (TwoImgMountTests)
{
public:

    static constexpr int       kSlot          = 6;
    static constexpr int       kDrive         = 0;
    static constexpr int       kGuestTrack    = 5;
    static constexpr size_t    kGap           = 16;
    static constexpr size_t    kDataAt        = TwoImgContainer::kHeaderSize + kGap;
    static constexpr size_t    kFlagsAt       = 16;
    static constexpr size_t    kReservedAt    = 48;
    static constexpr Byte      kReservedByte  = 0xA5;
    static constexpr Byte      kGapByte       = 0x3C;
    static constexpr Byte      kVolume        = 17;

    static constexpr const char *  kPath = "C:\\disks\\image.2mg";


    static vector<Byte> MakeSectors (uint32_t seed)
    {
        vector<Byte>  raw (NibbleFormat::kImageByteSize);



        for (size_t i = 0; i < raw.size(); i++)
        {
            raw[i] = static_cast<Byte> ((i * 31u + (i >> 8) * 7u + seed) & 0xFF);
        }

        return raw;
    }


    static void Put32 (vector<Byte> & bytes, size_t at, size_t value)
    {
        for (size_t i = 0; i < 4; i++)
        {
            bytes[at + i] = static_cast<Byte> (value >> (8 * i));
        }
    }


    //  A 2IMG file laid out as other programs write one: reserved bytes that
    //  aren't zero, a gap before the data, and the creator data ahead of the
    //  comment.
    static vector<Byte> MakeTwoImg (uint32_t format, const vector<Byte> & payload, uint32_t flags = 0)
    {
        const string  comment = "Written by another program";
        const string  creator = "private";
        vector<Byte>  bytes (kDataAt, 0);



        std::copy_n ("2IMGXGS!", 8, bytes.begin());

        bytes[8]  = TwoImgContainer::kHeaderSize;
        bytes[10] = 1;

        Put32 (bytes, 12, format);
        Put32 (bytes, kFlagsAt, flags);
        Put32 (bytes, 20, format == TwoImgHeader::kFormatProDosOrder ? payload.size() / 512 : 0);
        Put32 (bytes, 24, kDataAt);
        Put32 (bytes, 28, payload.size());
        Put32 (bytes, 32, kDataAt + payload.size() + creator.size());
        Put32 (bytes, 36, comment.size());
        Put32 (bytes, 40, kDataAt + payload.size());
        Put32 (bytes, 44, creator.size());

        std::fill (bytes.begin() + kReservedAt, bytes.begin() + TwoImgContainer::kHeaderSize, kReservedByte);
        std::fill (bytes.begin() + TwoImgContainer::kHeaderSize, bytes.end(), kGapByte);

        bytes.insert (bytes.end(), payload.begin(), payload.end());
        bytes.insert (bytes.end(), creator.begin(), creator.end());
        bytes.insert (bytes.end(), comment.begin(), comment.end());

        return bytes;
    }


    //  A store whose one file is in memory, where a flush also writes it.
    struct Rig
    {
        unique_ptr<DiskImageStore>  store     = make_unique<DiskImageStore>();
        vector<Byte>                file;
        int                         flushes   = 0;
        MountDiagnosis              diagnosis;

        explicit Rig (const vector<Byte> & bytes)
        {
            file = bytes;

            store->SetImageReader ([this] (const string &, vector<Byte> & out) -> HRESULT
                                   {
                                       out = file;
                                       return S_OK;
                                   });
            store->SetFlushSink   ([this] (const string &, const vector<Byte> & out) -> HRESULT
                                   {
                                       file = out;
                                       flushes++;
                                       return S_OK;
                                   });
        }

        HRESULT      Mount    (const char * path = kPath) { return store->Mount (kSlot, kDrive, path, diagnosis); }
        DiskImage  & GetImage()                           { return *store->GetImage (kSlot, kDrive); }
        HRESULT      Flush()                              { return store->GetFlusher().Flush (kSlot, kDrive); }
    };


    static void AssertSameTracks (DiskImage & expected, DiskImage & actual)
    {
        for (int track = 0; track < NibbleFormat::kTrackCount; track++)
        {
            Assert::AreEqual (expected.GetTrackBitCount (track), actual.GetTrackBitCount (track));
            Assert::IsTrue   (expected.GetTrackBits (track) == actual.GetTrackBits (track), std::format (L"track {}", track).c_str());
        }
    }


    //  The volume in the first address field of track 0, stored as two
    //  4-and-4 bytes after D5 AA 96.
    static Byte GetAddressVolume (DiskImage & image)
    {
        uint32_t  window = 0;
        Byte      odd    = 0;
        Byte      even   = 0;



        for (size_t i = 0; i < image.GetTrackBitCount (0); i++)
        {
            window = ((window << 1) | image.ReadBit (0, i)) & 0xFFFFFF;

            if (window != 0xD5AA96)
            {
                continue;
            }

            for (size_t bit = 1; bit <= 8; bit++)
            {
                odd  = static_cast<Byte> ((odd  << 1) | image.ReadBit (0, i + bit));
                even = static_cast<Byte> ((even << 1) | image.ReadBit (0, i + 8 + bit));
            }

            return static_cast<Byte> (((odd << 1) | 1) & even);
        }

        Assert::Fail (L"track 0 has no address field");
        return 0;
    }


    //  The guest rewrites a whole track with the one `donor` has there.
    static void WriteTrackAsGuest (DiskImage & image, DiskImage & donor, int track)
    {
        Assert::AreEqual (donor.GetTrackBitCount (track), image.GetTrackBitCount (track));

        for (size_t i = 0; i < donor.GetTrackBitCount (track); i++)
        {
            image.WriteBit (track, i, donor.ReadBit (track, i));
        }
    }


    static vector<Byte> GetTrackSectors (const vector<Byte> & sectors, int track)
    {
        size_t  trackBytes = NibbleFormat::kSectorsPerTrack * NibbleFormat::kSectorByteSize;



        return vector<Byte> (sectors.begin() + track * trackBytes, sectors.begin() + (track + 1) * trackBytes);
    }


    static void ReplaceTrackSectors (vector<Byte> & bytes, size_t dataAt, const vector<Byte> & donor, int track)
    {
        vector<Byte>  sectors = GetTrackSectors (donor, track);



        std::copy (sectors.begin(), sectors.end(), bytes.begin() + dataAt + track * sectors.size());
    }


    //  The disk in the drive is the one the same payload is as a bare file.
    void VerifyPayload (uint32_t format, const vector<Byte> & payload, const char * barePath)
    {
        Rig  bare  (payload);
        Rig  boxed (MakeTwoImg (format, payload));



        AssertSucceeded (bare.Mount (barePath));
        AssertSucceeded (boxed.Mount());
        AssertSameTracks (bare.GetImage(), boxed.GetImage());
    }


    static vector<Byte> MakeNibbles (uint32_t seed)
    {
        Rig           rig (MakeSectors (seed));
        vector<Byte>  nibbles;



        AssertSucceeded (rig.Mount ("disk.dsk"));
        AssertSucceeded (NibbleImageCodec::Build (rig.GetImage(), NibbleImageCodec::kNibTrackSize, nibbles));

        return nibbles;
    }


    TEST_METHOD (DosOrder_MountsAsTheDskIsMounted)      { VerifyPayload (TwoImgHeader::kFormatDosOrder,    MakeSectors (1), "disk.dsk"); }
    TEST_METHOD (ProDosOrder_MountsAsThePoIsMounted)    { VerifyPayload (TwoImgHeader::kFormatProDosOrder, MakeSectors (2), "disk.po");  }
    TEST_METHOD (Nibbles_MountAsTheNibIsMounted)        { VerifyPayload (TwoImgHeader::kFormatNibbles,     MakeNibbles (3), "disk.nib"); }


    //  The container comes from the header, as the drives that take blocks
    //  find it, so a 2IMG file with a .dsk extension mounts too.
    TEST_METHOD (TwoImgHeaderUnderADskName_Mounts)
    {
        vector<Byte>  payload = MakeSectors (4);
        Rig           bare  (payload);
        Rig           boxed (MakeTwoImg (TwoImgHeader::kFormatProDosOrder, payload));



        AssertSucceeded  (bare.Mount ("disk.po"));
        AssertSucceeded  (boxed.Mount ("disk.dsk"));
        AssertSameTracks (bare.GetImage(), boxed.GetImage());
    }


    TEST_METHOD (HeaderVolume_IsInTheAddressFields)
    {
        Rig  with    (MakeTwoImg (TwoImgHeader::kFormatDosOrder, MakeSectors (5), TwoImgHeader::kFlagVolumeValid | kVolume));
        Rig  without (MakeTwoImg (TwoImgHeader::kFormatDosOrder, MakeSectors (5), kVolume));



        AssertSucceeded  (with.Mount());
        AssertSucceeded  (without.Mount());
        Assert::AreEqual (kVolume, GetAddressVolume (with.GetImage()));
        Assert::AreEqual (NibbleFormat::kDefaultVolume, GetAddressVolume (without.GetImage()), L"the number counts only with its valid flag");
    }


    TEST_METHOD (LockedHeader_WriteProtectsTheDisk)
    {
        Rig  rig (MakeTwoImg (TwoImgHeader::kFormatDosOrder, MakeSectors (6), TwoImgHeader::kFlagLocked));



        AssertSucceeded (rig.Mount());
        Assert::IsTrue  (rig.GetImage().IsWriteProtected());
        Assert::IsTrue  (rig.GetImage().GetWriteProtectInfo().imageFlag);
    }


    //  Only the sectors the guest wrote differ in the file. The header, the
    //  gap, the comment and the creator data are the bytes they were.
    void VerifyWriteBack (uint32_t format, const char * barePath)
    {
        vector<Byte>  payload  = MakeSectors (7);
        vector<Byte>  changed  = MakeSectors (99);
        vector<Byte>  expected = MakeTwoImg (format, payload, TwoImgHeader::kFlagVolumeValid | NibbleFormat::kDefaultVolume);
        Rig           donor (changed);
        Rig           rig   (expected);



        AssertSucceeded (donor.Mount (barePath));
        AssertSucceeded (rig.Mount());

        WriteTrackAsGuest   (rig.GetImage(), donor.GetImage(), kGuestTrack);
        AssertSucceeded     (rig.Flush());
        ReplaceTrackSectors (expected, kDataAt, changed, kGuestTrack);

        Assert::AreEqual (1, rig.flushes);
        Assert::IsTrue   (rig.file == expected);
    }


    TEST_METHOD (GuestWrite_DosOrder_ChangesOnlyItsSectors)    { VerifyWriteBack (TwoImgHeader::kFormatDosOrder,    "disk.dsk"); }
    TEST_METHOD (GuestWrite_ProDosOrder_ChangesOnlyItsSectors) { VerifyWriteBack (TwoImgHeader::kFormatProDosOrder, "disk.po");  }


    //  Two writes to different tracks, with a save between them. Each save
    //  copies the tracks that didn't change, so the second has to copy the
    //  first one's writes and not the disk as it was inserted.
    void VerifySecondSave (const vector<Byte> & file, size_t dataAt, const char * path)
    {
        constexpr int  kFirstTrack  = 5;
        constexpr int  kSecondTrack = 9;

        vector<Byte>  donorNibbles = MakeNibbles (99);
        vector<Byte>  expected     = file;
        Rig           donor (donorNibbles);
        Rig           rig   (file);



        AssertSucceeded (donor.Mount ("donor.nib"));
        AssertSucceeded (rig.Mount (path));

        for (int track : { kFirstTrack, kSecondTrack })
        {
            WriteTrackAsGuest (rig.GetImage(), donor.GetImage(), track);
            AssertSucceeded   (rig.Flush());

            std::copy_n (donorNibbles.begin() + track * NibbleImageCodec::kNibTrackSize, NibbleImageCodec::kNibTrackSize,
                         expected.begin() + dataAt + track * NibbleImageCodec::kNibTrackSize);
        }

        Assert::AreEqual (2, rig.flushes);
        Assert::IsTrue   (rig.file == expected);
    }


    TEST_METHOD (SecondSave_Nib_HasTheFirstSavesWrites)          { VerifySecondSave (MakeNibbles (3), 0, "disk.nib"); }
    TEST_METHOD (SecondSave_TwoImgNibbles_HasTheFirstSavesWrites) { VerifySecondSave (MakeTwoImg (TwoImgHeader::kFormatNibbles, MakeNibbles (3)), kDataAt, kPath); }


    //  The flag changes one bit of the file, and a later save of the disk has
    //  it too.
    TEST_METHOD (SetImageWriteProtect_ChangesOnlyTheHeaderFlag)
    {
        vector<Byte>  original = MakeTwoImg (TwoImgHeader::kFormatDosOrder, MakeSectors (8));
        vector<Byte>  locked   = MakeTwoImg (TwoImgHeader::kFormatDosOrder, MakeSectors (8), TwoImgHeader::kFlagLocked);
        Rig           rig (original);
        vector<Byte>  serialized;



        AssertSucceeded (rig.Mount());

        AssertSucceeded (rig.store->GetFlusher().SetImageWriteProtect (kSlot, kDrive, true));
        Assert::IsTrue  (rig.file == locked);
        Assert::IsTrue  (rig.GetImage().IsWriteProtected());

        AssertSucceeded (rig.GetImage().Serialize (serialized));
        Assert::IsTrue  (serialized == locked);

        AssertSucceeded (rig.store->GetFlusher().SetImageWriteProtect (kSlot, kDrive, false));
        Assert::IsTrue  (rig.file == original);
        Assert::IsFalse (rig.GetImage().IsWriteProtected());
    }


    void VerifyMountFails (const vector<Byte> & file, MountFailure failure, const char * problem)
    {
        Rig      rig (file);
        HRESULT  hr = rig.Mount();



        Assert::IsTrue (FAILED (hr));
        Assert::IsTrue (failure == rig.diagnosis.failure);
        Assert::IsTrue (rig.diagnosis.problem.find (problem) != string::npos, TextEncoding::NarrowToWide (rig.diagnosis.problem).c_str());
    }


    TEST_METHOD (WrongBlockCount_FailsWithBothNumbers)
    {
        vector<Byte>  file = MakeTwoImg (TwoImgHeader::kFormatProDosOrder, MakeSectors (9));



        Put32 (file, 20, 1600);

        VerifyMountFails (file, MountFailure::MalformedTwoImg, "block count is 1600, but its data is 280 blocks");
    }


    TEST_METHOD (TruncatedData_Fails)
    {
        vector<Byte>  file = MakeTwoImg (TwoImgHeader::kFormatDosOrder, MakeSectors (9));



        file.resize (file.size() / 2);

        VerifyMountFails (file, MountFailure::MalformedTwoImg, "");
    }


    TEST_METHOD (NoHeader_Fails)      { VerifyMountFails (MakeSectors (9),    MountFailure::MalformedTwoImg, ""); }
    TEST_METHOD (EmptyFile_Fails)     { VerifyMountFails (vector<Byte>(),     MountFailure::EmptyFile,       ""); }
    TEST_METHOD (An800KDisk_IsNot525) { VerifyMountFails (MakeTwoImg (TwoImgHeader::kFormatProDosOrder, vector<Byte> (800 * 1024, 0)), MountFailure::Not525, ""); }


    TEST_METHOD (MalformedTwoImg_MessageHasOnePeriodFromTheCaller)
    {
        MountDiagnosis  diagnosis;



        diagnosis.failure = MountFailure::MalformedTwoImg;
        diagnosis.problem = "The header is too short.";

        Assert::AreEqual (string ("is not a valid 2IMG image. The header is too short"), diagnosis.Describe());
    }


    //  A program that rewrites the file can also change its payload format.
    TEST_METHOD (Reload_ReadsTheNewFilesHeader)
    {
        vector<Byte>   payload = MakeSectors (10);
        Rig            bare (payload);
        Rig            rig  (MakeTwoImg (TwoImgHeader::kFormatDosOrder, MakeSectors (11)));
        ImageIdentity  identity;
        int64_t        nowMs   = 0;



        AssertSucceeded (bare.Mount ("disk.po"));
        AssertSucceeded (rig.Mount());

        rig.file                    = MakeTwoImg (TwoImgHeader::kFormatProDosOrder, payload);
        identity.recorded           = true;
        identity.stamp.sizeBytes    = rig.file.size();
        identity.stamp.modifiedUnix = 999;

        rig.store->SetIdentityReader ([&identity] (const string &) { return identity; });
        rig.store->SetClock          ([&nowMs] () { return nowMs; });
        rig.store->GetChangeMonitor().NoteExternalChange (kPath, ExternalChangeIntent::ReloadInPlace);

        nowMs += MountedImageState::kQuietPeriodMs;
        rig.store->GetChangeMonitor().ApplyPendingReload();

        AssertSameTracks (bare.GetImage(), rig.GetImage());
    }
};
