#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "../PlacedProgramRig.h"
#include "CassoLink/Diagnostics/ReadTest.h"
#include "CassoLink/LinkProgram.h"
#include "Devices/Disk/IDiskImage.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/DriveFaultModel.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestMachineTests
//
//  The read test on the link program on an emulated //c: a clean disk, one with
//  a bad spot, the angles between its tracks, and no writes in any of them.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ReadTestMachineTests)
{
public:

    static constexpr int     kFirst      = 1;
    static constexpr int     kLast       = 3;
    static constexpr size_t  kTrackBytes = NibbleFormat::kSectorsPerTrack * NibbleFormat::kSectorByteSize;

    //  The assembler's cache has the program and the modules, so no test's
    //  time has their assembly in it.
    TEST_CLASS_INITIALIZE (AssembleTheProgramAndModules)
    {
        std::vector<Byte>  bytes;
        std::string        errors;



        AssertSucceeded (LinkProgram::AssembleProgram (bytes, errors));
        AssertSucceeded (LinkProgram::BuildDiskScanModule (bytes, LinkChip::Acia, false));
    }


    static std::vector<Byte>  MakeImage()
    {
        std::vector<Byte>  image (NibbleFormat::kImageByteSize, 0);



        for (size_t at = 0; at < image.size(); at++)
        {
            image[at] = (Byte) (at * 7 + at / 256);
        }

        return image;
    }


    //  One to a byte, the high bit first.
    static std::vector<uint8_t>  MakeBits (const std::vector<Byte> & bytes)
    {
        std::vector<uint8_t>  bits;



        for (Byte each : bytes)
        {
            for (int bit = 7; bit >= 0; bit--)
            {
                bits.push_back ((uint8_t) ((each >> bit) & 1));
            }
        }

        return bits;
    }


    //  A sector's address field as bits, one to a byte.
    static std::vector<uint8_t>  MakeAddressBits (int track, int sector)
    {
        static constexpr Byte  kVolume = 254;

        std::vector<Byte>  bytes    = { 0xD5, 0xAA, 0x96 };
        const Byte         fields[] = { kVolume, (Byte) track, (Byte) sector, (Byte) (kVolume ^ track ^ sector) };



        for (Byte each : fields)
        {
            bytes.push_back ((Byte) ((each >> 1) | 0xAA));
            bytes.push_back ((Byte) (each | 0xAA));
        }

        return MakeBits (bytes);
    }


    //  Where a track's sector 0 is on the disk, as a fraction of a turn.
    static double  GetTurnOfSector0 (ProgramRig & rig, int track)
    {
        std::vector<uint8_t>  bits  = PlacedProgramRig::GetTrackBits (rig, track * 4);
        ptrdiff_t             place = PlacedProgramRig::FindBits (MakeAddressBits (track, 0), bits);



        Assert::IsTrue (place >= 0, L"the track has sector 0");

        return (double) place / (double) bits.size();
    }


    //  The part of a turn from one sector to the next, up to the eighth.
    static double  GetSectorTurn (ProgramRig & rig, int track)
    {
        std::vector<uint8_t>  bits  = PlacedProgramRig::GetTrackBits (rig, track * 4);
        ptrdiff_t             first = PlacedProgramRig::FindBits (MakeAddressBits (track, 0), bits);
        ptrdiff_t             last  = PlacedProgramRig::FindBits (MakeAddressBits (track, 8), bits);



        Assert::IsTrue (first >= 0 && last >= 0, L"the track has both sectors");

        return TrackAngles::Wrap ((double) (last - first) / (double) bits.size()) / 8.0;
    }


    static void  RunTest (PlacedProgramRig & rig, ReadTest & test, const DriveFaultModel & faults)
    {
        ReadTest::Options  options;
        std::vector<Byte>  before  = rig.Sectors();
        std::vector<Byte>  after;
        Byte               id      = 0;
        Byte               version = 0;



        options.firstTrack = kFirst;
        options.lastTrack  = kLast;

        AssertSucceeded (rig.host->QueryModule (id, version));
        rig.SetDriveRunning();
        rig.machine.GetRefs().diskController->SetDriveFaults (0, faults);

        AssertSucceeded (test.Run (*rig.host, options));
        Assert::AreEqual<int> ((int) DiagnosticStatus::Complete, (int) test.GetData().status);

        after = rig.Sectors();
        Assert::IsTrue (before == after, L"the disk's sectors are the same");
        Assert::IsFalse (rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->IsDirty(), L"the disk has no writes");
    }


    TEST_METHOD (CleanDisk_ReadsCleanly_AndTheImageIsTheDisk)
    {
        std::vector<Byte>    original = MakeImage();
        PlacedProgramRig     rig (original);
        ReadTest             test;
        std::vector<Byte>    image;
        std::vector<size_t>  missing;



        RunTest (rig, test, DriveFaultModel());

        Assert::AreEqual ((kLast - kFirst + 1) * 16, test.GetData().GetCounts().good);
        Assert::IsFalse  (test.GetData().GetCounts().HasError());

        AssertSucceeded (test.BuildImage (DiskFormat::Dsk, image, missing));
        Assert::IsTrue (std::equal (original.begin() + kFirst * kTrackBytes, original.begin() + (kLast + 1) * kTrackBytes, image.begin() + kFirst * kTrackBytes));
    }


    //  The angle of each track from the one before is the one its bits have in
    //  the image, within a twentieth of a sector.
    TEST_METHOD (TrackAngles_AreTheOnesInTheImage)
    {
        static constexpr double  kTolerance = 0.05 / 16.0;

        PlacedProgramRig  rig (MakeImage());
        ReadTest          test;
        ReadTestData      data;



        RunTest (rig, test, DriveFaultModel());
        data = test.GetData();

        Assert::IsFalse (data.angles[kFirst].IsTimed(), L"no track is read before the first");
        Assert::IsTrue  (data.pitch.IsTimed());
        Assert::AreEqual (GetSectorTurn (rig, kFirst), data.pitch.GetTurn(), 0.0002, std::format (L"{} and {} nibbles", data.pitch.halfNibbles, data.pitch.turnNibbles).c_str());

        for (int track = kFirst + 1; track <= kLast; track++)
        {
            const TrackAngle  & angle = data.angles[(size_t) track];
            double              real  = GetTurnOfSector0 (rig, track) - GetTurnOfSector0 (rig, track - 1);

            Assert::IsTrue (angle.IsTimed());
            Assert::AreEqual (0.0, TrackAngles::GetDifference (real, TrackAngles::GetTurnBetween (angle, data.pitch)), kTolerance,
                              std::format (L"track {}: sector {} to {}, {} nibbles, real {}", track, angle.fromSector, angle.toSector, angle.nibbles, real).c_str());
        }
    }


    //  A stretch of one track that reads as noise. It is the only place with
    //  unreadable sectors.
    TEST_METHOD (BadSpot_IsFound_AndNoOtherSector)
    {
        static constexpr int     kTrack    = 2;
        static constexpr size_t  kStartBit = 12000;
        static constexpr size_t  kBitCount = 300;

        PlacedProgramRig  rig (MakeImage());
        ReadTest          test;
        DriveFaultModel   faults;
        ReadTestData      data;
        int               onTrack = 0;



        faults.AddBadSpot ({ kTrack * 4, kStartBit, kBitCount });

        RunTest (rig, test, faults);
        data = test.GetData();

        for (int sector = 0; sector < 16; sector++)
        {
            onTrack += data.GetClass (kTrack, sector) == ReadClass::Unreadable ? 1 : 0;
        }

        Assert::IsTrue   (onTrack >= 1 && onTrack <= 2, std::format (L"{} sectors", onTrack).c_str());
        Assert::AreEqual (onTrack, data.GetCounts().unreadable, L"every error is on the track with the spot");
        Assert::AreEqual (0,       data.GetCounts().weak);
    }


    //  A track whose data fields start with D5 BB CF, as on a disk with copy
    //  protection. Its address fields are standard.
    TEST_METHOD (OtherDataMarks_AreAProtectedTrack)
    {
        static constexpr int  kTrack = 2;

        const std::vector<uint8_t>  standard = MakeBits ({ 0xD5, 0xAA, 0xAD });
        const std::vector<uint8_t>  changed  = MakeBits ({ 0xD5, 0xBB, 0xCF });
        PlacedProgramRig            rig (MakeImage());
        ReadTest                    test;
        DiskImage                 * image    = rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0);
        int                         slot     = image->ResolveQuarterTrack (kTrack * 4);
        size_t                      count    = image->GetTrackBitCount (slot);
        ReadTest::Options           options;
        Byte                        id       = 0;
        Byte                        version  = 0;



        for (ptrdiff_t place = 0; place >= 0;)
        {
            place = PlacedProgramRig::FindBits (standard, PlacedProgramRig::GetTrackBits (rig, kTrack * 4));

            for (size_t at = 0; place >= 0 && at < changed.size(); at++)
            {
                image->WriteBit (slot, ((size_t) place + at) % count, changed[at]);
            }
        }

        options.firstTrack = kFirst;
        options.lastTrack  = kLast;

        AssertSucceeded (rig.host->QueryModule (id, version));
        rig.SetDriveRunning();
        AssertSucceeded (test.Run (*rig.host, options));

        Assert::IsTrue   (test.GetData().GetProtectedTracks() == std::vector<int> { kTrack });
        Assert::IsTrue   (test.GetData().IsOnlyProtected());
        Assert::AreEqual (2 * 16, test.GetData().GetCounts().good);
    }

    //  A track whose fields' first bytes are two bits late, as on some
    //  commercial disks: a drive returns a field's last mark until the byte
    //  after it.
    TEST_METHOD (LateFirstBytes_ReadCleanly)
    {
        static constexpr int     kTrack       = 2;
        static constexpr size_t  kLateBits    = 2;
        static constexpr size_t  kAddressBits = 8 * 8;
        static constexpr size_t  kDataBits    = 343 * 8;
        static constexpr size_t  kEpilogue    = 3 * 8;

        const std::vector<uint8_t>  marks[]   = { MakeBits ({ 0xD5, 0xAA, 0x96 }), MakeBits ({ 0xD5, 0xAA, 0xAD }) };
        const size_t                lengths[] = { kAddressBits, kDataBits };
        PlacedProgramRig            rig (MakeImage());
        ReadTest                    test;
        DiskImage                 * image     = rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0);
        int                         slot      = image->ResolveQuarterTrack (kTrack * 4);
        std::vector<uint8_t>        bits      = PlacedProgramRig::GetTrackBits (rig, kTrack * 4);
        ptrdiff_t                   start     = PlacedProgramRig::FindBits (MakeAddressBits (kTrack, 0), bits);
        ReadTest::Options           options;
        Byte                        id        = 0;
        Byte                        version   = 0;
        size_t                      late      = 0;



        Assert::IsTrue (start >= 0);

        std::rotate (bits.begin(), bits.begin() + start, bits.end());

        for (size_t field = 0; field < std::size (marks); field++)
        {
            auto  place = std::search (bits.begin(), bits.end(), marks[field].begin(), marks[field].end());

            while (place != bits.end())
            {
                size_t  first = (size_t) (place - bits.begin()) + marks[field].size();
                size_t  gap   = first + kLateBits + lengths[field] + kEpilogue;

                //  The same number of bits is taken from the gap after the field.
                bits.insert (bits.begin() + (ptrdiff_t) first, kLateBits, (uint8_t) 0);
                bits.erase  (bits.begin() + (ptrdiff_t) gap, bits.begin() + (ptrdiff_t) (gap + kLateBits));

                place = std::search (bits.begin() + (ptrdiff_t) gap, bits.end(), marks[field].begin(), marks[field].end());
                late++;
            }
        }

        Assert::AreEqual<size_t> (2 * 16, late);

        for (size_t at = 0; at < bits.size(); at++)
        {
            image->WriteBit (slot, at, bits[at]);
        }

        options.firstTrack = kFirst;
        options.lastTrack  = kLast;

        AssertSucceeded (rig.host->QueryModule (id, version));
        rig.SetDriveRunning();
        AssertSucceeded (test.Run (*rig.host, options));

        Assert::AreEqual ((kLast - kFirst + 1) * 16, test.GetData().GetCounts().good, std::format (L"{} weak, {} unreadable", test.GetData().GetCounts().weak, test.GetData().GetCounts().unreadable).c_str());
    }
};





