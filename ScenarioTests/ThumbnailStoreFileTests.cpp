#include "Pch.h"

#include "EhmTestHelper.h"
#include "DiskCheck/ThumbnailStore.h"
#include "Devices/Disk/DurableCommit.h"
#include "Seams/Win32DiskFileIo.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStoreFileTests
//
//  ThumbnailStore on Win32ThumbnailFiles: the streams, times and attributes
//  of real image files, and a real cache folder, in the temporary folder.
//  ThumbnailStoreTests in the unit suite has the store's rules, in memory.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ThumbnailStoreFileTests)
{
public:

    struct Rig
    {
        std::filesystem::path  root;
        std::filesystem::path  image;

        Rig()
        {
            static int  s_next = 0;

            root  = std::filesystem::temp_directory_path() / std::format (L"CassoThumbFiles{}_{}", ::GetCurrentProcessId(), s_next++);
            image = root / L"disks" / L"0001.dsk";

            std::filesystem::remove_all (root);
            std::filesystem::create_directories (image.parent_path());

            Write (image, std::vector<Byte> (4096, 0x5A));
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

        static std::vector<Byte>  Read (const std::filesystem::path & path)
        {
            std::ifstream  in (path, std::ios::binary);

            return std::vector<Byte> (std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>());
        }

        std::filesystem::path  GetStream (const std::filesystem::path & file) const
        {
            return std::filesystem::path (file.wstring() + ThumbnailStore::kStreamName);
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
            record.reason  = "Apple IIgs not available";

            return record;
        }
    };

    //  A thumbnail stored for a file is found for the file renamed and for
    //  a copy of its bytes in another folder, with its record; the stream
    //  is written, and the file's last write time is as it was.
    TEST_METHOD (AThumbnail_IsFoundByContent_ForARenamedFileAndACopy)
    {
        Rig                    rig;
        ThumbnailStore         store     (rig.root / L"cache");
        std::vector<Byte>      png       = { 0x89, 'P', 'N', 'G', 1, 2, 3 };
        std::vector<Byte>      found;
        ThumbnailRecord        record;
        ThumbnailRecord        read;
        bool                   isUserSet = true;
        std::filesystem::path  renamed   = rig.image.parent_path() / L"Arcticfox.dsk";
        std::filesystem::path  copy      = rig.root / L"elsewhere.dsk";
        auto                   before    = std::filesystem::last_write_time (rig.image);



        record.verdict = "booted";
        record.machine = "Apple2c";
        record.title   = "ARCTICFOX";

        AssertSucceeded (store.Find (rig.image, found, read, isUserSet));
        Assert::IsTrue (found.empty(), L"Nothing before a store");

        AssertSucceeded (store.Store (rig.image, png, record));

        Assert::IsTrue (std::filesystem::last_write_time (rig.image) == before, L"The image's last write time is as it was");
        Assert::IsTrue (Rig::Read (rig.GetStream (rig.image)) == png, L"The stream has the thumbnail");

        std::filesystem::rename (rig.image, renamed);
        Rig::Write (copy, Rig::Read (renamed));

        Assert::AreEqual (S_OK, store.Find (renamed, found, read, isUserSet));
        Assert::IsTrue (found == png);
        Assert::AreEqual (std::string ("booted"), read.verdict);
        Assert::AreEqual (std::string ("ARCTICFOX"), read.title);
        Assert::IsFalse (isUserSet);

        Assert::AreEqual (S_OK, store.Find (copy, found, read, isUserSet), L"A copy of the bytes, with no stream");
        Assert::IsTrue (found == png);
        Assert::IsTrue (Rig::Read (rig.GetStream (copy)) == png, L"The copy's stream is written from the cache");
    }

    //  After a write that renames a temporary file over the image, as a save
    //  does, the image has its thumbnail: the stream is copied to the temporary, and the
    //  new bytes' hash finds it there.
    TEST_METHOD (AWriteThroughATemporaryFile_KeepsTheThumbnail)
    {
        Rig                   rig;
        ThumbnailStore        store (rig.root / L"cache");
        std::vector<Byte>     png       = { 0x89, 'P', 'N', 'G', 7 };
        std::vector<Byte>     found;
        ThumbnailRecord       read;
        bool                  isUserSet = false;
        Win32DiskFileIo       io;
        CommitPlan::Progress  progress;



        AssertSucceeded (store.Store (rig.image, png, ThumbnailRecord()));

        AssertSucceeded (DurableCommit::Commit (io, rig.image.string(), std::vector<Byte> (4096, 0x11), 1, CommitMode::Replace, progress));

        Assert::IsTrue (Rig::Read (rig.image) == std::vector<Byte> (4096, 0x11), L"The new bytes were written");
        Assert::IsTrue (Rig::Read (rig.GetStream (rig.image)) == png, L"The stream was copied");

        AssertSucceeded (store.Find (rig.image, found, read, isUserSet));
        Assert::IsTrue (found == png, L"Found for the new hash");

        Assert::AreEqual (S_OK, ThumbnailStore::CopyStream (rig.root / L"missing.dsk", rig.image), L"No stream is no error");
    }

    //  A thumbnail the user set is the user's after a write, with the record
    //  of the image's boot.
    TEST_METHOD (AWriteThroughATemporaryFile_KeepsTheUsersMarkAndTheRecord)
    {
        Rig                   rig;
        ThumbnailStore        store (rig.root / L"cache");
        std::vector<Byte>     booted    = { 0x89, 'P', 'N', 'G', 1 };
        std::vector<Byte>     chosen    = { 0x89, 'P', 'N', 'G', 2 };
        std::vector<Byte>     found;
        ThumbnailRecord       record;
        ThumbnailRecord       read;
        bool                  isUserSet = false;
        Win32DiskFileIo       io;
        CommitPlan::Progress  progress;



        record.verdict = "booted";
        record.title   = "ARCHON";

        AssertSucceeded (store.Store (rig.image, booted, record));
        AssertSucceeded (store.SetByUser (rig.image, chosen));
        AssertSucceeded (DurableCommit::Commit (io, rig.image.string(), std::vector<Byte> (4096, 0x22), 1, CommitMode::Replace, progress));

        AssertSucceeded (store.Find (rig.image, found, read, isUserSet));
        Assert::IsTrue (found == chosen);
        Assert::IsTrue (isUserSet, L"Set by the user under the new hash");
        Assert::AreEqual (std::string ("booted"), read.verdict);
        Assert::AreEqual (std::string ("ARCHON"), read.title);
        Assert::AreEqual (2, store.CountUserSet(), L"The old bytes' as well, for a copy of them elsewhere");
    }

    //  A read-only image, made so that no emulator writes to the disk, has
    //  its streams written and is read-only again, with its last write time
    //  as it was. A Find after that changes nothing in its folder, as a change
    //  would load a folder that Casso Explorer has open again, and Find would
    //  run again.
    TEST_METHOD (AReadOnlyImage_HasItsStreamsWritten_AndStaysReadOnly)
    {
        Rig                rig;
        ThumbnailStore     store (rig.root / L"cache");
        std::vector<Byte>  png       = { 0x89, 'P', 'N', 'G', 5 };
        std::vector<Byte>  found;
        ThumbnailRecord    read;
        bool               isUserSet = false;
        HANDLE             changes   = INVALID_HANDLE_VALUE;
        DWORD              waited    = 0;
        DWORD              attrs     = 0;
        auto               before    = std::filesystem::last_write_time (rig.image);



        ::SetFileAttributesW (rig.image.c_str(), FILE_ATTRIBUTE_READONLY);

        AssertSucceeded (store.Store (rig.image, png, ThumbnailRecord()));

        attrs = ::GetFileAttributesW (rig.image.c_str());
        Assert::IsTrue ((attrs & FILE_ATTRIBUTE_READONLY) != 0, L"Read-only again");
        Assert::IsTrue (std::filesystem::last_write_time (rig.image) == before, L"The last write time is as it was");
        Assert::IsTrue (Rig::Read (rig.GetStream (rig.image)) == png, L"The stream has the thumbnail");

        changes = ::FindFirstChangeNotificationW (rig.image.parent_path().c_str(), FALSE, FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_ATTRIBUTES | FILE_NOTIFY_CHANGE_SIZE);
        Assert::IsTrue (changes != INVALID_HANDLE_VALUE);

        AssertSucceeded (store.Find (rig.image, found, read, isUserSet));
        waited = ::WaitForSingleObject (changes, 250);
        ::FindCloseChangeNotification (changes);
        ::SetFileAttributesW (rig.image.c_str(), FILE_ATTRIBUTE_NORMAL);

        Assert::IsTrue (found == png);
        Assert::AreEqual<DWORD> (WAIT_TIMEOUT, waited, L"Nothing in the folder changed");
    }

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
        Assert::AreEqual (std::string ("Apple IIgs not available"), read.reason);
        Assert::IsFalse  (isUserSet);

        Assert::IsTrue  (Rig::Exists (rig.image, ThumbnailStore::kRecordStreamName), L"The record's stream");
        Assert::IsFalse (Rig::Exists (rig.image, ThumbnailStore::kStreamName),       L"No picture's stream");
        Assert::IsTrue  (std::filesystem::last_write_time (rig.image) == before, L"The image's last write time is as it was");

        changed = Rig::GetChangeTime (rig.image);

        AssertSucceeded (store.Find (rig.image, found, read, isUserSet));
        Assert::AreEqual (changed, Rig::GetChangeTime (rig.image), L"A second find doesn't write a stream");
    }

    //  The cache folder's files are counted and removed, and Remove deletes
    //  the image's streams from the drive.
    TEST_METHOD (TheCacheFolder_IsCountedAndCleared_AndRemoveDeletesTheStreams)
    {
        Rig                    rig;
        ThumbnailStore         store (rig.root / L"cache");
        std::vector<Byte>      chosen  = { 0x89, 'P', 'N', 'G', 3 };
        std::filesystem::path  given   = rig.root / L"cache" / L"given.json";
        int                    userSet = 0;



        AssertSucceeded (store.SetByUser (rig.image, chosen));
        Assert::AreEqual (1, store.CountUserSet());
        Assert::IsTrue   (Rig::Exists (rig.image, ThumbnailStore::kStreamName));

        AssertSucceeded (store.Remove (rig.image));
        Assert::AreEqual (0, store.CountUserSet());
        Assert::IsFalse  (Rig::Exists (rig.image, ThumbnailStore::kStreamName),       L"No picture's stream");
        Assert::IsFalse  (Rig::Exists (rig.image, ThumbnailStore::kRecordStreamName), L"No record's stream");

        AssertSucceeded (store.SetByUser (rig.image, chosen));
        Rig::Write (given, { '{', '}' });

        AssertSucceeded (store.Clear (true, userSet));
        Assert::AreEqual (1, userSet);
        Assert::AreEqual (0, store.CountUserSet());
        Assert::IsTrue   (std::filesystem::exists (given), L"A file whose name isn't a hash is left");
    }

    //  A file's size and time, and the files anywhere under a folder; a
    //  missing file and a folder have no size, and a file isn't a folder.
    TEST_METHOD (HostFiles_AreSizedTimedAndListed)
    {
        Rig                                 rig;
        Win32ThumbnailFiles                 files;
        std::vector<std::filesystem::path>  found;
        uint64_t                            size  = 0;
        uint64_t                            stamp = 0;
        int64_t                             time  = 0;



        Assert::IsTrue   (files.TryGetSize (rig.image, size));
        Assert::AreEqual ((uint64_t) 4096, size);
        Assert::IsFalse  (files.TryGetSize (rig.root / L"missing.dsk", size));

        AssertSucceeded (files.GetStamp (rig.image, stamp, time));
        Assert::AreEqual ((uint64_t) 4096, stamp);
        Assert::AreEqual (time, files.GetWriteTime (rig.image), L"A folder sweep's time for the file is the stamp's");

        Assert::IsTrue   (files.TryListTree (rig.root, found));
        Assert::AreEqual ((size_t) 1, found.size(), L"The image, and not its folder");
        Assert::IsTrue   (found[0] == rig.image);
        Assert::IsFalse  (files.TryListTree (rig.image, found));
        Assert::IsTrue   (found.empty());
    }
};
