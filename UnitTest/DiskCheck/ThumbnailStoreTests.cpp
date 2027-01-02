#include "Pch.h"

#include "../EhmTestHelper.h"
#include "FakeThumbnailFiles.h"
#include "DiskCheck/BootProbe.h"
#include "DiskCheck/ThumbnailStore.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStoreTests
//
//  A disk image's thumbnail in the cache and in the image file's stream, over
//  files in memory. ThumbnailStoreFileTests in the scenario suite has the
//  same store on real files.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ThumbnailStoreTests)
{
public:

    struct Rig
    {
        FakeThumbnailFiles     files;
        std::filesystem::path  image = L"C:\\disks\\0001.dsk";

        Rig()
        {
            files.AddFile (image, std::vector<Byte> (4096, 0x5A));
        }
    };

    //  A thumbnail stored for a file is found for the file renamed and for
    //  a copy of its bytes in another folder, with its record; the stream
    //  is written.
    TEST_METHOD (AThumbnail_IsFoundByContent_ForARenamedFileAndACopy)
    {
        Rig                    rig;
        ThumbnailStore         store     (L"C:\\cache", &rig.files);
        std::vector<Byte>      png       = { 0x89, 'P', 'N', 'G', 1, 2, 3 };
        std::vector<Byte>      found;
        ThumbnailRecord        record;
        ThumbnailRecord        read;
        bool                   isUserSet = true;
        std::filesystem::path  renamed   = L"C:\\disks\\Arcticfox.dsk";
        std::filesystem::path  copy      = L"C:\\elsewhere.dsk";



        record.verdict = "booted";
        record.machine = "Apple2c";
        record.title   = "ARCTICFOX";

        AssertSucceeded (store.Find (rig.image, found, read, isUserSet));
        Assert::IsTrue (found.empty(), L"Nothing before a store");

        AssertSucceeded (store.Store (rig.image, png, record));

        Assert::IsTrue (rig.files.GetPicture (rig.image) == png, L"The stream has the thumbnail");

        rig.files.Rename  (rig.image, renamed);
        rig.files.AddFile (copy, rig.files.files[renamed.wstring()]);

        Assert::AreEqual (S_OK, store.Find (renamed, found, read, isUserSet));
        Assert::IsTrue (found == png);
        Assert::AreEqual (std::string ("booted"), read.verdict);
        Assert::AreEqual (std::string ("ARCTICFOX"), read.title);
        Assert::IsFalse (isUserSet);

        Assert::AreEqual (S_OK, store.Find (copy, found, read, isUserSet), L"A copy of the bytes, with no stream");
        Assert::IsTrue (found == png);
        Assert::IsTrue (rig.files.GetPicture (copy) == png, L"The copy's stream is written from the cache");
    }

    //  A file that arrives with its stream and no entry in the cache has
    //  the stream's thumbnail, which is taken into the cache.
    TEST_METHOD (AStreamWithNoCacheEntry_IsTakenIntoTheCache)
    {
        Rig                rig;
        ThumbnailStore     first  (L"C:\\cache1", &rig.files);
        ThumbnailStore     second (L"C:\\cache2", &rig.files);
        std::vector<Byte>  png       = { 0x89, 'P', 'N', 'G', 9 };
        std::vector<Byte>  found;
        ThumbnailRecord    read;
        bool               isUserSet = false;



        AssertSucceeded (first.Store (rig.image, png, ThumbnailRecord()));

        Assert::AreEqual (S_OK, second.Find (rig.image, found, read, isUserSet), L"Another PC's cache has nothing; the stream has it");
        Assert::IsTrue (found == png);

        rig.files.RemoveStreams (rig.image);

        Assert::AreEqual (S_OK, second.Find (rig.image, found, read, isUserSet), L"Now from the second cache");
        Assert::IsTrue (found == png);
    }

    //  A thumbnail the user set is returned in place of the booted one and
    //  outlives Clear until it is included; Remove restores the booted one.
    TEST_METHOD (AThumbnailTheUserSet_ReplacesTheBootedOne_UntilRemoved)
    {
        Rig                rig;
        ThumbnailStore     store (L"C:\\cache", &rig.files);
        std::vector<Byte>  booted    = { 0x89, 'P', 'N', 'G', 1 };
        std::vector<Byte>  chosen    = { 0x89, 'P', 'N', 'G', 2, 2 };
        std::vector<Byte>  found;
        ThumbnailRecord    read;
        bool               isUserSet = false;
        int                userSet   = 0;
        std::string        hash;



        AssertSucceeded (store.Store (rig.image, booted, ThumbnailRecord()));
        AssertSucceeded (store.SetByUser (rig.image, chosen));

        Assert::AreEqual (S_OK, store.Find (rig.image, found, read, isUserSet));
        Assert::IsTrue (found == chosen);
        Assert::IsTrue (isUserSet);
        Assert::IsTrue (rig.files.GetPicture (rig.image) == chosen, L"The stream has the one returned");
        Assert::AreEqual (1, store.CountUserSet());

        AssertSucceeded (store.Clear (false, userSet));
        Assert::AreEqual (1, userSet);
        Assert::AreEqual (S_OK, store.Find (rig.image, found, read, isUserSet), L"The user's outlives a clear that doesn't include it");
        Assert::IsTrue (found == chosen);

        AssertSucceeded (store.Store (rig.image, booted, ThumbnailRecord()));
        AssertSucceeded (store.Remove (rig.image));

        Assert::AreEqual (S_OK, store.Find (rig.image, found, read, isUserSet));
        Assert::IsTrue (found == booted, L"The booted one again");
        Assert::IsFalse (isUserSet);

        AssertSucceeded (store.GetHash (rig.image, hash));
        AssertSucceeded (store.RemoveForDeleted (hash));

        rig.files.RemoveStreams (rig.image);

        AssertSucceeded (store.Find (rig.image, found, read, isUserSet));
        Assert::IsTrue (found.empty(), L"Nothing for a deleted image's hash");
    }

    //  A thumbnail the user set is the user's after new bytes are written
    //  under the image's streams, as a save does, with the record of the
    //  image's boot.
    TEST_METHOD (AnImageWithNewBytes_KeepsTheUsersMarkAndTheRecordInItsStreams)
    {
        Rig                rig;
        ThumbnailStore     store     (L"C:\\cache", &rig.files);
        std::vector<Byte>  booted    = { 0x89, 'P', 'N', 'G', 1 };
        std::vector<Byte>  chosen    = { 0x89, 'P', 'N', 'G', 2 };
        std::vector<Byte>  found;
        ThumbnailRecord    record;
        ThumbnailRecord    read;
        bool               isUserSet = false;



        record.verdict = "booted";
        record.title   = "ARCHON";

        AssertSucceeded (store.Store (rig.image, booted, record));
        AssertSucceeded (store.SetByUser (rig.image, chosen));
        rig.files.AddFile (rig.image, std::vector<Byte> (4096, 0x22));

        AssertSucceeded (store.Find (rig.image, found, read, isUserSet));
        Assert::IsTrue (found == chosen);
        Assert::IsTrue (isUserSet, L"Set by the user under the new hash");
        Assert::AreEqual (std::string ("booted"), read.verdict);
        Assert::AreEqual (std::string ("ARCHON"), read.title);
        Assert::AreEqual (2, store.CountUserSet(), L"The old bytes' as well, for a copy of them elsewhere");
    }

    //  An image's streams from before a clear aren't taken into the cache,
    //  and a clear removes only the cache files that begin with an image's hash.
    TEST_METHOD (AClear_IgnoresTheStreamsFromBeforeIt_AndKeepsOtherFiles)
    {
        Rig                    rig;
        ThumbnailStore         store (L"C:\\cache", &rig.files);
        std::vector<Byte>      chosen    = { 0x89, 'P', 'N', 'G', 3 };
        std::vector<Byte>      found;
        ThumbnailRecord        read;
        bool                   isUserSet = false;
        int                    userSet   = 0;
        std::filesystem::path  given     = L"C:\\cache\\given.json";



        AssertSucceeded (store.SetByUser (rig.image, chosen));
        rig.files.AddFile (given, { '{', '}' });

        AssertSucceeded (store.Clear (true, userSet));
        Assert::AreEqual (1, userSet);
        Assert::IsTrue (rig.files.files.contains (given.wstring()), L"A file whose name isn't a hash is left");

        AssertSucceeded (store.Find (rig.image, found, read, isUserSet));
        Assert::IsTrue (found.empty(), L"The stream is from before the clear");
        Assert::AreEqual (0, store.CountUserSet());
    }

    //  A change another process makes to the cache is to a thumbnail the user
    //  set, or a clear; a booted thumbnail or a record isn't.
    TEST_METHOD (AUsersChange_IsAThumbnailTheUserSet_OrAClear)
    {
        std::wstring  hash (64, L'a');

        Assert::IsTrue  (ThumbnailStore::IsUserChange (L"C:\\Cache\\" + hash + L".user.png"));
        Assert::IsTrue  (ThumbnailStore::IsUserChange (L"C:\\Cache\\clears.txt"));
        Assert::IsFalse (ThumbnailStore::IsUserChange (L"C:\\Cache\\" + hash + L".png"));
        Assert::IsFalse (ThumbnailStore::IsUserChange (L"C:\\Cache\\" + hash + L".json"));
        Assert::IsFalse (ThumbnailStore::IsUserChange (L"C:\\Cache\\given.json"));
    }

    //  A record with no version field is from an older boot check, so its
    //  image is booted again. A record of the current version, and a
    //  thumbnail the user set, are current.
    TEST_METHOD (ARecordFromAnOlderBootCheck_IsNotCurrent)
    {
        std::string      older   = R"({ "verdict": "booted", "machine": "Apple2eEnhanced/hd", "reason": "", "title": "", "userSet": false, "clears": 0 })";
        std::string      current = std::format (R"({{ "verdict": "notTested", "machine": "", "reason": "", "title": "", "version": {} }})", ThumbnailRecord::kVersion);
        ThumbnailRecord  record;
        bool             isUserSet = false;
        int              clears    = 0;



        AssertSucceeded (ThumbnailStore::ParseRecord (std::span<const Byte> ((const Byte *) older.data(), older.size()), record, isUserSet, clears));
        Assert::AreEqual (0, record.version);
        Assert::IsFalse  (ThumbnailStore::IsCurrent (record, false));
        Assert::IsTrue   (ThumbnailStore::IsCurrent (record, true), L"A thumbnail the user set has no boot result");

        AssertSucceeded (ThumbnailStore::ParseRecord (std::span<const Byte> ((const Byte *) current.data(), current.size()), record, isUserSet, clears));
        Assert::AreEqual (ThumbnailRecord::kVersion, record.version);
        Assert::IsTrue   (ThumbnailStore::IsCurrent (record, false));
        Assert::IsTrue   (ThumbnailStore::IsCurrent (ThumbnailRecord(), false), L"A new record is from the current boot check");

        record.reason = BootProbe::kpszNoApple3;
        Assert::IsFalse  (ThumbnailStore::IsCurrent (record, false), L"An Apple /// disk from before the boot check had the machine");
        record.reason = BootProbe::kpszNoIIgs;
        Assert::IsTrue   (ThumbnailStore::IsCurrent (record, false), L"An Apple IIgs disk");
    }

    //  The boot check before the current one had no machine with a Z80 card.
    //  Its record is current unless the disk is for one.
    TEST_METHOD (ARecordFromBeforeZ80Cards_IsCurrent_UnlessTheDiskIsForOne)
    {
        ThumbnailRecord  record;



        record.version = ThumbnailRecord::kVersionNoZ80s;
        record.verdict = "booted";
        Assert::IsTrue  (ThumbnailStore::IsCurrent (record, false), L"A disk that booted");

        record.verdict = "not-tested";
        record.reason  = BootProbe::kpszNoApple3;
        Assert::IsFalse (ThumbnailStore::IsCurrent (record, false), L"A disk for an Apple ///, which the boot check now has");

        record.reason  = BootProbe::kpszNoZ80Before;
        Assert::IsFalse (ThumbnailStore::IsCurrent (record, false), L"A disk for a Z80 card");
        Assert::IsTrue  (ThumbnailStore::IsCurrent (record, true),  L"A thumbnail the user set");

        record.version = ThumbnailRecord::kVersion;
        Assert::IsTrue  (ThumbnailStore::IsCurrent (record, false), L"The current boot check's result");

        record.version = ThumbnailRecord::kVersionNoZ80s + 1;
        Assert::IsFalse (ThumbnailStore::IsCurrent (record, false), L"From before the Premium SoftCard IIe");

        record.version = ThumbnailRecord::kVersionNoZ80s - 1;
        record.reason.clear();
        Assert::IsFalse (ThumbnailStore::IsCurrent (record, false), L"An older boot check's");
    }

    //  An earlier boot check could boot a protected 16-sector disk as a
    //  13-sector one, which left the result unclear.
    TEST_METHOD (AnUnclearResult_FromAnEarlierCheck_IsNotCurrent)
    {
        ThumbnailRecord  record;



        for (int version : { ThumbnailRecord::kVersionNoZ80s, ThumbnailRecord::kVersionNoiseThirteen })
        {
            record.version = version;
            record.verdict = "unclear";
            Assert::IsFalse (ThumbnailStore::IsCurrent (record, false));

            record.verdict = "booted";
            Assert::IsTrue  (ThumbnailStore::IsCurrent (record, false));
        }

        record.version = ThumbnailRecord::kVersion;
        record.verdict = "unclear";
        Assert::IsTrue (ThumbnailStore::IsCurrent (record, false));
    }

    //  Removing the thumbnail the user set from an image with no booted one
    //  deletes the streams, so it isn't taken from them again.
    TEST_METHOD (Remove_WithNoBootedThumbnail_DeletesTheStreams)
    {
        Rig                rig;
        ThumbnailStore     store (L"C:\\cache", &rig.files);
        std::vector<Byte>  chosen    = { 0x89, 'P', 'N', 'G', 4 };
        std::vector<Byte>  found;
        ThumbnailRecord    read;
        bool               isUserSet = false;



        AssertSucceeded (store.SetByUser (rig.image, chosen));
        AssertSucceeded (store.Remove (rig.image));

        Assert::IsTrue (rig.files.streams.empty());

        AssertSucceeded (store.Find (rig.image, found, read, isUserSet));
        Assert::IsTrue (found.empty());
    }
};
