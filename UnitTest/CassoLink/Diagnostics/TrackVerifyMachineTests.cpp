#include "Pch.h"

#include "DriveTestRunRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyMachineTests
//
//  Format and verify in an emulated //c over the link: faults, write
//  protection, each pattern, the later passes, the final format pass, and a
//  dropped line.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (TrackVerifyMachineTests), public DriveTestRunRig
{
public:

    //  The last tracks of the disk. A pass over all 35 tracks, and its time,
    //  are in ScenarioTests.
    TEST_METHOD (Verify_CleanDisk_PassesEachTrack_AndStopsTheMotor)
    {
        static constexpr int  kFirst = 32;

        ProgramRig  rig (std::vector<Byte> {});
        VerifyRun   run;



        MountFixture (rig, kNormalFixture);
        RunVerify (rig, kFirst, kLastTrack, kPatternIdentity, run);

        AssertEveryTrackPasses (run, kFirst, kLastTrack);

        rig.machine.GetRunner().RunCycles (kSpinDownCycles);
        Assert::IsFalse (rig.machine.GetRefs().diskController->GetLines().IsMotorOn(), L"the motor is off at the end");
    }


    //  Read only, so the fixture's faults are read as they are, not
    //  overwritten by the format.
    TEST_METHOD (Verify_ReadOnly_OnTheFaultFixture_ReportsExactlyItsFaults)
    {
        ProgramRig         rig (std::vector<Byte> {});
        VerifyRun          run;
        std::vector<Byte>  before;
        std::vector<Byte>  after;
        int                failures = 0;



        MountFixture (rig, kFaultFixture);
        AssertSucceeded (WozLoader::Serialize (*rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0), before));

        RunVerify (rig, 0, kLastTrack, kReadOnly, run);

        Assert::AreEqual<size_t> ((size_t) kLastTrack + 1, run.tracks.size(), L"every track is reported");

        for (const auto & [track, results] : run.tracks)
        {
            for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
            {
                VerifyResult  fault = VerifyResult::Pass;



                if (track == 5 && sector == 3)
                {
                    fault = VerifyResult::Missing;
                }
                else if (track == 12 && sector == 7)
                {
                    fault = VerifyResult::BadAddressChecksum;
                }
                else if (track == 20 && sector == 11)
                {
                    fault = VerifyResult::BadDataChecksum;
                }

                failures += (results[(size_t) sector] != VerifyResult::Pass) ? 1 : 0;

                Assert::AreEqual<int> ((int) fault, (int) results[(size_t) sector], std::format (L"track {} sector {}", track, sector).c_str());
            }
        }

        Assert::AreEqual (3, failures, L"exactly the fixture's three faults");

        AssertSucceeded (WozLoader::Serialize (*rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0), after));
        Assert::IsTrue (before == after, L"a read-only run writes nothing");
    }


    //  A head one track past the stepper's position reads the next track's
    //  address fields, which are counted.
    TEST_METHOD (Verify_ReadOnly_WithTheHeadATrackOff_CountsTheOtherTracksFields)
    {
        static constexpr int  kTrack       = 16;
        static constexpr int  kOneTrackOff = 4;

        ProgramRig       rig (std::vector<Byte> {});
        DriveFaultModel  faults;
        VerifyRun        clean;
        VerifyRun        shifted;



        MountFixture (rig, kNormalFixture);
        RunVerify (rig, kTrack, kTrack, kReadOnly, clean);

        Assert::AreEqual (0, clean.otherFields, L"a head on its track doesn't read another track");

        faults.SetHeadOffset (kOneTrackOff);
        rig.machine.GetRefs().diskController->SetDriveFaults (0, faults);

        RunVerify (rig, kTrack, kTrack, kReadOnly, shifted);

        Assert::IsTrue (shifted.otherFields > 0, L"the next track's fields are counted");
    }


    //  A bit of one data field's prologue is changed, so its address field
    //  has no data field after it. Read only, so the format doesn't write
    //  over it.
    TEST_METHOD (Verify_ReadOnly_WithADamagedDataPrologue_ReportsNoDataField)
    {
        static constexpr int     kDamagedSector = 4;
        static constexpr int     kPrologueBit   = 2;      // $D5 becomes $F5
        static constexpr size_t  kBitsPerByte   = 8;

        ProgramRig   rig (std::vector<Byte> {});
        VerifyRun    run;
        FieldCells   address;
        FieldCells   data;
        size_t       bit = 0;



        MountFixture (rig, kNormalFixture);
        ReadFieldCells (rig, kIdTrack, address, data);
        Assert::IsTrue (data[kDamagedSector] >= 0, L"the data field is found");

        bit = (size_t) data[kDamagedSector] + kPrologueBit;
        rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->GetTrackBitsForWrite (kIdTrack)[bit / kBitsPerByte] |= (Byte) (0x80 >> (bit % kBitsPerByte));

        RunVerify (rig, kIdTrack, kIdTrack, kReadOnly, run);

        Assert::AreEqual<size_t> (1, run.tracks.size(), L"the track is reported");

        for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
        {
            VerifyResult  expected = (sector == kDamagedSector) ? VerifyResult::NoDataField : VerifyResult::Pass;



            Assert::AreEqual<int> ((int) expected, (int) run.tracks.at (kIdTrack)[(size_t) sector], std::format (L"sector {}", sector).c_str());
        }
    }


    TEST_METHOD (Verify_WriteProtectedDisk_EndsBeforeWriting)
    {
        ProgramRig         rig (std::vector<Byte> {});
        VerifyRun          run;
        std::vector<Byte>  before;
        std::vector<Byte>  after;
        DiskImage        * image = nullptr;



        MountFixture (rig, kNormalFixture);
        image = rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0);
        image->SetWriteProtected (true);
        AssertSucceeded (WozLoader::Serialize (*image, before));

        RunVerify (rig, 0, kLastTrack, kPatternIdentity, run);

        Assert::AreEqual<int> (CassoLinkHost::kErrorWriteProtected, run.status.error, L"the Status is write-protected");
        Assert::IsTrue (run.tracks.empty(), L"no track is tested");

        AssertSucceeded (WozLoader::Serialize (*image, after));
        Assert::IsTrue (before == after, L"nothing is written to the disk");
    }


    //  Each pattern writes kPatternTrack with the disk bytes of research
    //  R3a, and reads back: each begins with the track, the sector, and the
    //  pass. After them dense is $FF, sparse is $96, $9A, $B2 and $A6, and
    //  random has most of the 64 disk bytes.
    static void  AssertPatternBytes (Byte pattern)
    {
        ProgramRig                      rig (std::vector<Byte> {});
        std::vector<std::vector<Byte>>  fields;
        const std::set<Byte>            sparse          = { 0x96, 0x9A, 0xB2, 0xA6 };
        static constexpr int            kIdentityValues = 3;
        VerifyRun                       run;



        MountFixture (rig, kNormalFixture);
        RunVerify (rig, kPatternTrack, kPatternTrack, pattern, run);
        AssertEveryTrackPasses (run, kPatternTrack, kPatternTrack);

        ReadDataFields (rig, fields);

        for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
        {
            const std::vector<Byte> &  field    = fields[(size_t) sector];
            std::set<Byte>             distinct (field.begin(), field.end());



            Assert::AreEqual<size_t> ((size_t) DiskFieldFormat::kBodyLength62, field.size(), std::format (L"pattern {} sector {}: its data field", pattern, sector).c_str());

            Assert::AreEqual<int> (DiskFieldFormat::TranslateValue (DiskFieldKind::Sixteen, (Byte) kPatternTrack), field[0], std::format (L"pattern {} sector {}: the track", pattern, sector).c_str());
            Assert::AreEqual<int> (DiskFieldFormat::TranslateValue (DiskFieldKind::Sixteen, (Byte) sector),        field[1], std::format (L"pattern {} sector {}: the sector", pattern, sector).c_str());

            switch (pattern)
            {
            case kPatternDense:
                Assert::IsTrue (std::all_of (field.begin() + kIdentityValues, field.end() - 1, [] (Byte b) { return b == 0xFF; }), std::format (L"dense sector {}", sector).c_str());
                break;

            case kPatternSparse:
                Assert::IsTrue (std::all_of (field.begin() + kIdentityValues, field.end() - 1, [&sparse] (Byte b) { return sparse.contains (b); }), std::format (L"sparse sector {}", sector).c_str());
                break;

            case kPatternRandom:
                Assert::IsTrue (distinct.size() >= 48, std::format (L"random sector {}: {} distinct bytes", sector, distinct.size()).c_str());
                break;

            default:
                break;
            }
        }
    }


    TEST_METHOD (Verify_TrackIdentityPattern_WritesItsDiskBytes_AndReadsBack)
    {
        AssertPatternBytes (kPatternIdentity);
    }


    TEST_METHOD (Verify_DensePattern_WritesItsDiskBytes_AndReadsBack)
    {
        AssertPatternBytes (kPatternDense);
    }


    TEST_METHOD (Verify_SparsePattern_WritesItsDiskBytes_AndReadsBack)
    {
        AssertPatternBytes (kPatternSparse);
    }


    TEST_METHOD (Verify_RandomPattern_WritesItsDiskBytes_AndReadsBack)
    {
        AssertPatternBytes (kPatternRandom);
    }


    TEST_METHOD (Verify_NeighborCheck_PassesOnACleanDisk)
    {
        ProgramRig  rig (std::vector<Byte> {});
        VerifyRun   run;



        MountFixture (rig, kNormalFixture);
        RunVerify (rig, 0, 4, kPatternRandom | kNeighborCheck, run);

        AssertEveryTrackPasses (run, 0, 4);
    }


    //  A data field changed on the disk just before the read after the
    //  neighbor's write. One put back before the first retry is a misread, and
    //  one that stays is damage.
    TEST_METHOD (Verify_NeighborCheck_RetriesAFailedRead)
    {
        AssertNeighborResult (true,  VerifyResult::NeighborMisread);
        AssertNeighborResult (false, VerifyResult::NeighborDamage);
    }


    //  Passes after the first rewrite each data field in place, so every
    //  address field stays at its bit offset and every data field within a
    //  few bits of it.
    TEST_METHOD (Verify_InPlacePasses_KeepEachSectorsBitOffset)
    {
        ProgramRig  rig (std::vector<Byte> {});
        DiskId      id    = MakeTestId (1);
        FieldCells  address1;
        FieldCells  data1;
        FieldCells  address;
        FieldCells  data;
        int64_t     cells = 0;



        MountFixture (rig, kNormalFixture);
        cells = (int64_t) rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->GetTrackBitCount (kIdTrack);

        for (int pass = 1; pass <= 3; pass++)
        {
            VerifyRun  run;



            RunVerifyRequest (rig, MakeIdRequest (pass, pass == 1 ? 0 : TrackVerifyTest::kFlagInPlace, id), pass > 1, run);
            AssertEveryTrackPasses (run, kIdTrack, kIdTrack);

            ReadFieldCells (rig, kIdTrack, address, data);

            if (pass == 1)
            {
                address1 = address;
                data1    = data;
                continue;
            }

            for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
            {
                Assert::IsTrue (address1[sector] >= 0 && data[sector] >= 0, std::format (L"pass {} sector {} is found", pass, sector).c_str());
                Assert::AreEqual (address1[sector], address[sector], std::format (L"pass {} sector {}: the address field", pass, sector).c_str());
                Assert::IsTrue (GetCellDistance (data1[sector], data[sector], cells) <= kInPlaceSlack,
                                std::format (L"pass {} sector {}: the data field moved {} cells", pass, sector, GetCellDistance (data1[sector], data[sector], cells)).c_str());
            }
        }
    }


    //  The data field `sector` of the track was written at `cells` cells
    //  from its address field, from the format's or the rewrite's gap.
    static void  AssertDataFieldGaps (const FieldCells & address, const FieldCells & data, int64_t cells, int minCells, int maxCells, const wchar_t * what)
    {
        for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
        {
            int64_t  gap = GetCellsAfter (address[sector], data[sector], cells);



            Assert::IsTrue (address[sector] >= 0 && data[sector] >= 0, std::format (L"{}: sector {} is found", what, sector).c_str());
            Assert::IsTrue (gap >= minCells && gap <= maxCells, std::format (L"{}: sector {}'s data field is {} cells after its address field", what, sector, gap).c_str());
        }
    }


    //  Three passes are a format, a format half a sector later, and a
    //  rewrite in place. The rewrite writes 5 self-sync bytes and puts the
    //  data field a few cells before the format's place, so the format's gap
    //  has room for them.
    TEST_METHOD (Verify_ThreePasses_PassEverySector_AndWriteTheDataFieldsInTheirGaps)
    {
        static constexpr int  kPasses    = 3;
        static constexpr int  kLastOfRun = 1;

        ProgramRig         rig (std::vector<Byte> {});
        DiskId             id    = MakeTestId (8);
        FieldCells         address;
        FieldCells         data;
        std::vector<Byte>  request;
        int64_t            cells = 0;



        MountFixture (rig, kNormalFixture);
        cells = (int64_t) rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->GetTrackBitCount (kIdTrack);

        for (int pass = 1; pass <= kPasses; pass++)
        {
            const Byte  flags     = TrackVerifyTest::GetPassFlags (pass, kPasses);
            const bool  isInPlace = (flags & TrackVerifyTest::kFlagInPlace) != 0;
            VerifyRun   run;



            Assert::AreEqual<bool> (pass == kPasses, isInPlace, L"only the last pass is in place");

            TrackVerifyTest::BuildRequest (1, kIdTrack, kLastOfRun, pass, kPatternRandom, flags, id, request);
            RunVerifyRequest (rig, request, pass > 1, run);
            AssertEveryTrackPasses (run, kIdTrack, kLastOfRun);

            ReadFieldCells (rig, kIdTrack, address, data);
            AssertDataFieldGaps (address, data, cells, isInPlace ? kMinInPlaceCells : kFormatDataCells, isInPlace ? kMaxInPlaceCells : kFormatDataCells,
                                 std::format (L"pass {}", pass).c_str());

            for (int sector = 1; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
            {
                Assert::AreEqual<int64_t> (kSectorCells, GetCellsAfter (address[sector - 1], address[sector], cells), std::format (L"pass {}: sector {} after the one before", pass, sector).c_str());
            }
        }
    }


    //  A marker is put in the gap before each address field, 400 cycles
    //  ahead of it. A rewrite in place that ends in time doesn't write over
    //  it, so the address field after it has whole self-sync bytes before it.
    TEST_METHOD (Verify_InPlacePass_EndsItsWriteWellBeforeTheNextAddressField)
    {
        static constexpr Byte    kMarker      = 0x99;   // not in any framing of self-sync bytes
        static constexpr int     kMarkerCells = 100;
        static constexpr size_t  kBitsPerByte = 8;

        ProgramRig   rig (std::vector<Byte> {});
        DiskId       id    = MakeTestId (9);
        FieldCells   address;
        FieldCells   data;
        VerifyRun    format;
        VerifyRun    inPlace;
        DiskImage  * image = nullptr;
        int64_t      cells = 0;



        MountFixture (rig, kNormalFixture);
        image = rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0);
        cells = (int64_t) image->GetTrackBitCount (kIdTrack);

        RunVerifyRequest (rig, MakeIdRequest (1, 0, id), false, format);
        AssertEveryTrackPasses (format, kIdTrack, kIdTrack);
        ReadFieldCells (rig, kIdTrack, address, data);

        auto  getMarkerBit = [&] (int sector, size_t bit)
        {
            return (size_t) GetCellsAfter (kMarkerCells, address[sector] + (int64_t) bit, cells);
        };

        for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
        {
            Assert::IsTrue (address[sector] >= 0, std::format (L"sector {} is found", sector).c_str());

            for (size_t bit = 0; bit < kBitsPerByte; bit++)
            {
                size_t  at    = getMarkerBit (sector, bit);
                Byte    mask  = (Byte) (0x80 >> (at % kBitsPerByte));
                Byte  & value = image->GetTrackBitsForWrite (kIdTrack)[at / kBitsPerByte];



                value = (Byte) ((kMarker & (0x80 >> bit)) != 0 ? value | mask : value & ~mask);
            }
        }

        RunVerifyRequest (rig, MakeIdRequest (2, TrackVerifyTest::kFlagInPlace, id), true, inPlace);
        AssertEveryTrackPasses (inPlace, kIdTrack, kIdTrack);

        for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
        {
            int  marker = 0;



            for (size_t bit = 0; bit < kBitsPerByte; bit++)
            {
                size_t  at = getMarkerBit (sector, bit);



                marker = marker * 2 + ((image->GetTrackBitsForWrite (kIdTrack)[at / kBitsPerByte] >> (kBitsPerByte - 1 - at % kBitsPerByte)) & 1);
            }

            Assert::AreEqual<int> (kMarker, marker, std::format (L"the gap before sector {}", sector).c_str());
        }

        ReadFieldCells (rig, kIdTrack, address, data);
    }


    //  The midpoint pass formats the track again half a sector later, so
    //  every sector starts half a sector after the first pass's.
    TEST_METHOD (Verify_MidpointPass_MovesEachSectorHalfASector)
    {
        ProgramRig  rig (std::vector<Byte> {});
        DiskId      id    = MakeTestId (2);
        VerifyRun   first;
        VerifyRun   second;
        FieldCells  address1;
        FieldCells  address2;
        FieldCells  data;
        int64_t     cells = 0;
        int64_t     moved = 0;



        MountFixture (rig, kNormalFixture);
        cells = (int64_t) rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->GetTrackBitCount (kIdTrack);

        RunVerifyRequest (rig, MakeIdRequest (1, 0, id), false, first);
        AssertEveryTrackPasses (first, kIdTrack, kIdTrack);
        ReadFieldCells (rig, kIdTrack, address1, data);

        RunVerifyRequest (rig, MakeIdRequest (2, TrackVerifyTest::kFlagMidpoint, id), true, second);
        AssertEveryTrackPasses (second, kIdTrack, kIdTrack);
        ReadFieldCells (rig, kIdTrack, address2, data);

        for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
        {
            Assert::IsTrue (address1[sector] >= 0 && address2[sector] >= 0, std::format (L"sector {} is found", sector).c_str());

            moved = GetCellsAfter (address1[sector], address2[sector], cells);

            Assert::IsTrue (std::abs (moved - kHalfSectorCells) <= kHalfSectorSlack, std::format (L"sector {} moved {} cells", sector, moved).c_str());
        }
    }


    //  A later pass with a disk ID other than the one on the disk, or none,
    //  ends not checked with the Status write-protected and nothing written.
    //  The disk check that the page runs next lets the pass run.
    TEST_METHOD (Verify_LaterPass_WithAnotherOrNoDiskId_WritesNothing_UntilChecked)
    {
        ProgramRig         rig (std::vector<Byte> {});
        VerifyRun          first;
        VerifyRun          checked;
        std::vector<Byte>  before;
        std::vector<Byte>  after;
        std::vector<Byte>  noId  = MakeIdRequest (2, TrackVerifyTest::kFlagInPlace, MakeTestId (3));
        DiskImage        * image = nullptr;



        noId.resize (TrackVerifyTest::kRequestFlags);

        MountFixture (rig, kNormalFixture);
        image = rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0);

        RunVerifyRequest (rig, MakeIdRequest (1, 0, MakeTestId (3)), false, first);
        AssertEveryTrackPasses (first, kIdTrack, kIdTrack);

        AssertSucceeded (WozLoader::Serialize (*image, before));

        for (const std::vector<Byte> & request : { MakeIdRequest (2, TrackVerifyTest::kFlagInPlace, MakeTestId (4)), noId })
        {
            VerifyRun  refused;



            RunVerifyRequest (rig, request, true, refused);

            Assert::AreEqual<int> (CassoLinkHost::kErrorWriteProtected, refused.status.error, L"the Status is write-protected");
            Assert::IsTrue (refused.tracks.empty(), L"no track is tested");

            AssertSucceeded (WozLoader::Serialize (*image, after));
            Assert::IsTrue (before == after, L"nothing is written to the disk");
        }

        RunVerifyRequest (rig, MakeIdRequest (2, TrackVerifyTest::kFlagInPlace, MakeTestId (4)), false, checked);
        AssertEveryTrackPasses (checked, kIdTrack, kIdTrack);
    }


    //  A later pass with the disk ID the first pass wrote runs straight
    //  away, with no disk check.
    TEST_METHOD (Verify_LaterPass_WithTheDisksId_RunsWithoutACheck)
    {
        ProgramRig  rig (std::vector<Byte> {});
        DiskId      id = MakeTestId (5);
        VerifyRun   first;
        VerifyRun   second;



        MountFixture (rig, kNormalFixture);

        RunVerifyRequest (rig, MakeIdRequest (1, 0, id), false, first);
        AssertEveryTrackPasses (first, kIdTrack, kIdTrack);

        RunVerifyRequest (rig, MakeIdRequest (2, TrackVerifyTest::kFlagInPlace, id), true, second);
        AssertEveryTrackPasses (second, kIdTrack, kIdTrack);
    }


    //  As the two passes over the whole disk in ScenarioTests, on track 0,
    //  which has the ProDOS volume's directory and bit map and the disk ID.
    TEST_METHOD (Verify_TwoPassesAndLeaveProDosOnTrackZero_OpensAsAnEmptyVolume)
    {
        ProgramRig         rig (std::vector<Byte> {});
        DiskId             id      = MakeTestId (6);
        DiskId             read;
        VerifyRun          first;
        VerifyRun          second;
        VerifyRun          leave;
        std::vector<Byte>  request;
        std::vector<Byte>  image;
        std::vector<Byte>  sectors;
        VolumeListing      listing;



        MountFixture (rig, kNormalFixture);

        TrackVerifyTest::BuildRequest (1, kIdTrack, kIdTrack, 1, kPatternRandom | kNeighborCheck, TrackVerifyTest::GetPassFlags (1, 2), id, request);
        RunVerifyRequest (rig, request, false, first);
        AssertEveryTrackPasses (first, kIdTrack, kIdTrack);

        TrackVerifyTest::BuildRequest (1, kIdTrack, kIdTrack, 2, kPatternRandom | kNeighborCheck, TrackVerifyTest::GetPassFlags (2, 2), id, request);
        RunVerifyRequest (rig, request, true, second);
        AssertEveryTrackPasses (second, kIdTrack, kIdTrack);

        AssertSucceeded (TrackVerifyTest::BuildEmptyVolume (VerifyLeaveFormat::ProDos, "SCRATCH", 0, id, image));
        RunLeavePass (rig, 3, id, image, leave, kIdTrack, kIdTrack);
        AssertEveryTrackPasses (leave, kIdTrack, kIdTrack);

        ReadVolume (rig, sectors, read);
        Assert::IsTrue (read == id, L"the run's ID");

        AssertSucceeded (ProDosVolume (sectors).Enumerate (listing));
        Assert::AreEqual (std::string ("SCRATCH"), listing.volumeName);
        Assert::IsTrue (listing.entries.empty(), L"no files");
        Assert::IsTrue (listing.damage.empty(), L"a clean read");
    }


    //  A format pass, then a final pass that writes an empty DOS 3.3 data
    //  disk, on track 0 and the catalog's track, which Dos33Volume opens
    //  with the volume number and an empty catalog.
    static constexpr int  kCatalogTrack = 17;


    TEST_METHOD (Verify_LeaveDos33_OpensAsAnEmptyVolume)
    {
        ProgramRig         rig (std::vector<Byte> {});
        DiskId             id = MakeTestId (7);
        DiskId             read;
        VerifyRun          first;
        VerifyRun          leave;
        VerifyRun          catalog;
        std::vector<Byte>  request;
        std::vector<Byte>  image;
        std::vector<Byte>  sectors;
        VolumeListing      listing;



        MountFixture (rig, kNormalFixture);

        TrackVerifyTest::BuildRequest (1, kIdTrack, kIdTrack, 1, kPatternIdentity, 0, id, request);
        RunVerifyRequest (rig, request, false, first);
        AssertEveryTrackPasses (first, kIdTrack, kIdTrack);

        AssertSucceeded (TrackVerifyTest::BuildEmptyVolume (VerifyLeaveFormat::Dos33, "", kDos33Volume, id, image));
        RunLeavePass (rig, 2, id, image, leave, kIdTrack, kIdTrack);
        AssertEveryTrackPasses (leave, kIdTrack, kIdTrack);
        RunLeavePass (rig, 2, id, image, catalog, kCatalogTrack, kCatalogTrack);
        AssertEveryTrackPasses (catalog, kCatalogTrack, kCatalogTrack);

        ReadVolume (rig, sectors, read);
        Assert::IsTrue (read == id, L"the run's ID");

        AssertSucceeded (Dos33Volume (sectors).Enumerate (listing));
        Assert::AreEqual<int> (kDos33Volume, listing.volumeNumber);
        Assert::IsTrue (listing.entries.empty(), L"no files");
        Assert::IsTrue (listing.damage.empty(), L"a clean read");
    }


    TEST_METHOD (Verify_LineDrops_AppleFinishes_ResultsMatchOnReconnect)
    {
        ProgramRig  rig (std::vector<Byte> {});
        const Byte  request[] = { 1, 0, (Byte) kDropLastTrack, 1, kPatternIdentity };



        AssertDroppedRunMatches (rig, rig, CassoLinkCodec::kDriveTestVerify, request, kDropAfterTracks);
    }
};
