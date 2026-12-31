#include "Pch.h"

#include "../EhmTestHelper.h"
#include "FakeThumbnailFiles.h"
#include "CassoExplorer/Model/DiskImagePictures.h"
#include "DiskCheck/BootProbe.h"
#include "DiskCheck/ThumbnailStore.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailRecordTests
//
//  A record stored with no thumbnail, as for a disk the boot check didn't
//  test, in the cache and in the image file's streams, over files in memory.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ThumbnailRecordTests)
{
public:

    struct Rig
    {
        FakeThumbnailFiles     files;
        std::filesystem::path  image = L"C:\\disks\\apple3.dsk";

        Rig()
        {
            files.AddFile (image, std::vector<Byte> (4096, 0x3A));
        }

        static ThumbnailRecord  MakeNotTested()
        {
            ThumbnailRecord  record;

            record.verdict = "not-tested";
            record.reason  = "Apple IIgs not available";

            return record;
        }
    };

    //  The record is found with no thumbnail. The image's streams have the
    //  record and no picture, and a second find writes nothing.
    TEST_METHOD (ARecordWithNoThumbnail_IsFound_AndItsStreamsAreWrittenOnce)
    {
        Rig                rig;
        ThumbnailStore     store (L"C:\\cache", &rig.files);
        std::vector<Byte>  found;
        ThumbnailRecord    read;
        bool               isUserSet = true;



        AssertSucceeded (store.Store (rig.image, {}, Rig::MakeNotTested()));

        AssertSucceeded (store.Find (rig.image, found, read, isUserSet));
        Assert::IsTrue   (found.empty(), L"No thumbnail");
        Assert::AreEqual (std::string ("not-tested"), read.verdict);
        Assert::AreEqual (std::string ("Apple IIgs not available"), read.reason);
        Assert::IsFalse  (isUserSet);

        Assert::IsTrue  (rig.files.HasStream (rig.image, ThumbnailStore::kRecordStreamName), L"The record's stream");
        Assert::IsFalse (rig.files.HasStream (rig.image, ThumbnailStore::kStreamName),       L"No picture's stream");
        Assert::AreEqual (1, rig.files.streamWrites, L"The store wrote them");

        AssertSucceeded (store.Find (rig.image, found, read, isUserSet));
        Assert::AreEqual (1, rig.files.streamWrites, L"A second find doesn't write a stream");
    }

    //  Another PC's cache, or this one after the cache's files are lost,
    //  takes the record from the image's stream.
    TEST_METHOD (ARecordStream_IsTakenIntoAnotherCache)
    {
        Rig                rig;
        ThumbnailStore     first  (L"C:\\cache1", &rig.files);
        ThumbnailStore     second (L"C:\\cache2", &rig.files);
        std::vector<Byte>  found;
        ThumbnailRecord    read;
        bool               isUserSet = false;



        AssertSucceeded (first.Store (rig.image, {}, Rig::MakeNotTested()));

        AssertSucceeded (second.Find (rig.image, found, read, isUserSet));
        Assert::IsTrue   (found.empty());
        Assert::AreEqual (std::string ("not-tested"), read.verdict);
    }

    //  A record with no thumbnail replaces a booted thumbnail but not one
    //  the user set.
    TEST_METHOD (ARecordWithNoThumbnail_ReplacesTheBootedOne_AndKeepsTheUsers)
    {
        Rig                rig;
        ThumbnailStore     store   (L"C:\\cache", &rig.files);
        std::vector<Byte>  booted    = { 0x89, 'P', 'N', 'G', 1 };
        std::vector<Byte>  byUser    = { 0x89, 'P', 'N', 'G', 2 };
        std::vector<Byte>  found;
        ThumbnailRecord    read;
        bool               isUserSet = false;



        AssertSucceeded (store.Store (rig.image, booted, ThumbnailRecord()));
        AssertSucceeded (store.Store (rig.image, {}, Rig::MakeNotTested()));

        AssertSucceeded (store.Find (rig.image, found, read, isUserSet));
        Assert::IsTrue   (found.empty(), L"The booted thumbnail is gone");
        Assert::AreEqual (std::string ("not-tested"), read.verdict);
        Assert::IsFalse  (rig.files.HasStream (rig.image, ThumbnailStore::kStreamName), L"So is its stream");

        AssertSucceeded (store.SetByUser (rig.image, byUser));
        AssertSucceeded (store.Store (rig.image, {}, Rig::MakeNotTested()));

        AssertSucceeded (store.Find (rig.image, found, read, isUserSet));
        Assert::IsTrue (found == byUser, L"The user's thumbnail is found");
        Assert::IsTrue (isUserSet);
    }

    //  A record from an older boot check, with or without a thumbnail, isn't
    //  returned, so the image is checked again.
    TEST_METHOD (ARecordFromAnOlderBootCheck_IsCheckedAgain)
    {
        Rig                rig;
        ThumbnailStore     store (L"C:\\cache", &rig.files);
        std::vector<Byte>  png       = { 0x89, 'P', 'N', 'G', 3 };
        std::vector<Byte>  found;
        ThumbnailRecord    old       = Rig::MakeNotTested();
        ThumbnailRecord    read;
        bool               isUserSet = false;



        old.version = ThumbnailRecord::kVersionNoZ80s - 1;

        AssertSucceeded (store.Store (rig.image, png, old));
        AssertSucceeded (store.Find (rig.image, found, read, isUserSet));
        Assert::IsTrue (found.empty() && read.verdict.empty(), L"An older thumbnail");

        AssertSucceeded (store.Store (rig.image, {}, old));
        AssertSucceeded (store.Find (rig.image, found, read, isUserSet));
        Assert::IsTrue (found.empty() && read.verdict.empty(), L"An older record with no thumbnail");
    }

    //  The picture an earlier Casso saved for a disk with no boot code isn't
    //  returned, from the cache or a stream, so the disk is checked again, on
    //  the machine of the earlier check. A picture of a saved game is
    //  returned, and so is one for a disk whose boot code prints a message.
    TEST_METHOD (APictureOfADiskWithNoBootCode_IsCheckedAgain)
    {
        Rig                rig;
        ThumbnailStore     store   (L"C:\\cache",  &rig.files);
        ThumbnailStore     another (L"C:\\cache2", &rig.files);
        std::vector<Byte>  png       = { 0x89, 'P', 'N', 'G', 4 };
        std::vector<Byte>  found;
        ThumbnailRecord    record;
        ThumbnailRecord    read;
        bool               isUserSet = false;



        record.verdict = "not-bootable";
        record.machine = "Apple2c";
        record.reason  = BootProbe::kpszNoBootCode;

        AssertSucceeded (store.Store (rig.image, png, record));

        for (ThumbnailStore * each : { &store, &another })
        {
            AssertSucceeded (each->Find (rig.image, found, read, isUserSet));
            Assert::IsTrue   (found.empty() && read.verdict.empty(), L"An unwanted picture");
            Assert::AreEqual (std::string ("Apple2c"), read.machine);
        }

        AssertSucceeded (store.Store (rig.image, {}, record));
        AssertSucceeded (store.Find  (rig.image, found, read, isUserSet));
        Assert::IsTrue   (found.empty());
        Assert::AreEqual (std::string ("not-bootable"), read.verdict, L"The record alone is current");
        Assert::IsFalse  (rig.files.HasStream (rig.image, ThumbnailStore::kStreamName), L"The check removed the picture's stream");

        record.isSavedGame = true;
        AssertSucceeded (store.Store   (rig.image, png, record));
        AssertSucceeded (another.Find  (rig.image, found, read, isUserSet));
        Assert::IsTrue   (found == png && read.isSavedGame, L"A saved game's picture");

        record.isSavedGame = false;
        record.reason      = "The disk is a data disk. Its boot code prompts for another disk.";
        AssertSucceeded (store.Store (rig.image, png, record));
        AssertSucceeded (store.Find  (rig.image, found, read, isUserSet));
        Assert::IsTrue   (found == png, L"A message from the disk's boot code");
    }

    //  An earlier Casso with the same folder open writes its picture to the
    //  image's streams again. Find doesn't write over it, and the image isn't
    //  checked again.
    TEST_METHOD (AnUnwantedPictureInAStream_IsNotOverwrittenByAFind)
    {
        Rig                rig;
        ThumbnailStore     store   (L"C:\\cache",  &rig.files);
        ThumbnailStore     earlier (L"C:\\cache2", &rig.files);
        std::vector<Byte>  png       = { 0x89, 'P', 'N', 'G', 5 };
        std::vector<Byte>  found;
        ThumbnailRecord    record;
        ThumbnailRecord    read;
        bool               isUserSet = false;
        int                writes    = 0;



        record.verdict = "not-bootable";
        record.reason  = BootProbe::kpszNoBootSector;

        AssertSucceeded (store.Store   (rig.image, {},  record));
        AssertSucceeded (earlier.Store (rig.image, png, record));
        writes = rig.files.streamWrites;

        AssertSucceeded (store.Find (rig.image, found, read, isUserSet));
        Assert::IsTrue   (found.empty());
        Assert::AreEqual (std::string ("not-bootable"), read.verdict);
        Assert::AreEqual (writes, rig.files.streamWrites);
    }

    //  A disk with a record and no thumbnail has no picture in Casso
    //  Explorer, its result is the record's line, and it isn't queued for a
    //  check.
    TEST_METHOD (APictureForARecordWithNoThumbnail_IsTheResultAlone)
    {
        Rig                                   rig;
        ThumbnailStore                        store  (L"C:\\cache", &rig.files);
        int                                   queued = 0;
        DiskImagePictures                     pictures (store, [&queued] (const std::wstring &) { queued++; });
        std::shared_ptr<const DxuiIconImage>  picture;
        std::wstring                          result;



        AssertSucceeded (store.Store (rig.image, {}, Rig::MakeNotTested()));

        Assert::IsFalse  (pictures.Find (rig.image.wstring(), picture, result));
        Assert::IsTrue   (picture == nullptr);
        Assert::AreEqual (std::wstring (L"Not tested (Apple IIgs not available)."), result);
        Assert::IsTrue   (pictures.Load (rig.image.wstring(), 64) == nullptr);
        Assert::IsTrue   (pictures.IsChecked (rig.image.wstring()), L"A folder sweep passes over it");
        Assert::IsFalse  (pictures.HasThumbnail (rig.image.wstring()));
        Assert::AreEqual (0, queued, L"Not queued for a check");
    }
};
