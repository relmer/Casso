#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "CassoLink/Diagnostics/DiskCheck.h"
#include "Devices/Disk/FilePath.h"
#include "Machines/Apple2/Common/CpmVolume.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/SectorInterleave.h"
#include "Machines/Apple2/Common/VolumeTypes.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheckTests
//
//  The disk check's classification, from replies built in memory. A disk
//  image is made with the volume writers, then cut down to what the Apple
//  sends: the address field counts and the sectors of tracks 0, 1, 2, 3, and
//  17, in physical order.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskCheckTests)
{
public:

    static constexpr int  kSectorBytes = DiskCheckReply::kSectorBytes;
    static constexpr int  kSectors     = DiskCheckReply::kSectorsPerTrack;
    static constexpr int  kCatalogType = 0x04;



    static std::vector<Byte> MakeBlankImage()
    {
        return std::vector<Byte> (NibbleFormat::kImageByteSize, 0);
    }



    static std::vector<Byte> MakeDos33Image (const std::vector<std::string> & files)
    {
        std::vector<Byte>  image = MakeBlankImage();
        std::vector<Byte>  next;
        FilePayload        payload;

        AssertSucceeded (Dos33Skeleton::Write (image, NibbleFormat::kDefaultVolume));

        payload.bytes          = { 1, 2, 3, 4 };
        payload.type           = (Byte) kCatalogType;
        payload.loadAddress    = 0x0800;
        payload.hasLoadAddress = true;

        for (const std::string & name : files)
        {
            Dos33Volume  volume (image);

            AssertSucceeded (volume.Write (FilePath::FromName (name), payload, next));

            image = next;
        }

        return image;
    }



    static std::vector<Byte> MakeProDosImage (const std::string & volumeName, const std::vector<std::string> & files)
    {
        std::vector<Byte>  image    = MakeBlankImage();
        std::vector<Byte>  contents = { 1, 2, 3, 4 };

        AssertSucceeded (ProDosSkeleton::Write (image, volumeName));

        for (const std::string & name : files)
        {
            AssertSucceeded (ProDosFileWriter::WriteFile (image, name, 0x06, 0x0800, contents));
        }

        return image;
    }



    static std::vector<Byte> MakePascalImage (const std::string & volumeName)
    {
        std::vector<Byte>  image = MakeBlankImage();

        PascalVolume::WriteBlank (volumeName, PascalVolume::MakeDate (2026, 12, 13), image);

        return image;
    }



    static std::vector<Byte> MakeCpmImage()
    {
        std::vector<Byte>  image = MakeBlankImage();

        CpmVolume::WriteBlank (image);

        return image;
    }



    //  The reply for a disk whose 16-sector fields read on every track, with
    //  the sectors of the five tracks the Apple sends.
    static DiskCheckReply MakeReply (const std::vector<Byte> & image)
    {
        static constexpr int  kSentTracks[] = { 0, 1, 2, 3, 17 };

        DiskCheckReply  reply;

        reply.fields16.fill (kSectors);

        for (int track : kSentTracks)
        {
            DiskCheckSectorTrack  sectorTrack;

            sectorTrack.track    = track;
            sectorTrack.readMask = (Word) ((1u << kSectors) - 1);
            sectorTrack.bytes.resize ((size_t) kSectors * kSectorBytes);

            for (int physical = 0; physical < kSectors; physical++)
            {
                int     fileIndex = SectorInterleave::GetDosFileIndexForPhysicalSector (physical);
                size_t  from      = ((size_t) track * kSectors + (size_t) fileIndex) * kSectorBytes;

                std::copy_n (image.begin() + (ptrdiff_t) from, kSectorBytes, sectorTrack.bytes.begin() + (ptrdiff_t) physical * kSectorBytes);
            }

            reply.sectorTracks.push_back (sectorTrack);
        }

        return reply;
    }



    static std::vector<std::string> MakeMasterFiles()
    {
        return { "HELLO", "APPLESOFT", "LOADER.OBJ0", "FPBASIC", "INTBASIC", "MASTER", "MASTER CREATE",
                 "COPY", "COPYA", "CHAIN", "RENUMBER", "FILEM", "FID", "CONVERT13", "MUFFIN" };
    }



    TEST_METHOD (AReplyWithNoAddressFieldsIsBlank)
    {
        DiskCheckReply   reply;
        DiskCheckResult  result = DiskCheck::Classify (reply);

        Assert::IsTrue (result.IsBlank(), L"no address field on any track is a blank disk");
        Assert::IsTrue (result.format == DiskCheckFormat::None, L"a blank disk has no format");
        Assert::IsFalse (result.isWriteProtected);
    }



    TEST_METHOD (ADosThreeThreeDiskIsDataWithItsVolumeNumber)
    {
        DiskCheckResult  result = DiskCheck::Classify (MakeReply (MakeDos33Image ({ "HELLO", "GAME" })));

        Assert::IsTrue (result.HasData());
        Assert::IsTrue (result.format == DiskCheckFormat::Dos33);
        Assert::IsTrue (result.hasVolumeNumber);
        Assert::AreEqual ((int) NibbleFormat::kDefaultVolume, result.volumeNumber);
        Assert::IsTrue (result.blockedDisk == DiskCheckBlocked::None);
    }



    TEST_METHOD (AnEmptyDosThreeThreeDiskIsData)
    {
        DiskCheckResult  result = DiskCheck::Classify (MakeReply (MakeDos33Image ({})));

        Assert::IsTrue (result.HasData(), L"a disk with no files has data to erase all the same");
        Assert::IsTrue (result.format == DiskCheckFormat::Dos33);
    }



    TEST_METHOD (AProDosDiskIsDataWithItsVolumeName)
    {
        DiskCheckResult  result = DiskCheck::Classify (MakeReply (MakeProDosImage ("WORK", { "NOTES" })));

        Assert::IsTrue (result.HasData());
        Assert::IsTrue (result.format == DiskCheckFormat::ProDos);
        Assert::IsTrue (result.hasVolumeName);
        Assert::AreEqual (std::string ("WORK"), result.volumeName);
    }



    TEST_METHOD (ABlankProDosVolumeIsData)
    {
        DiskCheckResult  result = DiskCheck::Classify (MakeReply (MakeProDosImage ("EMPTY", {})));

        Assert::IsTrue (result.HasData(), L"a formatted volume with no files is not a blank disk");
        Assert::IsTrue (result.format == DiskCheckFormat::ProDos);
    }



    TEST_METHOD (APascalDiskIsDataWithItsVolumeName)
    {
        DiskCheckResult  result = DiskCheck::Classify (MakeReply (MakePascalImage ("PASDISK")));

        Assert::IsTrue (result.HasData());
        Assert::IsTrue (result.format == DiskCheckFormat::Pascal);
        Assert::IsTrue (result.hasVolumeName);
        Assert::AreEqual (std::string ("PASDISK"), result.volumeName);
    }



    TEST_METHOD (ACpmDiskIsData)
    {
        DiskCheckResult  result = DiskCheck::Classify (MakeReply (MakeCpmImage()));

        Assert::IsTrue (result.HasData());
        Assert::IsTrue (result.format == DiskCheckFormat::Cpm, L"the CP/M directory is on track 3");
        Assert::IsFalse (result.hasVolumeName);
    }



    TEST_METHOD (ADiskOfAnUnrecognizedFormatIsDataOfUnknownFormat)
    {
        DiskCheckReply   reply  = MakeReply (MakeBlankImage());
        DiskCheckResult  result = DiskCheck::Classify (reply);

        Assert::IsTrue (result.HasData(), L"address fields are data whatever the sectors contain");
        Assert::IsTrue (result.format == DiskCheckFormat::Unknown);
    }



    TEST_METHOD (ADiskWithAddressFieldsAndNoSectorsIsDataOfUnknownFormat)
    {
        DiskCheckReply   reply;
        DiskCheckResult  result;

        reply.fields16[20] = 16;
        result = DiskCheck::Classify (reply);

        Assert::IsTrue (result.HasData());
        Assert::IsTrue (result.format == DiskCheckFormat::Unknown);
    }



    TEST_METHOD (AThirteenSectorDiskIsDosThreeTwoData)
    {
        DiskCheckReply   reply;
        DiskCheckResult  result;

        reply.fields13.fill (13);
        result = DiskCheck::Classify (reply);

        Assert::IsTrue (result.HasData());
        Assert::IsTrue (result.format == DiskCheckFormat::Dos32);
        Assert::IsFalse (result.hasVolumeName);
    }



    TEST_METHOD (AThirteenSectorDiskWithOneReadableTrackIsData)
    {
        DiskCheckReply   reply;
        DiskCheckResult  result;

        reply.fields13[0] = 13;
        result = DiskCheck::Classify (reply);

        Assert::IsTrue (result.HasData());
        Assert::IsTrue (result.format == DiskCheckFormat::Dos32);
    }



    TEST_METHOD (DataOnTheLastTrackAloneIsData)
    {
        DiskCheckReply  reply;

        reply.fields16[DiskCheckReply::kTrackCount - 1] = 1;

        Assert::IsTrue (DiskCheck::Classify (reply).HasData(), L"one address field on track 34 is enough");
    }



    TEST_METHOD (DataOnTheFirstTrackAloneIsData)
    {
        DiskCheckReply  reply;

        reply.fields16[0] = 3;

        Assert::IsTrue (DiskCheck::Classify (reply).HasData());
    }



    TEST_METHOD (ADiskThatSentOnlySomeSectorsOfTheDirectoryIsStillClassified)
    {
        DiskCheckReply   reply  = MakeReply (MakeProDosImage ("PARTIAL", {}));
        DiskCheckResult  result;

        for (DiskCheckSectorTrack & sectorTrack : reply.sectorTracks)
        {
            if (sectorTrack.track == 17)
            {
                sectorTrack.readMask = 0;
            }
        }

        result = DiskCheck::Classify (reply);

        Assert::IsTrue (result.format == DiskCheckFormat::ProDos, L"a ProDOS directory is on track 0");
        Assert::AreEqual (std::string ("PARTIAL"), result.volumeName);
    }



    TEST_METHOD (TheCassoLinkDiskIsBlocked)
    {
        DiskCheckResult  result = DiskCheck::Classify (MakeReply (MakeProDosImage ("CASSOLINK", { "PRODOS", "CASSOLINK", "STARTUP" })));

        Assert::IsTrue (result.IsBlocked());
        Assert::IsTrue (result.blockedDisk == DiskCheckBlocked::CassoLink);
    }



    TEST_METHOD (AProDosVolumeCalledCassoLinkWithoutTheInstallerIsData)
    {
        DiskCheckResult  result = DiskCheck::Classify (MakeReply (MakeProDosImage ("CASSOLINK", { "NOTES" })));

        Assert::IsTrue (result.HasData());
        Assert::IsTrue (result.blockedDisk == DiskCheckBlocked::None);
    }



    TEST_METHOD (TheDosThreeThreeSystemMasterIsBlockedByItsCatalog)
    {
        DiskCheckResult  result = DiskCheck::Classify (MakeReply (MakeDos33Image (MakeMasterFiles())));

        Assert::IsTrue (result.IsBlocked());
        Assert::IsTrue (result.blockedDisk == DiskCheckBlocked::Dos33SystemMaster);
        Assert::IsTrue (result.format == DiskCheckFormat::Dos33);
    }



    TEST_METHOD (ACopyOfTheSystemMasterWithAnotherVolumeNumberIsBlocked)
    {
        std::vector<Byte>  image = MakeDos33Image (MakeMasterFiles());

        image[Dos33Skeleton::GetSectorOffset (Dos33Skeleton::kVtocTrack, 0) + Dos33Skeleton::kVtocOffVolumeNumber] = 1;

        Assert::IsTrue (DiskCheck::Classify (MakeReply (image)).blockedDisk == DiskCheckBlocked::Dos33SystemMaster);
    }



    TEST_METHOD (ADosThreeThreeDiskWithAFewUtilitiesIsNotTheSystemMaster)
    {
        DiskCheckResult  result = DiskCheck::Classify (MakeReply (MakeDos33Image ({ "HELLO", "APPLESOFT", "COPYA", "FID" })));

        Assert::IsTrue (result.HasData());
        Assert::IsTrue (result.blockedDisk == DiskCheckBlocked::None);
    }



    TEST_METHOD (TheProDosUsersDiskIsBlockedByVolumeNameAndFiles)
    {
        DiskCheckResult  result = DiskCheck::Classify (MakeReply (MakeProDosImage ("USERS.DISK", { "PRODOS", "FILER", "CONVERT", "MOIRE" })));

        Assert::IsTrue (result.IsBlocked());
        Assert::IsTrue (result.blockedDisk == DiskCheckBlocked::ProDosUsersDisk);
        Assert::AreEqual (std::string ("USERS.DISK"), result.volumeName);
    }



    TEST_METHOD (AProDosVolumeCalledUsersDiskWithOtherFilesIsData)
    {
        DiskCheckResult  result = DiskCheck::Classify (MakeReply (MakeProDosImage ("USERS.DISK", { "NOTES" })));

        Assert::IsTrue (result.HasData());
        Assert::IsTrue (result.blockedDisk == DiskCheckBlocked::None);
    }



    TEST_METHOD (AWriteProtectedBlankDiskIsStillBlankAndProtected)
    {
        DiskCheckReply   reply;
        DiskCheckResult  result;

        reply.isWriteProtected = true;
        result = DiskCheck::Classify (reply);

        Assert::IsTrue (result.IsBlank());
        Assert::IsTrue (result.isWriteProtected);
    }



    TEST_METHOD (AWriteProtectedDataDiskIsDataAndProtected)
    {
        DiskCheckReply   reply  = MakeReply (MakeProDosImage ("WORK", {}));
        DiskCheckResult  result;

        reply.isWriteProtected = true;
        result = DiskCheck::Classify (reply);

        Assert::IsTrue (result.HasData());
        Assert::IsTrue (result.isWriteProtected);
    }



    TEST_METHOD (AWriteProtectedBlockedDiskIsBlockedAndProtected)
    {
        DiskCheckReply   reply  = MakeReply (MakeDos33Image (MakeMasterFiles()));
        DiskCheckResult  result;

        reply.isWriteProtected = true;
        result = DiskCheck::Classify (reply);

        Assert::IsTrue (result.IsBlocked());
        Assert::IsTrue (result.isWriteProtected);
    }



    TEST_METHOD (ASectorTrackShorterThanATrackIsIgnored)
    {
        DiskCheckReply   reply  = MakeReply (MakeProDosImage ("WORK", {}));
        DiskCheckResult  result;

        reply.sectorTracks[0].bytes.resize (kSectorBytes);
        result = DiskCheck::Classify (reply);

        Assert::IsTrue (result.HasData());
        Assert::IsTrue (result.format == DiskCheckFormat::Unknown, L"the directory track is missing, so the format is unknown");
    }



    TEST_METHOD (TheImageHasEachPhysicalSectorAtItsLogicalPosition)
    {
        std::vector<Byte>  source = MakeProDosImage ("WORK", { "NOTES" });
        std::vector<Byte>  image;

        DiskCheck::BuildImage (MakeReply (source), image);

        Assert::AreEqual ((size_t) NibbleFormat::kImageByteSize, image.size());

        for (size_t i = 0; i < (size_t) kSectors * kSectorBytes; i++)
        {
            Assert::AreEqual ((int) source[i], (int) image[i], L"track 0 comes back as it went in");
        }

        Assert::AreEqual (0, (int) image[(size_t) 10 * kSectors * kSectorBytes], L"a track that was not sent is zeros");
    }



    TEST_METHOD (TheBlockedMessagesIndicateWhichDisk)
    {
        Assert::IsTrue (DiskCheck::GetBlockedMessage (DiskCheckBlocked::CassoLink).starts_with ("This is the CassoLink disk."));
        Assert::IsTrue (DiskCheck::GetBlockedMessage (DiskCheckBlocked::Dos33SystemMaster).starts_with ("This is the DOS 3.3 System Master."));
        Assert::IsTrue (DiskCheck::GetBlockedMessage (DiskCheckBlocked::ProDosUsersDisk).starts_with ("This is the ProDOS User's Disk (/USERS.DISK)."));
        Assert::IsTrue (DiskCheck::GetBlockedMessage (DiskCheckBlocked::None).empty());
    }



    TEST_METHOD (TheConfirmationStatesTheFormatAndTheVolume)
    {
        Assert::AreEqual (std::string ("This disk has data: a ProDOS volume, /WORK. A test that writes will erase it. Erase the disk and continue?"),
                          DiskCheck::GetConfirmationText (DiskCheck::Classify (MakeReply (MakeProDosImage ("WORK", {})))));
        Assert::AreEqual (std::string ("This disk has data: an Apple Pascal volume, PASDISK:. A test that writes will erase it. Erase the disk and continue?"),
                          DiskCheck::GetConfirmationText (DiskCheck::Classify (MakeReply (MakePascalImage ("PASDISK")))));
        Assert::AreEqual (std::string ("This disk has data: a DOS 3.3 disk, volume 254. A test that writes will erase it. Erase the disk and continue?"),
                          DiskCheck::GetConfirmationText (DiskCheck::Classify (MakeReply (MakeDos33Image ({})))));
        Assert::AreEqual (std::string ("This disk has data: a CP/M disk. A test that writes will erase it. Erase the disk and continue?"),
                          DiskCheck::GetConfirmationText (DiskCheck::Classify (MakeReply (MakeCpmImage()))));
    }



    TEST_METHOD (TheConfirmationCoversThirteenSectorAndUnknownDisks)
    {
        DiskCheckReply  thirteen;
        DiskCheckReply  unknown;

        thirteen.fields13.fill (13);
        unknown.fields16[5] = 16;

        Assert::AreEqual (std::string ("This disk has data: a 13-sector DOS 3.2 disk. A test that writes will erase it. Erase the disk and continue?"),
                          DiskCheck::GetConfirmationText (DiskCheck::Classify (thirteen)));
        Assert::AreEqual (std::string ("This disk has data: a disk in a format Casso Explorer doesn't recognize. A test that writes will erase it. Erase the disk and continue?"),
                          DiskCheck::GetConfirmationText (DiskCheck::Classify (unknown)));
    }



    TEST_METHOD (AVolumeNameWithASpaceIsQuoted)
    {
        DiskCheckResult  result;

        result.diskClass     = DiskCheckClass::Data;
        result.format        = DiskCheckFormat::ProDos;
        result.volumeName    = "MY DISK";
        result.hasVolumeName = true;

        Assert::AreEqual (std::string ("This disk has data: a ProDOS volume, \"/MY DISK\". A test that writes will erase it. Erase the disk and continue?"),
                          DiskCheck::GetConfirmationText (result));
    }



    TEST_METHOD (ABlockedDiskHasNoConfirmation)
    {
        DiskCheckResult  blocked;

        blocked.diskClass = DiskCheckClass::Blocked;

        Assert::IsTrue (DiskCheck::GetConfirmationText (blocked).empty());
    }



    TEST_METHOD (AnUnreadableDisksConfirmationHasBothPossibilities)
    {
        Assert::AreEqual (std::string ("Casso Explorer can't read this disk. It may be unformatted or copy-protected. Erase the disk and continue?"),
                          DiskCheck::GetConfirmationText (DiskCheck::Classify (DiskCheckReply())));
    }



    TEST_METHOD (TheWriteProtectedMessageIndicatesTheTab)
    {
        Assert::AreEqual (std::string ("The disk is write-protected. Remove the write-protect tab to run a test that writes."),
                          DiskCheck::GetWriteProtectedMessage());
    }
};
