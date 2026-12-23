#include "Pch.h"

#include "EhmTestHelper.h"
#include "CassoExplorer/Model/DiskImagePictures.h"
#include "DiskCheck/ThumbnailStore.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailRecordTests
//
//  A record stored with no thumbnail, as for a disk the boot check didn't
//  test, in the cache and in the image file's streams, over a folder of the
//  test's in the temporary folder.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ThumbnailRecordTests)
{
public:

    struct Rig
    {
        std::filesystem::path  root;
        std::filesystem::path  image;

        Rig()
        {
            static int  s_next = 0;

            root  = std::filesystem::temp_directory_path() / std::format (L"CassoRecords{}_{}", ::GetCurrentProcessId(), s_next++);
            image = root / L"disks" / L"apple3.dsk";

            std::filesystem::remove_all (root);
            std::filesystem::create_directories (image.parent_path());

            Write (image, std::vector<Byte> (4096, 0x3A));
        }

        ~Rig()
        {
            std::error_code  error;

            std::filesystem::remove_all (root, error);
        }

        static void  Write (const std::filesystem::path & path, const std::vector<Byte> & bytes)
        {
            std::ofstream  out (path, std::ios::binary | std::ios::trunc);

            out.write ((const char *) bytes.data(), (std::streamsize) bytes.size());
        }

        static bool  Exists (const std::filesystem::path & file, const wchar_t * stream)
        {
            return ::GetFileAttributesW ((file.wstring() + stream).c_str()) != INVALID_FILE_ATTRIBUTES;
        }

        //  The file's change time, which a write to a stream sets and the
        //  store's restore of the file's times doesn't.
        static int64_t  GetChangeTime (const std::filesystem::path & file)
        {
            HANDLE           handle = ::CreateFileW (file.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            FILE_BASIC_INFO  info   = {};

            Assert::IsTrue (handle != INVALID_HANDLE_VALUE);
            Assert::IsTrue (::GetFileInformationByHandleEx (handle, FileBasicInfo, &info, sizeof (info)) != FALSE);
            ::CloseHandle (handle);

            return info.ChangeTime.QuadPart;
        }

        static ThumbnailRecord  MakeNotTested()
        {
            ThumbnailRecord  record;

            record.verdict = "not-tested";
            record.reason  = "Apple /// not available";

            return record;
        }
    };

    //  The record is found with no thumbnail. The image's streams have the
    //  record and no picture, and a second find writes nothing, so the
    //  file's last write time is as it was.
    TEST_METHOD (ARecordWithNoThumbnail_IsFound_AndItsStreamsAreWrittenOnce)
    {
        Rig                rig;
        ThumbnailStore     store (rig.root / L"cache");
        std::vector<Byte>  found;
        ThumbnailRecord    read;
        bool               isUserSet = true;
        auto               before    = std::filesystem::last_write_time (rig.image);
        int64_t            changed   = 0;



        AssertSucceeded (store.Store (rig.image, {}, Rig::MakeNotTested()));

        AssertSucceeded (store.Find (rig.image, found, read, isUserSet));
        Assert::IsTrue   (found.empty(), L"No thumbnail");
        Assert::AreEqual (std::string ("not-tested"), read.verdict);
        Assert::AreEqual (std::string ("Apple /// not available"), read.reason);
        Assert::IsFalse  (isUserSet);

        Assert::IsTrue  (Rig::Exists (rig.image, ThumbnailStore::kRecordStreamName), L"The record's stream");
        Assert::IsFalse (Rig::Exists (rig.image, ThumbnailStore::kStreamName),       L"No picture's stream");
        Assert::IsTrue  (std::filesystem::last_write_time (rig.image) == before, L"The image's last write time is as it was");

        changed = Rig::GetChangeTime (rig.image);

        AssertSucceeded (store.Find (rig.image, found, read, isUserSet));
        Assert::AreEqual (changed, Rig::GetChangeTime (rig.image), L"A second find doesn't write a stream");
    }

    //  Another PC's cache, or this one after the cache's files are lost,
    //  takes the record from the image's stream.
    TEST_METHOD (ARecordStream_IsTakenIntoAnotherCache)
    {
        Rig                rig;
        ThumbnailStore     first  (rig.root / L"cache1");
        ThumbnailStore     second (rig.root / L"cache2");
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
        ThumbnailStore     store   (rig.root / L"cache");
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
        Assert::IsFalse  (Rig::Exists (rig.image, ThumbnailStore::kStreamName), L"So is its stream");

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
        ThumbnailStore     store (rig.root / L"cache");
        std::vector<Byte>  png       = { 0x89, 'P', 'N', 'G', 3 };
        std::vector<Byte>  found;
        ThumbnailRecord    old       = Rig::MakeNotTested();
        ThumbnailRecord    read;
        bool               isUserSet = false;



        old.version = ThumbnailRecord::kVersion - 1;

        AssertSucceeded (store.Store (rig.image, png, old));
        AssertSucceeded (store.Find (rig.image, found, read, isUserSet));
        Assert::IsTrue (found.empty() && read.verdict.empty(), L"An older thumbnail");

        AssertSucceeded (store.Store (rig.image, {}, old));
        AssertSucceeded (store.Find (rig.image, found, read, isUserSet));
        Assert::IsTrue (found.empty() && read.verdict.empty(), L"An older record with no thumbnail");
    }

    //  A disk with a record and no thumbnail has no picture in Casso
    //  Explorer, its result is the record's line, and it isn't queued for a
    //  check.
    TEST_METHOD (APictureForARecordWithNoThumbnail_IsTheResultAlone)
    {
        Rig                                   rig;
        ThumbnailStore                        store  (rig.root / L"cache");
        int                                   queued = 0;
        DiskImagePictures                     pictures (store, [&queued] (const std::wstring &) { queued++; });
        std::shared_ptr<const DxuiIconImage>  picture;
        std::wstring                          result;



        AssertSucceeded (store.Store (rig.image, {}, Rig::MakeNotTested()));

        Assert::IsFalse  (pictures.Find (rig.image.wstring(), picture, result));
        Assert::IsTrue   (picture == nullptr);
        Assert::AreEqual (std::wstring (L"Not tested (Apple /// not available)."), result);
        Assert::IsTrue   (pictures.Load (rig.image.wstring(), 64) == nullptr);
        Assert::IsTrue   (pictures.IsChecked (rig.image.wstring()), L"A folder sweep passes over it");
        Assert::IsFalse  (pictures.HasThumbnail (rig.image.wstring()));
        Assert::AreEqual (0, queued, L"Not queued for a check");
    }
};
