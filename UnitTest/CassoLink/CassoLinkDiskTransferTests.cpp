#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CassoLink/Session/CassoLinkDiskTransfer.h"
#include "CassoLink/Session/TrackMeasures.h"
#include "Devices/Disk/Inspector/DiskCopy.h"
#include "Machines/Apple2/Common/BlankDiskBuilder.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Machines/Apple2/Common/TrackLayoutWriter.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransferTests
//
//  Which reads measure their tracks, and the image built from a disk's
//  sectors, without a link.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkDiskTransferTests)
{
public:

    static std::vector<Byte>  MakeDisk()
    {
        std::vector<Byte>  disk (NibbleFormat::kImageByteSize, 0);

        for (size_t offset = 0; offset < disk.size(); offset++)
        {
            disk[offset] = (Byte) ((offset * 5 + offset / 256) & 0xFF);
        }

        return disk;
    }

    static std::vector<CassoLinkHost::TrackMeasure>  MakeMeasures()
    {
        std::vector<CassoLinkHost::TrackMeasure>  measures;

        for (int track = 0; track < NibbleFormat::kTrackCount; track++)
        {
            measures.push_back (CassoLinkHost::TrackMeasure { (Word) (track == 0 ? 0 : 1000 + track * 7), 6330, 254 });
        }

        return measures;
    }




    TEST_METHOD (OnlyAWoz_IsMeasured)
    {
        Assert::IsTrue  (CassoLinkDiskTransfer::IsMeasured (DiskFormat::Woz));
        Assert::IsFalse (CassoLinkDiskTransfer::IsMeasured (DiskFormat::Dsk));
        Assert::IsFalse (CassoLinkDiskTransfer::IsMeasured (DiskFormat::Do));
        Assert::IsFalse (CassoLinkDiskTransfer::IsMeasured (DiskFormat::Po));
        Assert::IsFalse (CassoLinkDiskTransfer::IsMeasured (DiskFormat::Nib));
    }




    TEST_METHOD (BuildImage_ToAWoz_IsBuiltToTheMeasuredLayouts)
    {
        std::vector<Byte>  disk     = MakeDisk();
        auto               measures = MakeMeasures();
        std::vector<Byte>  built;
        std::vector<Byte>  wrapped;

        AssertSucceeded (CassoLinkDiskTransfer::BuildImage ("out.woz", DiskFormat::Woz, disk, measures, TrackLayoutWriter::kDefaultBits, built));
        AssertSucceeded (BlankDiskBuilder::WrapInContainer (DiskFormat::Woz, 0, false, 0, disk, wrapped));

        Assert::IsTrue  (built.size() > 4 && memcmp (built.data(), "WOZ2", 4) == 0, L"a WOZ 2 image");
        Assert::IsFalse (built == wrapped, L"built to the measured layouts, not nibblized as a blank disk is");
    }




    TEST_METHOD (BuildImage_ToOtherFormats_WrapsTheSectors_AtThePathsTrackSize)
    {
        std::vector<Byte>  disk = MakeDisk();
        std::vector<Byte>  built;
        std::vector<Byte>  expected;

        AssertSucceeded (CassoLinkDiskTransfer::BuildImage ("out.po", DiskFormat::Po, disk, {}, 0, built));
        AssertSucceeded (BlankDiskBuilder::WrapInContainer (DiskFormat::Po, 0, false, 0, disk, expected));
        Assert::IsTrue  (built == expected, L"a .po is the wrapped sectors");

        AssertSucceeded (CassoLinkDiskTransfer::BuildImage ("out.nb2", DiskFormat::Nib, disk, {}, 0, built));
        Assert::AreEqual (NibbleImageCodec::kNb2ImageSize, built.size(), L"a .nb2 has .nb2's tracks");

        AssertSucceeded (CassoLinkDiskTransfer::BuildImage ("out.nib", DiskFormat::Nib, disk, {}, 0, built));
        Assert::AreEqual (NibbleImageCodec::kNibImageSize, built.size());
    }




    //  A raw capture has no catalog read, so from its first read the drive's
    //  title is the image file's name.
    TEST_METHOD (ARawCapture_TitlesItsDriveWithTheFileName_FromTheStart)
    {
        LinkOperation       operation;
        FullSendSnapshot    snapshot;

        operation.drive     = 1;
        operation.imagePath = "C:/Disks/Karateka side A.woz";
        operation.status    = std::make_shared<FullSendStatus> ([] () { return 0.0; }, [] () { return std::string(); });

        CassoLinkDiskTransfer::BeginStatus (operation, true);

        snapshot = operation.status->GetSnapshot();
        Assert::IsTrue   (snapshot.drives[0].state == FullSendDiskState::Capturing);
        Assert::AreEqual (std::string ("Karateka side A"), snapshot.drives[0].title);
    }



    TEST_METHOD (Automatic_ATrack0WithNoSectorRead_IsCapturedRaw)
    {
        std::vector<Byte>                  disk (NibbleFormat::kImageByteSize, 0);
        std::vector<std::pair<int, int>>   unreadable;
        FullSendProtectionChoices          none { false, false, false, false, false, false };

        for (int sector = 0; sector < NibbleFormat::kSectorsPerTrack; sector++)
        {
            unreadable.push_back ({ 0, sector });
        }

        Assert::IsTrue (CassoLinkDiskTransfer::IsAutomaticRaw (disk, unreadable, none));
    }




    TEST_METHOD (Automatic_WithNoSignChecked_IsASectorImage)
    {
        std::vector<Byte>          disk (NibbleFormat::kImageByteSize, 0);
        FullSendProtectionChoices  none { false, false, false, false, false, false };

        Assert::IsFalse (CassoLinkDiskTransfer::IsAutomaticRaw (disk, { { 5, 3 } }, none));
    }




    //  A custom boot disk, as the CassoLink disk is: no file system and a
    //  boot sector of no known loader.
    static std::vector<Byte> MakeCustomBootDisk()
    {
        std::vector<Byte>  disk (NibbleFormat::kImageByteSize, 0x5A);

        disk[0] = 0x01;
        disk[1] = 0xA9;
        disk[2] = 0x60;

        return disk;
    }




    //  One unreadable sector is enough for a raw capture. With that
    //  condition off, a few are damage, and a custom boot disk's missing file
    //  system and unknown loader don't make it copy-protected.
    TEST_METHOD (Automatic_ADiskWithABadSector_IsCapturedRaw_UnlessTheConditionIsOff)
    {
        FullSendProtectionChoices  choices;

        Assert::IsTrue (CassoLinkDiskTransfer::IsAutomaticRaw (MakeCustomBootDisk(), { { 29, 7 } }, choices));

        choices.readErrors = false;
        Assert::IsFalse (CassoLinkDiskTransfer::IsAutomaticRaw (MakeCustomBootDisk(), { { 29, 7 }, { 30, 13 }, { 32, 9 }, { 34, 8 } }, choices));
    }




    TEST_METHOD (Automatic_ACustomBootDiskReadCleanly_IsCapturedRaw)
    {
        FullSendProtectionChoices  defaults;

        Assert::IsTrue (CassoLinkDiskTransfer::IsAutomaticRaw (MakeCustomBootDisk(), {}, defaults));
    }




    TEST_METHOD (Automatic_ACustomBootDiskWithATrackOfNoSectors_IsCapturedRaw)
    {
        FullSendProtectionChoices          defaults;
        std::vector<std::pair<int, int>>   unreadable;

        for (int sector = 0; sector < NibbleFormat::kSectorsPerTrack; sector++)
        {
            unreadable.push_back ({ 20, sector });
        }

        Assert::IsTrue (CassoLinkDiskTransfer::IsAutomaticRaw (MakeCustomBootDisk(), unreadable, defaults));
    }




    static std::string  FindMeta (const std::vector<Byte> & woz, const std::string & key)
    {
        WozLoader::Description  description;



        WozLoader::Describe (woz, description);

        for (const WozLoader::MetaField & field : description.meta)
        {
            if (field.key == key)
            {
                return field.value;
            }
        }

        return {};
    }




    TEST_METHOD (AddUnreadableMeta_PutsTheListsInAWozsMeta)
    {
        std::vector<Byte>  woz;
        std::vector<Byte>  dsk;



        AssertSucceeded (CassoLinkDiskTransfer::BuildImage ("out.woz", DiskFormat::Woz, MakeDisk(), MakeMeasures(), TrackLayoutWriter::kDefaultBits, woz));
        AssertSucceeded (CassoLinkDiskTransfer::AddUnreadableMeta (woz, { { 26, 4 }, { 3, 15 } }, { { 5, 2, 'U' }, { 6, 1, 'R' } }));

        Assert::AreEqual (std::string ("3.15|26.4"), FindMeta (woz, DiskCopy::kUnreadableKey));
        Assert::AreEqual (std::string ("5.2"),       FindMeta (woz, DiskCopy::kUnconfirmedKey), L"a recovered sector isn't listed");

        dsk = MakeDisk();
        AssertSucceeded (CassoLinkDiskTransfer::AddUnreadableMeta (dsk, { { 1, 1 } }));
        Assert::IsTrue  (dsk == MakeDisk(), L"bytes that aren't a WOZ are left alone");
    }




    TEST_METHOD (ParseSectorList_ReadsTrackDotSectorEntries)
    {
        std::vector<std::pair<int, int>>  sectors;



        DiskCopy::ParseSectorList ("3.15|26.4|junk|", sectors);

        Assert::AreEqual (size_t (2), sectors.size());
        Assert::IsTrue   (sectors[0] == std::make_pair (3, 15));
        Assert::IsTrue   (sectors[1] == std::make_pair (26, 4));
    }




    TEST_METHOD (ParseSectorListFile_ReadsTheFileBesideTheImage)
    {
        std::vector<std::pair<int, int>>  unreadable;
        std::vector<std::pair<int, int>>  unconfirmed;
        std::string                       text = CassoLinkDiskTransfer::FormatUnreadableList ({ { 26, 4 } }, { { 5, 2, 'U' }, { 6, 1, 'R' } });



        DiskCopy::ParseSectorListFile (text, unreadable, unconfirmed);

        Assert::AreEqual (size_t (1), unreadable.size());
        Assert::IsTrue   (unreadable[0] == std::make_pair (26, 4));
        Assert::AreEqual (size_t (1), unconfirmed.size());
        Assert::IsTrue   (unconfirmed[0] == std::make_pair (5, 2));
    }
};
