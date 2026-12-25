#include "Pch.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/BlockDevice/BlockWriteLog.h"
#include "../EmuTests/FakeDiskFileIo.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMediaKeyframeTests
//
//  A hard disk's keyframes: a version of its write log, loaded in any order,
//  over an image file in memory and over a replay copy. A test's keyframe is
//  taken as KeyframeCapturer takes one: a sharing save, a note of its id,
//  and then a prune to the ids from the oldest left on.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockMediaKeyframeTests)
{
public:

    static constexpr uint32_t  kBlocks = 280;
    static constexpr size_t    kBlock  = BlockDeviceMedia::kBlockBytes;


    static void AddFile (FakeDiskFileIo & io, const std::string & path)
    {
        io.files[path]  = std::vector<Byte> ((size_t) kBlocks * kBlock, 0);
        io.stamps[path] = FileStamp { io.files[path].size(), 1 };
    }


    static HRESULT Attach (BlockDeviceMedia & media, FakeDiskFileIo & io, const std::string & path)
    {
        std::wstring  error;



        return media.Attach (io, path, kBlocks, WriteProtectInfo {}, error);
    }


    static void Write (BlockDeviceMedia & media, uint32_t block, Byte fill)
    {
        std::vector<Byte>  bytes (kBlock, fill);



        Assert::AreEqual (S_OK, media.WriteBlock (block, bytes));
    }


    static int Read (BlockDeviceMedia & media, uint32_t block)
    {
        std::vector<Byte>  bytes (kBlock, 0);



        Assert::AreEqual (S_OK, media.ReadBlock (block, bytes));

        return bytes[0];
    }


    static std::vector<Byte> Save (const BlockDeviceMedia & media)
    {
        StateWriter        writer;
        std::vector<Byte>  bytes;



        writer.SetSharing (true);
        media.SaveState (writer);
        writer.FlattenInto (bytes);

        return bytes;
    }


    static std::vector<Byte> SaveWhole (const BlockDeviceMedia & media)
    {
        StateWriter  writer;



        media.SaveState (writer);

        return writer.GetBytes();
    }


    //  History has the keyframes from `oldest` to `newest`.
    static void Prune (BlockDeviceMedia & media, uint64_t oldest, uint64_t newest)
    {
        std::vector<uint64_t>  ids (newest - oldest + 1, 0);



        std::iota (ids.begin(), ids.end(), oldest);
        media.PruneRetained (ids);
    }





    static std::vector<Byte> TakeKeyframe (BlockDeviceMedia & media, uint64_t id, uint64_t oldest = 1)
    {
        std::vector<Byte>  bytes = Save (media);



        media.NoteKeyframe (id);
        Prune (media, oldest, id);

        return bytes;
    }


    static HRESULT Load (BlockDeviceMedia & media, const std::vector<Byte> & state)
    {
        StateReader  reader (state);



        return media.LoadState (reader);
    }


    //  A KEYFRAME'S SIZE is the same with no block written and with many.
    TEST_METHOD (Keyframe_SizeIsConstantAcrossWrites)
    {
        FakeDiskFileIo     io;
        BlockDeviceMedia   media;
        std::vector<Byte>  none;
        std::vector<Byte>  many;



        AddFile (io, "a.po");
        Assert::AreEqual (S_OK, Attach (media, io, "a.po"));

        none = TakeKeyframe (media, 1);

        for (uint32_t block = 0; block < kBlocks; block++)
        {
            Write (media, block, 0x11);
        }

        many = TakeKeyframe (media, 2);

        Assert::AreEqual (none.size(), many.size());
        Assert::IsTrue   (many.size() < kBlock);
        Assert::IsTrue   (none != many, L"each has a different version");
    }


    //  A SAVE MARKED AS A KEYFRAME'S WITHOUT SHARING, as a replay's check is,
    //  has the keyframe's bytes.
    TEST_METHOD (Keyframe_ACheckHasTheSameBytes)
    {
        FakeDiskFileIo    io;
        BlockDeviceMedia  media;
        StateWriter       check;



        AddFile (io, "a.po");
        Assert::AreEqual (S_OK, Attach (media, io, "a.po"));
        Write (media, 3, 0x11);

        check.SetKeyframe (true);
        media.SaveState (check);

        Assert::IsTrue (Save (media) == check.GetBytes());
    }


    //  EACH KEYFRAME LOADS ITS BLOCKS, back and then forward, in the drive and
    //  in the file.
    TEST_METHOD (Load_EachKeyframeRestoresItsBlocks)
    {
        FakeDiskFileIo     io;
        BlockDeviceMedia   media;
        std::vector<Byte>  first;
        std::vector<Byte>  second;
        std::vector<Byte>  third;



        AddFile (io, "a.po");
        Assert::AreEqual (S_OK, Attach (media, io, "a.po"));

        Write (media, 3, 0x11);
        first = TakeKeyframe (media, 1);
        Write (media, 3, 0x22);
        Write (media, 4, 0x33);
        second = TakeKeyframe (media, 2);
        Write (media, 4, 0x44);
        third = TakeKeyframe (media, 3);

        Assert::AreEqual (S_OK, Load (media, first));
        Assert::AreEqual (0x11, Read (media, 3));
        Assert::AreEqual (0,    Read (media, 4));
        Assert::IsTrue   (Save (media) == first);
        Assert::AreEqual (S_OK, media.Flush());
        Assert::AreEqual ((Byte) 0x11, io.files["a.po"][3 * kBlock]);
        Assert::AreEqual ((Byte) 0,    io.files["a.po"][4 * kBlock]);

        Assert::AreEqual (S_OK, Load (media, third));
        Assert::AreEqual (0x22, Read (media, 3));
        Assert::AreEqual (0x44, Read (media, 4));

        Assert::AreEqual (S_OK, Load (media, second));
        Assert::AreEqual (0x33, Read (media, 4));
    }


    //  A REPLAY FROM A KEYFRAME MAKES THE SAME WRITES, and a later keyframe
    //  loads after it and matches the replayed media's save.
    TEST_METHOD (Replay_LaterKeyframesLoadAfterTheSameWrites)
    {
        FakeDiskFileIo     io;
        BlockDeviceMedia   media;
        std::vector<Byte>  first;
        std::vector<Byte>  second;
        std::vector<Byte>  third;



        AddFile (io, "a.po");
        Assert::AreEqual (S_OK, Attach (media, io, "a.po"));

        first = TakeKeyframe (media, 1);
        Write (media, 3, 0x11);
        second = TakeKeyframe (media, 2);
        Write (media, 3, 0x22);
        third = TakeKeyframe (media, 3);

        Assert::AreEqual (S_OK, Load (media, first));
        Write (media, 3, 0x11);
        Assert::IsTrue   (Save (media) == second, L"the replay arrives at the keyframe");

        Assert::AreEqual (S_OK, Load (media, third));
        Assert::AreEqual (0x22, Read (media, 3));
    }


    //  A DIFFERENT WRITE AFTER A LOAD drops the versions it replaces: their
    //  keyframe fails to load, and the drive and its file stay as they were.
    TEST_METHOD (Load_FailsForAVersionADifferentWriteDropped)
    {
        FakeDiskFileIo     io;
        BlockDeviceMedia   media;
        std::vector<Byte>  first;
        std::vector<Byte>  dropped;
        std::vector<Byte>  before;



        AddFile (io, "a.po");
        Assert::AreEqual (S_OK, Attach (media, io, "a.po"));

        first = TakeKeyframe (media, 1);
        Write (media, 3, 0x11);
        Write (media, 4, 0x22);
        dropped = TakeKeyframe (media, 2);

        Assert::AreEqual (S_OK, Load (media, first));
        Write (media, 5, 0x55);
        Assert::AreEqual (S_OK, media.Flush());
        before = io.files["a.po"];

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), Load (media, dropped));
        Assert::AreEqual (0x55, Read (media, 5));
        Assert::AreEqual (0,    Read (media, 3));
        Assert::AreEqual (S_OK, media.Flush());
        Assert::IsTrue   (io.files["a.po"] == before);
    }


    //  A PRUNE FOLDS THE LOG to the oldest keyframe left. One before it fails
    //  to load and writes nothing.
    TEST_METHOD (Prune_FoldsToTheOldestKeyframe)
    {
        FakeDiskFileIo     io;
        BlockDeviceMedia   media;
        std::vector<Byte>  first;
        std::vector<Byte>  second;
        std::vector<Byte>  before;



        AddFile (io, "a.po");
        Assert::AreEqual (S_OK, Attach (media, io, "a.po"));

        first = TakeKeyframe (media, 1);
        Write (media, 3, 0x11);
        Write (media, 3, 0x22);
        second = TakeKeyframe (media, 2);
        Write (media, 3, 0x33);

        Assert::AreEqual<size_t> (3, media.GetWriteLog()->GetEntryCount());

        Prune (media, 2, 3);

        Assert::AreEqual<size_t> (1, media.GetWriteLog()->GetEntryCount());

        Assert::AreEqual (S_OK, media.Flush());
        before = io.files["a.po"];

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), Load (media, first));
        Assert::AreEqual (0x33, Read (media, 3));
        Assert::AreEqual (S_OK, media.Flush());
        Assert::IsTrue   (io.files["a.po"] == before);

        Assert::AreEqual (S_OK, Load (media, second));
        Assert::AreEqual (0x22, Read (media, 3));
    }


    //  WITH HISTORY OFF, NO WRITE GOES TO THE LOG: before the first keyframe,
    //  and after history stops. Blocks written before the first keyframe are
    //  in it.
    TEST_METHOD (HistoryOff_TheLogDoesNotGrow)
    {
        FakeDiskFileIo     io;
        BlockDeviceMedia   media;
        std::vector<Byte>  first;
        std::vector<Byte>  again;



        AddFile (io, "a.po");
        Assert::AreEqual (S_OK, Attach (media, io, "a.po"));

        Write (media, 3, 0x11);
        Assert::AreEqual<size_t> (0, media.GetWriteLog()->GetEntryCount());

        first = TakeKeyframe (media, 1);
        Write (media, 3, 0x22);
        Assert::AreEqual<size_t> (1, media.GetWriteLog()->GetEntryCount());

        Assert::AreEqual (S_OK, Load (media, first));
        Assert::AreEqual (0x11, Read (media, 3));

        media.StopHistory();
        Write (media, 4, 0x33);

        Assert::AreEqual<size_t> (0, media.GetWriteLog()->GetEntryCount());
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), Load (media, first), L"a keyframe from before the stop");

        again = TakeKeyframe (media, 5);
        Write (media, 4, 0x44);

        Assert::AreEqual (S_OK, Load (media, again));
        Assert::AreEqual (0x11, Read (media, 3));
        Assert::AreEqual (0x33, Read (media, 4));
    }


    //  A STATE FILE'S LOAD IS ADDED TO THE LOG. The state loads as it was
    //  saved, and a keyframe from before the load, and one from after it,
    //  each load their blocks.
    TEST_METHOD (WholeState_LoadIsAddedToTheLog)
    {
        FakeDiskFileIo     io;
        BlockDeviceMedia   media;
        std::vector<Byte>  keyframe;
        std::vector<Byte>  whole;
        std::vector<Byte>  after;



        AddFile (io, "a.po");
        Assert::AreEqual (S_OK, Attach (media, io, "a.po"));

        keyframe = TakeKeyframe (media, 1);
        Write (media, 3, 0x11);
        whole = SaveWhole (media);
        Write (media, 3, 0x22);

        Assert::AreEqual (S_OK, Load (media, whole));
        Assert::AreEqual (0x11, Read (media, 3));
        Assert::IsTrue   (SaveWhole (media) == whole);

        after = TakeKeyframe (media, 2);
        Write (media, 3, 0x33);

        Assert::AreEqual (S_OK, Load (media, keyframe));
        Assert::AreEqual (0, Read (media, 3));
        Assert::AreEqual (S_OK, Load (media, after));
        Assert::AreEqual (0x11, Read (media, 3));
    }





    //  WITH HISTORY OFF, A STATE FILE'S LOAD BEGINS THE LOG AGAIN, and a
    //  keyframe from before fails to load.
    TEST_METHOD (WholeState_LoadWithHistoryOffBeginsTheLogAgain)
    {
        FakeDiskFileIo     io;
        BlockDeviceMedia   media;
        std::vector<Byte>  keyframe;



        AddFile (io, "a.po");
        Assert::AreEqual (S_OK, Attach (media, io, "a.po"));

        keyframe = Save (media);

        Assert::AreEqual (S_OK, Load (media, SaveWhole (media)));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), Load (media, keyframe));
    }


    //  A STATE FILE HAS THE PATH, THE BLOCK COUNT, EACH WRITTEN BLOCK AND THE
    //  IDENTITY, with history on or off.
    TEST_METHOD (WholeState_Format)
    {
        FakeDiskFileIo       io;
        BlockDeviceMedia     media;
        constexpr uint32_t   kIdentityFlag = 0x80000000;
        std::vector<Byte>    whole;
        std::vector<Byte>    content (kBlock, 0);
        std::string          path (4, ' ');
        uint32_t             value         = 0;
        uint64_t             identity      = 0;



        AddFile (io, "a.po");
        Assert::AreEqual (S_OK, Attach (media, io, "a.po"));
        TakeKeyframe (media, 1);
        Write (media, 3, 0x11);

        whole = SaveWhole (media);

        StateReader  reader (whole);

        reader.ReadUInt32 (value);
        Assert::AreEqual<uint32_t> (4, value);
        reader.ReadBytes (reinterpret_cast<Byte *> (path.data()), path.size());
        Assert::AreEqual (std::string ("a.po"), path);
        reader.ReadUInt32 (value);
        Assert::AreEqual (kBlocks, value);
        reader.ReadUInt32 (value);
        Assert::AreEqual (kIdentityFlag | 1u, value);
        reader.ReadUInt32 (value);
        Assert::AreEqual (3u, value);
        reader.ReadBytes (content.data(), content.size());
        Assert::AreEqual ((Byte) 0x11, content[0]);
        reader.ReadUInt64 (identity);
        Assert::IsTrue (identity != 0);
        Assert::AreEqual (S_OK, reader.GetResult());
        Assert::IsTrue (reader.IsAtEnd());
    }


    //  THE BYTES HISTORY TAKES are one block for each write after the oldest
    //  keyframe, on the image in the drive and on each retained one.
    TEST_METHOD (HistoryBytes_CountTheLoggedWrites)
    {
        FakeDiskFileIo    io;
        BlockDeviceMedia  media;



        AddFile (io, "old.po");
        AddFile (io, "new.po");
        Assert::AreEqual (S_OK, Attach (media, io, "old.po"));

        Write (media, 3, 0x11);
        Assert::AreEqual<size_t> (0, media.GetHistoryBytes(), L"no history");

        TakeKeyframe (media, 1);
        Assert::AreEqual<size_t> (0, media.GetHistoryBytes(), L"no write since the keyframe");

        Write (media, 3, 0x22);
        Write (media, 3, 0x33);
        TakeKeyframe (media, 2);
        Write (media, 4, 0x44);
        Assert::AreEqual (3 * kBlock, media.GetHistoryBytes());

        Prune (media, 2, 2);
        Assert::AreEqual (1 * kBlock, media.GetHistoryBytes(), L"the oldest keyframe is gone");

        Assert::AreEqual (S_OK, media.Retain());
        Assert::AreEqual (S_OK, Attach (media, io, "new.po"));
        Assert::AreEqual (S_OK, media.CommitRetain());
        TakeKeyframe (media, 3, 2);
        Write (media, 5, 0x55);
        Assert::AreEqual (2 * kBlock, media.GetHistoryBytes(), L"both images");

        media.StopHistory();
        Assert::AreEqual<size_t> (0, media.GetHistoryBytes());
    }


    //  A REPLAY COPY LOADS A KEYFRAME FROM THE FIRST MACHINE'S LOG, and its
    //  writes, the same or different, aren't added to that log.
    TEST_METHOD (ReplayCopy_ReadsTheLogAndDoesNotChangeIt)
    {
        FakeDiskFileIo     io;
        BlockDeviceMedia   media;
        BlockDeviceMedia   replay;
        ReplayBlockMedia   copy;
        std::vector<Byte>  first;
        std::vector<Byte>  second;
        uint64_t           last = 0;



        AddFile (io, "a.po");
        Assert::AreEqual (S_OK, Attach (media, io, "a.po"));

        Write (media, 3, 0x11);
        first = TakeKeyframe (media, 1);
        Write (media, 4, 0x22);
        second = TakeKeyframe (media, 2);
        last   = media.GetWriteLog()->GetLastVersion();

        Assert::AreEqual (S_OK, media.CopyForReplay (copy));
        Assert::AreEqual (S_OK, replay.MountReplayCopy (copy));
        Assert::AreEqual (S_OK, Load (replay, first));
        Assert::AreEqual (0x11, Read (replay, 3));
        Assert::AreEqual (0,    Read (replay, 4));

        Write (replay, 4, 0x22);
        Assert::IsTrue (Save (replay) == second, L"the copy's save matches the keyframe");

        Write (replay, 9, 0x99);
        Prune (replay, 2, 2);
        replay.StopHistory();

        Assert::AreEqual (last, media.GetWriteLog()->GetLastVersion());
        Assert::AreEqual (S_OK, Load (media, first));
        Assert::AreEqual (S_OK, Load (media, second));
        Assert::AreEqual (0, Read (media, 9));
    }


    //  A REPLAY COPY LOADS A KEYFRAME THE RUNNING MACHINE HAS DROPPED since
    //  the copy was made.
    TEST_METHOD (ReplayCopy_LoadsAKeyframeDroppedSince)
    {
        FakeDiskFileIo     io;
        BlockDeviceMedia   media;
        BlockDeviceMedia   replay;
        ReplayBlockMedia   copy;
        std::vector<Byte>  first;



        AddFile (io, "a.po");
        Assert::AreEqual (S_OK, Attach (media, io, "a.po"));

        Write (media, 3, 0x11);
        first = TakeKeyframe (media, 1);
        Write (media, 3, 0x22);

        Assert::AreEqual (S_OK, media.CopyForReplay (copy));
        Assert::AreEqual (S_OK, replay.MountReplayCopy (copy));

        TakeKeyframe (media, 2, 2);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), Load (media, first), L"the running machine's log is past it");
        Assert::AreEqual (S_OK, Load (replay, first));
        Assert::AreEqual (0x11, Read (replay, 3));
    }


    //  A REPLAY COPY HAS THE BLOCKS OF THE HISTORY IT WAS MADE FROM after the
    //  running machine goes back and writes other blocks at the same versions.
    TEST_METHOD (ReplayCopy_LoadsTheBlocksFromBeforeARewrite)
    {
        FakeDiskFileIo     io;
        BlockDeviceMedia   media;
        BlockDeviceMedia   replay;
        ReplayBlockMedia   copy;
        std::vector<Byte>  first;
        std::vector<Byte>  second;



        AddFile (io, "a.po");
        Assert::AreEqual (S_OK, Attach (media, io, "a.po"));

        first = TakeKeyframe (media, 1);
        Write (media, 3, 0x11);
        second = TakeKeyframe (media, 2);

        Assert::AreEqual (S_OK, media.CopyForReplay (copy));
        Assert::AreEqual (S_OK, replay.MountReplayCopy (copy));

        Assert::AreEqual (S_OK, Load (media, first));
        Write (media, 3, 0x99);
        Assert::IsTrue (TakeKeyframe (media, 2) == second, L"the same version, with other blocks");

        Assert::AreEqual (S_OK, Load (replay, second));
        Assert::AreEqual (0x11, Read (replay, 3));
    }


    //  A RETAINED IMAGE'S LOG is copied too.
    TEST_METHOD (ReplayCopy_HasARetainedImagesDroppedKeyframe)
    {
        FakeDiskFileIo     io;
        BlockDeviceMedia   media;
        BlockDeviceMedia   replay;
        ReplayBlockMedia   copy;
        std::vector<Byte>  first;



        AddFile (io, "old.po");
        AddFile (io, "new.po");
        Assert::AreEqual (S_OK, Attach (media, io, "old.po"));

        Write (media, 3, 0x11);
        first = TakeKeyframe (media, 1);
        Write (media, 3, 0x22);
        TakeKeyframe (media, 2);

        Assert::AreEqual (S_OK, media.Retain());
        Assert::AreEqual (S_OK, Attach (media, io, "new.po"));
        Assert::AreEqual (S_OK, media.CommitRetain());

        Assert::AreEqual (S_OK, media.CopyForReplay (copy));
        Assert::AreEqual (S_OK, replay.MountReplayCopy (copy));

        TakeKeyframe (media, 4, 2);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), Load (media, first), L"the running machine's log is past it");
        Assert::AreEqual (S_OK, Load (replay, first));
        Assert::AreEqual (std::string ("old.po"), replay.GetPath());
        Assert::AreEqual (0x11, Read (replay, 3));
    }


    //  TWO COPIES WITH NO WRITE BETWEEN THEM have the same log, so the second
    //  machine isn't given its disks again. A write between them makes
    //  another.
    TEST_METHOD (ReplayCopy_HasTheSameLogUntilAWrite)
    {
        FakeDiskFileIo    io;
        BlockDeviceMedia  media;
        ReplayBlockMedia  first;
        ReplayBlockMedia  second;
        ReplayBlockMedia  third;



        AddFile (io, "a.po");
        Assert::AreEqual (S_OK, Attach (media, io, "a.po"));

        Write (media, 3, 0x11);
        TakeKeyframe (media, 1);

        Assert::AreEqual (S_OK, media.CopyForReplay (first));
        Assert::AreEqual (S_OK, media.CopyForReplay (second));

        Write (media, 3, 0x22);
        Assert::AreEqual (S_OK, media.CopyForReplay (third));

        Assert::IsTrue (first.log != nullptr);
        Assert::IsTrue (first.log == second.log);
        Assert::IsTrue (first.log != third.log);
    }


    //  EACH IMAGE HAS ITS LOG AFTER A CHANGE: keyframes from both sides of it
    //  load, back and forward, on the media and on a replay copy.
    TEST_METHOD (Retained_KeyframesOfBothImagesLoad)
    {
        FakeDiskFileIo     io;
        BlockDeviceMedia   media;
        BlockDeviceMedia   replay;
        ReplayBlockMedia   copy;
        std::vector<Byte>  oldImage;
        std::vector<Byte>  newImage;



        AddFile (io, "old.po");
        AddFile (io, "new.po");
        Assert::AreEqual (S_OK, Attach (media, io, "old.po"));

        TakeKeyframe (media, 1);
        Write (media, 3, 0x11);
        oldImage = TakeKeyframe (media, 2);
        Write (media, 3, 0x22);

        Assert::AreEqual (S_OK, media.Retain());
        Assert::AreEqual (S_OK, Attach (media, io, "new.po"));
        Assert::AreEqual (S_OK, media.CommitRetain());

        TakeKeyframe (media, 3);
        Write (media, 3, 0x33);
        newImage = TakeKeyframe (media, 4);

        Assert::AreEqual (S_OK, media.CopyForReplay (copy));
        Assert::AreEqual (S_OK, replay.MountReplayCopy (copy));

        for (BlockDeviceMedia * each : { &media, &replay })
        {
            Assert::AreEqual (S_OK, Load (*each, oldImage));
            Assert::AreEqual (std::string ("old.po"), each->GetPath());
            Assert::AreEqual (0x11, Read (*each, 3));

            Assert::AreEqual (S_OK, Load (*each, newImage));
            Assert::AreEqual (std::string ("new.po"), each->GetPath());
            Assert::AreEqual (0x33, Read (*each, 3));
        }
    }


    //  A VERSION A RETAINED IMAGE'S LOG DOESN'T HAVE fails before the image is
    //  put in the drive.
    TEST_METHOD (Retained_APrunedVersionDoesNotChangeTheDrive)
    {
        FakeDiskFileIo     io;
        BlockDeviceMedia   media;
        std::vector<Byte>  pruned;



        AddFile (io, "old.po");
        AddFile (io, "new.po");
        Assert::AreEqual (S_OK, Attach (media, io, "old.po"));

        pruned = TakeKeyframe (media, 1);
        Write (media, 3, 0x11);
        TakeKeyframe (media, 2);

        Assert::AreEqual (S_OK, media.Retain());
        Assert::AreEqual (S_OK, Attach (media, io, "new.po"));
        Assert::AreEqual (S_OK, media.CommitRetain());
        Write (media, 5, 0x55);
        TakeKeyframe (media, 3, 2);

        Assert::AreEqual<size_t> (1, media.GetRetainedCount());
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), Load (media, pruned));
        Assert::AreEqual (std::string ("new.po"), media.GetPath());
        Assert::AreEqual (0x55, Read (media, 5));
    }


    //  AN IMAGE CHANGE THAT FAILS PUTS THE LOG BACK: earlier keyframes load,
    //  and later writes are added to it.
    TEST_METHOD (UndoRetain_PutsTheLogBack)
    {
        FakeDiskFileIo     io;
        BlockDeviceMedia   media;
        std::vector<Byte>  before;
        std::vector<Byte>  after;



        AddFile (io, "a.po");
        Assert::AreEqual (S_OK, Attach (media, io, "a.po"));

        before = TakeKeyframe (media, 1);
        Write (media, 3, 0x11);

        Assert::AreEqual    (S_OK, media.Retain());
        Assert::AreNotEqual (S_OK, Attach (media, io, "none.po"));
        Assert::AreEqual    (S_OK, media.UndoRetain());

        Write (media, 4, 0x22);
        after = TakeKeyframe (media, 3);

        Assert::AreEqual (S_OK, Load (media, before));
        Assert::AreEqual (0, Read (media, 3));
        Assert::AreEqual (S_OK, Load (media, after));
        Assert::AreEqual (0x11, Read (media, 3));
        Assert::AreEqual (0x22, Read (media, 4));
    }


    //  AN IMAGE ATTACHED AGAIN AFTER ANOTHER ONE has a log for each time it was
    //  in the drive, and a keyframe loads the one it was taken with.
    TEST_METHOD (Retained_KeyframesOfAnImageAttachedAgainLoad)
    {
        FakeDiskFileIo     io;
        BlockDeviceMedia   media;
        BlockDeviceMedia   replay;
        ReplayBlockMedia   copy;
        std::vector<Byte>  first;
        std::vector<Byte>  other;
        std::vector<Byte>  second;



        AddFile (io, "a.po");
        AddFile (io, "b.po");
        Assert::AreEqual (S_OK, Attach (media, io, "a.po"));

        TakeKeyframe (media, 1);
        Write (media, 3, 0x11);
        first = TakeKeyframe (media, 2);

        Assert::AreEqual (S_OK, media.Retain());
        Assert::AreEqual (S_OK, Attach (media, io, "b.po"));
        Assert::AreEqual (S_OK, media.CommitRetain());

        TakeKeyframe (media, 3);
        Write (media, 3, 0x22);
        other = TakeKeyframe (media, 4);

        Assert::AreEqual (S_OK, media.Retain());
        Assert::AreEqual (S_OK, Attach (media, io, "a.po"));
        Assert::AreEqual (S_OK, media.CommitRetain());

        TakeKeyframe (media, 5);
        Write (media, 3, 0x33);
        second = TakeKeyframe (media, 6);

        Assert::AreEqual (S_OK, media.CopyForReplay (copy));
        Assert::AreEqual (S_OK, replay.MountReplayCopy (copy));

        for (BlockDeviceMedia * each : { &media, &replay })
        {
            Assert::AreEqual (S_OK, Load (*each, first));
            Assert::AreEqual (std::string ("a.po"), each->GetPath());
            Assert::AreEqual (0x11, Read (*each, 3));

            Assert::AreEqual (S_OK, Load (*each, second));
            Assert::AreEqual (0x33, Read (*each, 3));

            Assert::AreEqual (S_OK, Load (*each, other));
            Assert::AreEqual (std::string ("b.po"), each->GetPath());
            Assert::AreEqual (0x22, Read (*each, 3));

            Assert::AreEqual (S_OK, Load (*each, first));
            Assert::AreEqual (0x11, Read (*each, 3));
        }
    }


    //  THE SAME IMAGE ATTACHED AGAIN has a new log. The one before was
    //  detached and isn't retained, so a keyframe from before fails to load,
    //  though its path and size match and the writes counted since are as many.
    TEST_METHOD (Load_FailsAfterTheImageIsAttachedAgain)
    {
        FakeDiskFileIo     io;
        BlockDeviceMedia   media;
        std::vector<Byte>  earlier;



        AddFile (io, "a.po");
        Assert::AreEqual (S_OK, Attach (media, io, "a.po"));
        TakeKeyframe (media, 1);
        Write (media, 3, 0x11);
        earlier = TakeKeyframe (media, 2);

        Assert::AreEqual (S_OK, media.Detach());
        Assert::AreEqual (S_OK, Attach (media, io, "a.po"));
        TakeKeyframe (media, 3);
        Write (media, 4, 0x22);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), Load (media, earlier));
        Assert::AreEqual (0x22, Read (media, 4));
    }


    //  MEDIA WHOLE IN KEYFRAMES, a 3.5-inch disk, has its written blocks in
    //  each keyframe, and one loads with no log.
    TEST_METHOD (WholeInKeyframes_HasTheBlocks)
    {
        FakeDiskFileIo     io;
        BlockDeviceMedia   media;
        std::vector<Byte>  keyframe;



        AddFile (io, "a.po");
        media.SetWholeInKeyframes();
        Assert::AreEqual (S_OK, Attach (media, io, "a.po"));

        Write (media, 3, 0x11);
        keyframe = Save (media);
        Write (media, 3, 0x22);

        Assert::IsTrue   (keyframe.size() > kBlock);
        Assert::AreEqual (S_OK, Load (media, keyframe));
        Assert::AreEqual (0x11, Read (media, 3));
    }
};
