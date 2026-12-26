#include "Pch.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/BlockDevice/BlockWriteLog.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLogTests
//
//  The written blocks at each version of a log, after appends, a replay's
//  repeated appends, folds, forks, a reset, and a trip through a state file's
//  bytes.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockWriteLogTests)
{
public:

    static constexpr uint64_t  kBase  = 100;
    static constexpr uint64_t  kFork  = 1000;
    static constexpr size_t    kBlock = 512;

    //  The blocks of the media a log is exported for, each one filled with
    //  its number plus kAttached.
    static constexpr uint32_t  kBlockCount = 16;
    static constexpr Byte      kAttached   = 0xA0;

    //  Where the first stretch's fields and its first base block are in an
    //  exported log.
    static constexpr size_t    kBaseVersionAt = 4;
    static constexpr size_t    kFirstBlockAt  = 25;


    static BlockWriteLog::Content MakeContent (Byte fill)
    {
        return std::make_shared<const std::vector<Byte>> (kBlock, fill);
    }


    //  Block 1 is written twice and block 2 once, at versions 101 to 103.
    static void Fill (BlockWriteLog & log)
    {
        log.Reset  ({}, kBase);
        log.Append (kBase + 1, 1, MakeContent (0x11));
        log.Append (kBase + 2, 2, MakeContent (0x22));
        log.Append (kBase + 3, 1, MakeContent (0x33));
    }


    //  The first byte of a block at a version, or -1 when the block isn't
    //  written there.
    static int GetFill (const BlockWriteLog & log, uint64_t version, uint32_t block)
    {
        BlockWriteLog::WrittenBlocks  written;



        Assert::AreEqual (S_OK, log.Resolve (version, written));

        return written.contains (block) ? (int) written[block]->front() : -1;
    }


    //  A base with block 9, the writes of Fill, a fork before the last one
    //  that writes block 3, and a state load's blocks.
    static BlockWriteLog MakeForkedLog()
    {
        BlockWriteLog                 log;
        BlockWriteLog::WrittenBlocks  base;
        BlockWriteLog::WrittenBlocks  loaded;



        base[9]   = MakeContent (0x99);
        loaded[5] = MakeContent (0x55);

        log.Reset  (base, kBase);
        log.Append (kBase + 1, 1, MakeContent (0x11));
        log.Append (kBase + 2, 2, MakeContent (0x22));
        log.Append (kBase + 3, 1, MakeContent (0x33));
        log.Fork   (kBase + 2, kFork);
        log.Append (kFork + 1, 3, MakeContent (0x44));
        log.Begin  (loaded, kFork * 2);

        return log;
    }


    static std::vector<Byte> ExportLog (const BlockWriteLog & log)
    {
        StateWriter  writer;
        HRESULT      hr = S_OK;



        hr = log.Export ([] (uint32_t block, std::span<Byte> outBytes)
        {
            std::fill (outBytes.begin(), outBytes.end(), (Byte) (kAttached + block));
            return S_OK;
        }, writer);

        Assert::AreEqual (S_OK, hr);

        return writer.TakeBytes();
    }


    //  Import fails on `bytes`, and the log it would replace is the same.
    static void AssertBadData (const std::vector<Byte> & bytes, const wchar_t * what)
    {
        StateReader    reader (bytes);
        BlockWriteLog  log;
        uint64_t       revision = 0;



        Fill (log);
        revision = log.GetRevision();

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), log.Import (reader, kBlockCount), what);
        Assert::AreEqual (revision, log.GetRevision(), what);
        Assert::AreEqual (0x33, GetFill (log, kBase + 3, 1), what);
        Assert::AreEqual (kBase + 3, log.GetLastVersion(), what);
    }


    //  EACH VERSION HAS THE BLOCKS AS THEY WERE AT IT.
    TEST_METHOD (Resolve_EachVersionHasItsBlocks)
    {
        BlockWriteLog  log;



        Fill (log);

        Assert::AreEqual (-1,   GetFill (log, kBase,     1));
        Assert::AreEqual (0x11, GetFill (log, kBase + 1, 1));
        Assert::AreEqual (-1,   GetFill (log, kBase + 1, 2));
        Assert::AreEqual (0x11, GetFill (log, kBase + 2, 1));
        Assert::AreEqual (0x22, GetFill (log, kBase + 2, 2));
        Assert::AreEqual (0x33, GetFill (log, kBase + 3, 1));
    }


    //  A VERSION OUTSIDE THE LOG FAILS, and the output isn't changed.
    TEST_METHOD (Resolve_OutsideTheLogFails)
    {
        BlockWriteLog                 log;
        BlockWriteLog::WrittenBlocks  written;



        Fill (log);
        written[9] = MakeContent (0x99);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), log.Resolve (kBase - 1, written));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), log.Resolve (kBase + 4, written));
        Assert::AreEqual<size_t> (1, written.size());
        Assert::IsTrue (written.contains (9));
    }


    //  A REPLAYED WRITE WITH THE SAME BLOCK AND BYTES changes nothing, so the
    //  versions after it are in the log.
    TEST_METHOD (Append_TheSameWriteChangesNothing)
    {
        BlockWriteLog  log;



        Fill (log);
        log.Append (kBase + 1, 1, MakeContent (0x11));

        Assert::AreEqual (kBase + 3, log.GetLastVersion());
        Assert::AreEqual (0x33, GetFill (log, kBase + 3, 1));
    }


    //  OTHER BYTES, OR ANOTHER BLOCK, drops the versions after it.
    TEST_METHOD (Append_ADifferentWriteDropsLaterVersions)
    {
        BlockWriteLog  bytes;
        BlockWriteLog  block;



        Fill (bytes);
        bytes.Append (kBase + 2, 2, MakeContent (0x77));

        Assert::AreEqual (kBase + 2, bytes.GetLastVersion());
        Assert::AreEqual (0x77, GetFill (bytes, kBase + 2, 2));
        Assert::AreEqual (0x11, GetFill (bytes, kBase + 2, 1));

        Fill (block);
        block.Append (kBase + 2, 3, MakeContent (0x22));

        Assert::AreEqual (kBase + 2, block.GetLastVersion());
        Assert::AreEqual (-1,   GetFill (block, kBase + 2, 2));
        Assert::AreEqual (0x22, GetFill (block, kBase + 2, 3));
    }


    //  A FOLD MOVES THE BASE UP: the version folded to and those after it have
    //  the same blocks, and an earlier one fails.
    TEST_METHOD (FoldTo_DropsEarlierVersions)
    {
        BlockWriteLog                 log;
        BlockWriteLog::WrittenBlocks  written;



        Fill (log);
        log.FoldTo (kBase + 2);

        Assert::AreEqual (kBase + 2, log.GetBaseVersion());
        Assert::AreEqual<size_t> (1, log.GetEntryCount());
        Assert::AreEqual (0x11, GetFill (log, kBase + 2, 1));
        Assert::AreEqual (0x22, GetFill (log, kBase + 2, 2));
        Assert::AreEqual (0x33, GetFill (log, kBase + 3, 1));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), log.Resolve (kBase + 1, written));

        log.FoldTo (kBase + 1);

        Assert::AreEqual (kBase + 2, log.GetBaseVersion(), L"a fold to an earlier version does nothing");
    }


    //  A COPY RESOLVES ITS VERSIONS AFTER A FOLD of the log it was made from.
    TEST_METHOD (Copy_HasTheVersionsAFoldDrops)
    {
        BlockWriteLog  log;



        Fill (log);

        BlockWriteLog  copy = log;

        log.FoldTo (kBase + 3);

        Assert::AreEqual (kBase, copy.GetBaseVersion());
        Assert::AreEqual (-1,   GetFill (copy, kBase,     1));
        Assert::AreEqual (0x11, GetFill (copy, kBase + 1, 1));
        Assert::AreEqual (0x22, GetFill (copy, kBase + 2, 2));
        Assert::AreEqual (0x33, GetFill (copy, kBase + 3, 1));
    }


    //  A COPY HAS THE BLOCKS AS THEY WERE after other writes replace the later
    //  versions of the log it was made from.
    TEST_METHOD (Copy_HasTheBlocksFromBeforeARewrite)
    {
        BlockWriteLog  log;



        Fill (log);

        BlockWriteLog  copy = log;

        log.Append (kBase + 1, 1, MakeContent (0x77));
        log.Append (kBase + 2, 2, MakeContent (0x88));

        Assert::AreEqual (0x77, GetFill (log,  kBase + 1, 1));
        Assert::AreEqual (0x11, GetFill (copy, kBase + 1, 1));
        Assert::AreEqual (0x22, GetFill (copy, kBase + 2, 2));
        Assert::AreEqual (0x33, GetFill (copy, kBase + 3, 1));
    }


    //  THE REVISION CHANGES WITH THE LOG, and a copy has the revision it was
    //  made at. A repeated write and a fold that drops nothing change nothing.
    TEST_METHOD (Revision_ChangesWithTheLog)
    {
        BlockWriteLog  log;
        uint64_t       filled = 0;



        Fill (log);
        filled = log.GetRevision();

        BlockWriteLog  copy = log;

        log.Append (kBase + 1, 1, MakeContent (0x11));
        log.FoldTo (kBase);
        Assert::AreEqual (filled, log.GetRevision());

        log.FoldTo (kBase + 1);
        Assert::AreNotEqual (filled, log.GetRevision());
        Assert::AreEqual    (filled, copy.GetRevision());

        filled = log.GetRevision();
        log.Append (kBase + 4, 1, MakeContent (0x44));
        Assert::AreNotEqual (filled, log.GetRevision());

        filled = log.GetRevision();
        log.Reset ({}, kBase);
        Assert::AreNotEqual (filled, log.GetRevision());
    }


    //  AFTER A RESET, THE LOG HAS ONLY THE BLOCKS PASSED, at the version
    //  passed.
    TEST_METHOD (Reset_BeginsAgain)
    {
        BlockWriteLog                 log;
        BlockWriteLog::WrittenBlocks  written;



        Fill (log);
        written[5] = MakeContent (0x55);
        log.Reset (written, kBase * 2);

        Assert::AreEqual<size_t> (0, log.GetEntryCount());
        Assert::AreEqual (0x55, GetFill (log, kBase * 2, 5));
        Assert::AreEqual (-1,   GetFill (log, kBase * 2, 1));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), log.Resolve (kBase + 3, written));
    }





    //  AFTER A FORK, EACH SIDE HAS ITS WRITES: the versions from before the
    //  fork are on both, and a write on one side isn't on the other.
    TEST_METHOD (Fork_EachSideHasItsWrites)
    {
        BlockWriteLog  log;



        Fill (log);
        log.Fork   (kBase + 1, kFork);
        log.Append (kFork + 1, 2, MakeContent (0x77));

        Assert::AreEqual (0x11, GetFill (log, kFork,     1));
        Assert::AreEqual (-1,   GetFill (log, kFork,     2));
        Assert::AreEqual (0x77, GetFill (log, kFork + 1, 2));
        Assert::AreEqual (0x11, GetFill (log, kFork + 1, 1));
        Assert::AreEqual (0x22, GetFill (log, kBase + 3, 2));
        Assert::AreEqual (0x33, GetFill (log, kBase + 3, 1));
    }





    //  A SIDE NO VERSION NEEDS IS DROPPED, and so are its writes. The other
    //  side has every block it had, whichever side is dropped.
    TEST_METHOD (DropUnused_DropsASideOfAFork)
    {
        BlockWriteLog  log;
        BlockWriteLog  other;
        uint64_t       first[]  = { kBase + 1, kBase + 3 };
        uint64_t       second[] = { kFork + 1 };



        Fill (log);
        log.Fork   (kBase + 1, kFork);
        log.Append (kFork + 1, 2, MakeContent (0x77));
        other = log;

        log.DropUnused (first);
        Assert::IsFalse  (log.HasVersion (kFork + 1));
        Assert::AreEqual (0x11, GetFill (log, kBase + 1, 1));
        Assert::AreEqual (0x33, GetFill (log, kBase + 3, 1));
        Assert::AreEqual<size_t> (2, log.GetEntryCount(), L"the write before the first version is folded");

        other.DropUnused (second);
        Assert::IsFalse  (other.HasVersion (kBase + 3));
        Assert::AreEqual (0x11, GetFill (other, kFork + 1, 1));
        Assert::AreEqual (0x77, GetFill (other, kFork + 1, 2));
        Assert::AreEqual<size_t> (0, other.GetEntryCount());
    }





    //  A VERSION FROM BEFORE A FORK, and those on both sides, are left with
    //  their blocks when each is needed, over a chain of forks.
    TEST_METHOD (DropUnused_KeepsEachVersionsBlocks)
    {
        BlockWriteLog  log;
        uint64_t       needed[] = { kBase + 2, kBase + 3, kFork + 1, kFork * 2 };



        Fill (log);
        log.Fork   (kBase + 2, kFork);
        log.Append (kFork + 1, 3, MakeContent (0x77));
        log.Append (kFork + 2, 3, MakeContent (0x78));
        log.Fork   (kFork + 1, kFork * 2);
        log.DropUnused (needed);

        Assert::AreEqual (0x11, GetFill (log, kBase + 2, 1));
        Assert::AreEqual (0x33, GetFill (log, kBase + 3, 1));
        Assert::AreEqual (0x77, GetFill (log, kFork + 1, 3));
        Assert::AreEqual (0x77, GetFill (log, kFork * 2, 3));
        Assert::AreEqual (0x22, GetFill (log, kFork * 2, 2));
        Assert::IsFalse  (log.HasVersion (kFork + 2), L"a write no version needs");
    }





    //  A STATE LOAD'S BLOCKS are at their version, and the versions from
    //  before have theirs.
    TEST_METHOD (Begin_LeavesTheEarlierVersions)
    {
        BlockWriteLog                 log;
        BlockWriteLog::WrittenBlocks  written;



        Fill (log);
        written[5] = MakeContent (0x55);
        log.Begin (written, kFork);

        Assert::AreEqual (0x55, GetFill (log, kFork,     5));
        Assert::AreEqual (-1,   GetFill (log, kFork,     1));
        Assert::AreEqual (0x33, GetFill (log, kBase + 3, 1));
        Assert::AreEqual (-1,   GetFill (log, kBase + 3, 5));
    }





    //  A LOG IS UNIFORM with no write, forked or not. A write or a state
    //  load's blocks end that.
    TEST_METHOD (IsUniform_EndsWithAWriteOrALoad)
    {
        BlockWriteLog  log;



        log.Reset ({}, kBase);
        Assert::IsTrue (log.IsUniform());

        log.Fork (kBase, kFork);
        Assert::IsTrue (log.IsUniform());

        BlockWriteLog  loaded = log;

        log.Append (kFork + 1, 1, MakeContent (0x11));
        Assert::IsFalse (log.IsUniform());

        loaded.Begin ({}, kFork * 2);
        Assert::IsFalse (loaded.IsUniform());
    }





    //  A LOG EXPORTED AND IMPORTED HAS EACH VERSION'S BLOCKS. A block that a
    //  later version or another branch wrote has its attached content.
    TEST_METHOD (Export_ThenImport_EachVersionHasItsBlocks)
    {
        std::vector<Byte>  bytes    = ExportLog (MakeForkedLog());
        StateReader        reader (bytes);
        BlockWriteLog      log;
        uint64_t           revision = 0;



        Fill (log);
        revision = log.GetRevision();

        Assert::AreEqual (S_OK, log.Import (reader, kBlockCount));
        Assert::IsTrue   (reader.IsAtEnd());
        Assert::IsTrue   (log.GetRevision() != revision);

        Assert::AreEqual (0xA1, GetFill (log, kBase,         1), L"attached: written later");
        Assert::AreEqual (0xA2, GetFill (log, kBase,         2), L"attached: written later");
        Assert::AreEqual (0xA3, GetFill (log, kBase,         3), L"attached: written on the branch");
        Assert::AreEqual (0xA5, GetFill (log, kBase,         5), L"attached: in the loaded state");
        Assert::AreEqual (0x99, GetFill (log, kBase,         9), L"the base's content");
        Assert::AreEqual (-1,   GetFill (log, kBase,         4), L"a block nothing wrote");

        Assert::AreEqual (0x11, GetFill (log, kBase + 1,     1));
        Assert::AreEqual (0xA2, GetFill (log, kBase + 1,     2));
        Assert::AreEqual (0x22, GetFill (log, kBase + 2,     2));
        Assert::AreEqual (0x33, GetFill (log, kBase + 3,     1));

        Assert::AreEqual (0x11, GetFill (log, kFork,         1), L"forked before the last write");
        Assert::AreEqual (0xA3, GetFill (log, kFork,         3));
        Assert::AreEqual (0x44, GetFill (log, kFork + 1,     3));

        Assert::AreEqual (0x55, GetFill (log, kFork * 2,     5));
        Assert::AreEqual (0xA1, GetFill (log, kFork * 2,     1), L"attached: not in the loaded state");
        Assert::AreEqual (0xA9, GetFill (log, kFork * 2,     9));

        Assert::IsFalse  (log.HasVersion (kBase + 4));
        Assert::AreEqual (kFork * 2, log.GetLastVersion());
    }





    //  AN EXPORT FAILS WHEN A BLOCK CAN'T BE READ.
    TEST_METHOD (Export_FailsWhenAnAttachedBlockCantBeRead)
    {
        StateWriter  writer;



        Assert::AreEqual (E_ACCESSDENIED, MakeForkedLog().Export ([] (uint32_t, std::span<Byte>) { return E_ACCESSDENIED; }, writer));
    }





    //  DAMAGED BYTES FAIL AS BAD DATA, and the log is as it was.
    TEST_METHOD (Import_DamagedBytes_LeavesTheLog)
    {
        const std::vector<Byte>  bytes   = ExportLog (MakeForkedLog());
        std::vector<Byte>        damaged;
        BlockWriteLog            unknown;
        BlockWriteLog            early;



        for (size_t size : { (size_t) 0, (size_t) 3, kFirstBlockAt - 1, kFirstBlockAt + kBlock, bytes.size() / 2, bytes.size() - 1 })
        {
            damaged.assign (bytes.begin(), bytes.begin() + (ptrdiff_t) size);
            AssertBadData  (damaged, std::format (L"cut to {} bytes", size).c_str());
        }

        damaged                = bytes;
        damaged[kFirstBlockAt] = (Byte) kBlockCount;
        AssertBadData (damaged, L"a block past the end of the media");

        damaged                = bytes;
        damaged[kFirstBlockAt] = 2;
        AssertBadData (damaged, L"base blocks out of order");

        damaged    = bytes;
        damaged[3] = 0xFF;
        AssertBadData (damaged, L"more stretches than there are bytes for");

        damaged                     = bytes;
        damaged[kFirstBlockAt - 1]  = 0xFF;
        AssertBadData (damaged, L"more base blocks than the media has");

        damaged                 = bytes;
        damaged[kBaseVersionAt] = (Byte) (kBase + 1);
        AssertBadData (damaged, L"a write at its stretch's base version");

        unknown.Reset ({}, kBase);
        unknown.Fork  (kBase + 1, kFork);
        AssertBadData (ExportLog (unknown), L"a fork from a version that isn't in the log");

        early.Reset  ({}, kBase);
        early.Append (kFork, 1, MakeContent (0x11));
        early.Begin  ({}, kFork);
        AssertBadData (ExportLog (early), L"a stretch that begins at a version already in the log");
    }
};
