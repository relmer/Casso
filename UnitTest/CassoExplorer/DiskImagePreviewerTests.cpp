#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/PartitionCard.h"
#include "../EmuTests/SiderImageBuilder.h"
#include "BrowserPartsFixture.h"
#include "CassoExplorer/Browser/Preview/DiskImagePreviewer.h"
#include "CassoExplorer/Model/DiskMessageText.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "../FileTypes/Ultima1981DiskBuilder.h"
#include "../FileTypes/Ultima1DiskBuilder.h"
#include "../FileTypes/Ultima4DiskBuilder.h"
#include "../FileTypes/Ultima5DiskBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePreviewerTests
//
//  The preview of a disk image and of a file in one: partitions, WOZ details
//  and a file read from the image. The saved games are in
//  SavedGamePreviewTests.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskImagePreviewerTests)
{
public:

    static constexpr size_t  kDiskBytes = 143360;


    struct Rig
    {
        BrowserPartsFixture  fixture;
        DiskImagePreviewer   previewer { fixture.parts, fixture.previewParts };
    };


    //  A blank Pascal disk with one data file on it.
    static std::vector<Byte> MakeDisk (const char * name, const std::vector<Byte> & bytes)
    {
        std::vector<Byte>  disk (kDiskBytes, 0);
        std::vector<Byte>  next;
        FilePayload        payload;



        PascalVolume::WriteBlank ("DATA", PascalVolume::MakeDate (1981, 9, 1), disk);

        payload.bytes = bytes;
        payload.type  = PascalVolume::kKindData;

        AssertSucceeded (PascalVolume (disk).Write (FilePath::Parse (name), payload, next));

        return next;
    }


    TEST_METHOD (ImageOfPartitions_ListsEachPartition)
    {
        Rig                          rig;
        PartitionLayoutKind          layout = PartitionLayoutKind::None;
        std::vector<PartitionEntry>  entries;

        rig.fixture.Seed (PartitionCard::kCardName, PartitionCard::MakeCard());
        AssertSucceeded (rig.fixture.catalog.ListPartitions (PartitionCard::kCardPath, layout, entries));
        Assert::IsFalse (entries.empty(), L"The card has partitions to list");

        rig.previewer.PreviewImageCatalog (PartitionCard::kCardPath);

        const PreviewContent &  preview = rig.fixture.preview;

        Assert::IsTrue   (preview.kind == PreviewContent::Kind::Details);
        Assert::AreEqual (entries.size() + 1, preview.details.size(), L"The partition map and a line for each partition");
        Assert::AreEqual (std::wstring (L"Partition map"), preview.details[0].first);
    }


    //  Each line of a Sider drive's preview is labeled with its partition's
    //  operating system.
    TEST_METHOD (SiderDrive_ListsEachPartitionByItsOperatingSystem)
    {
        static constexpr const wchar_t *  kSiderPath = L"C:\\Disks\\sider.hdv";
        static constexpr const char *     kSiderName = "C:\\Disks\\sider.hdv";
        static constexpr size_t           kLines     = 34;

        Rig                rig;
        std::vector<Byte>  bytes;

        AssertSucceeded (SiderImageBuilder::Build (SiderImageBuilder::DefaultDrive(), bytes));

        rig.fixture.Seed (kSiderName, bytes);
        rig.previewer.PreviewImageCatalog (kSiderPath);

        const PreviewContent &  preview = rig.fixture.preview;

        Assert::IsTrue   (preview.kind == PreviewContent::Kind::Details);
        Assert::AreEqual (kLines, preview.details.size(), L"The partition map and a line for each partition");
        Assert::AreEqual (std::wstring (L"Sider"),   preview.details[0].second);
        Assert::AreEqual (std::wstring (L"DOS 3.3"), preview.details[1].first);
        Assert::AreEqual (std::wstring (L"Volume 1, ") + TextEncoding::NarrowToWide (PartitionAccess::FormatSize (kDiskBytes)), preview.details[1].second);
        Assert::AreEqual (std::wstring (L"Pascal"),  preview.details.back().first);
    }


    TEST_METHOD (ZeroFilledSiderSizedImage_PreviewsAsAnUnformattedSiderDrive)
    {
        static constexpr size_t  kSiderBytes = 20'054'016;

        Rig  rig;

        rig.fixture.Seed ("C:\\Disks\\blank.hdv", std::vector<Byte> (kSiderBytes, 0));
        rig.previewer.PreviewImageCatalog (L"C:\\Disks\\blank.hdv");

        Assert::IsTrue   (rig.fixture.preview.kind == PreviewContent::Kind::Error);
        Assert::AreEqual (std::wstring (L"Sider 20 MB (unformatted)"), rig.fixture.preview.message);
    }


    TEST_METHOD (ZeroFilledTenMegabyteSiderImage_PreviewsAsAnUnformattedTenMegabyteDrive)
    {
        static constexpr size_t  kSiderBytes = 10'027'008;

        Rig  rig;

        rig.fixture.Seed ("C:\\Disks\\blank10.hdv", std::vector<Byte> (kSiderBytes, 0));
        rig.previewer.PreviewImageCatalog (L"C:\\Disks\\blank10.hdv");

        Assert::IsTrue   (rig.fixture.preview.kind == PreviewContent::Kind::Error);
        Assert::AreEqual (std::wstring (L"Sider 10 MB (unformatted)"), rig.fixture.preview.message);
    }


    TEST_METHOD (DiskWithAFileSystem_PreviewsItsCatalogWithNoWozPath)
    {
        Rig  rig;

        rig.fixture.Seed ("C:\\Disks\\notes.dsk", MakeDisk ("NOTES.DATA", std::vector<Byte> (100, 1)));
        rig.previewer.PreviewImageCatalog (L"C:\\Disks\\notes.dsk");

        Assert::IsTrue (rig.fixture.preview.kind == PreviewContent::Kind::Catalog);
        Assert::IsTrue (rig.fixture.preview.wozPath.empty(), L"Only a WOZ image has one");
    }


    TEST_METHOD (CatalogOfAnImage_IsCachedForTheNextPreview)
    {
        Rig            rig;
        VolumeListing  listing;
        VolumeKind     kind = VolumeKind::Unknown;

        rig.fixture.Seed ("C:\\Disks\\notes.dsk", MakeDisk ("NOTES.DATA", std::vector<Byte> (100, 1)));
        Assert::IsFalse (rig.fixture.model.TryGetCachedCatalog (L"C:\\Disks\\notes.dsk", listing, kind));

        rig.previewer.PreviewImageCatalog (L"C:\\Disks\\notes.dsk");

        Assert::IsTrue (rig.fixture.model.TryGetCachedCatalog (L"C:\\Disks\\notes.dsk", listing, kind));
        Assert::IsTrue (kind == VolumeKind::Pascal);
    }


    TEST_METHOD (FileInAnImage_PreviewsItsContents)
    {
        Rig            rig;
        ImageContents  contents;

        rig.fixture.Seed ("C:\\Disks\\notes.dsk", MakeDisk ("NOTES.DATA", std::vector<Byte> (100, 1)));
        AssertSucceeded (rig.fixture.catalog.Describe (L"C:\\Disks\\notes.dsk", std::string(), contents));
        Assert::IsFalse (contents.listing.entries.empty());

        rig.previewer.PreviewEntry (L"C:\\Disks\\notes.dsk", "NOTES.DATA", contents.listing.entries[0], contents.kind);

        Assert::IsFalse (rig.fixture.preview.kind == PreviewContent::Kind::Error);
        Assert::IsTrue  (rig.fixture.preview.message.empty());
    }


    TEST_METHOD (FileInAnImageThatCannotBeRead_PreviewsAsAnError)
    {
        Rig        rig;
        FileEntry  entry;

        entry.name = "NOTES.DATA";

        rig.previewer.PreviewEntry (L"C:\\Disks\\missing.dsk", "NOTES.DATA", entry, VolumeKind::Pascal);

        Assert::IsTrue  (rig.fixture.preview.kind == PreviewContent::Kind::Error);
        Assert::IsFalse (rig.fixture.preview.message.empty(), L"The reason is given");
    }


    //  Previews one file of a disk image.
    static void PreviewFile (Rig & rig, const std::vector<Byte> & disk, const char * name)
    {
        ImageContents  contents;

        rig.fixture.Seed ("C:\\Disks\\save.dsk", disk);
        AssertSucceeded (rig.fixture.catalog.Describe (L"C:\\Disks\\save.dsk", std::string(), contents));

        for (const FileEntry & entry : contents.listing.entries)
        {
            if (entry.name == name)
            {
                rig.previewer.PreviewEntry (L"C:\\Disks\\save.dsk", name, entry, contents.kind);
                return;
            }
        }

        Assert::Fail (L"The disk doesn't have the file");
    }


    //  The text of a document, with its tables' records.
    static std::wstring GetText (const PreviewContent & preview)
    {
        std::wstring  text;

        for (const Paragraph & paragraph : FlattenRecordTables (preview.paragraphs))
        {
            for (const Run & run : paragraph.runs)
            {
                text += run.text;
            }

            text += L"\n";
        }

        return text;
    }


    static void AssertPreviewsLikeItsDisk (const char * name, const std::vector<Byte> & disk)
    {
        auto  file  = std::make_unique<Rig>();
        auto  whole = std::make_unique<Rig>();



        PreviewFile (*file, disk, name);
        whole->fixture.Seed ("C:\\Disks\\save.dsk", disk);
        whole->previewer.PreviewImageCatalog (L"C:\\Disks\\save.dsk");

        Assert::AreEqual ((int) PreviewContent::Kind::Document, (int) file->fixture.preview.kind);
        Assert::AreEqual ((int) PreviewContent::Kind::Document, (int) whole->fixture.preview.kind);
        Assert::AreEqual (GetText (whole->fixture.preview), GetText (file->fixture.preview));
        Assert::AreEqual (whole->fixture.preview.ultimaCharacters, file->fixture.preview.ultimaCharacters);
        Assert::AreEqual (std::wstring (L"C:\\Disks\\save.dsk"), file->fixture.preview.ultimaImage);
        Assert::IsFalse  (file->fixture.preview.hasSavedGame, L"A file has no catalog to change to");
    }


    TEST_METHOD (FileOfThe1981Ultima_PreviewsLikeItsDisk)     { AssertPreviewsLikeItsDisk ("NAME=CASSO", Ultima1981DiskBuilder::MakeDisk()); }
    TEST_METHOD (FileOfUltima1_PreviewsLikeItsDisk)           { AssertPreviewsLikeItsDisk ("U1.VARS",    Ultima1DiskBuilder::MakeDisk (Ultima1DiskBuilder::MakeVars())); }
    TEST_METHOD (RosterOfUltima4_PreviewsLikeItsDisk)         { AssertPreviewsLikeItsDisk ("ROST",       Ultima4DiskBuilder::MakeDisk()); }
    TEST_METHOD (PartyOfUltima4_PreviewsLikeItsDisk)          { AssertPreviewsLikeItsDisk ("PRTY",       Ultima4DiskBuilder::MakeDisk()); }
    TEST_METHOD (RosterOfUltima5_PreviewsLikeItsDisk)         { AssertPreviewsLikeItsDisk ("ROSTER",     Ultima5DiskBuilder::MakeDisk()); }
    TEST_METHOD (PartyOfUltima5_PreviewsLikeItsDisk)          { AssertPreviewsLikeItsDisk ("PRTY.DATA",  Ultima5DiskBuilder::MakeDisk()); }


    TEST_METHOD (FileOfAnUltimaSavedGame_CanBeViewedAsHex)
    {
        Rig  rig;



        rig.fixture.viewState.SetViewAs (ViewChoice::Hex);
        PreviewFile (rig, Ultima4DiskBuilder::MakeDisk(), "ROST");

        Assert::IsTrue   (rig.fixture.preview.kind == PreviewContent::Kind::Hex);
        Assert::IsTrue   (rig.fixture.preview.viewAs == ViewChoice::Hex);
        Assert::IsTrue   (rig.fixture.preview.ultimaCharacters <= 0, L"The characters can't be edited from there");
    }
};
