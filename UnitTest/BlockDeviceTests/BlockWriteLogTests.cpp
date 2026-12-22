#include "Pch.h"

#include "Devices/BlockDevice/BlockWriteLog.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLogTests
//
//  The written blocks at each version of a log, after appends, a replay's
//  repeated appends, folds and a reset.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockWriteLogTests)
{
public:

    static constexpr uint64_t  kBase  = 100;
    static constexpr size_t    kBlock = 512;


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


    //  A GROUP IS ONE VERSION with several blocks, and a write after it is the
    //  next.
    TEST_METHOD (AppendGroup_IsOneVersion)
    {
        BlockWriteLog  log;



        Fill (log);
        log.AppendGroup (kBase + 4, { { 1, MakeContent (0x44) }, { 5, MakeContent (0x55) } });
        log.Append      (kBase + 5, 5, MakeContent (0x66));

        Assert::AreEqual<size_t> (6, log.GetEntryCount());
        Assert::AreEqual (0x33, GetFill (log, kBase + 3, 1));
        Assert::AreEqual (-1,   GetFill (log, kBase + 3, 5));
        Assert::AreEqual (0x44, GetFill (log, kBase + 4, 1));
        Assert::AreEqual (0x55, GetFill (log, kBase + 4, 5));
        Assert::AreEqual (0x66, GetFill (log, kBase + 5, 5));

        log.FoldTo (kBase + 4);

        Assert::AreEqual<size_t> (1, log.GetEntryCount());
        Assert::AreEqual (0x44, GetFill (log, kBase + 4, 1));
        Assert::AreEqual (0x55, GetFill (log, kBase + 4, 5));
    }


    //  A GROUP DROPS the versions from its version on.
    TEST_METHOD (AppendGroup_DropsLaterVersions)
    {
        BlockWriteLog  log;



        Fill (log);
        log.AppendGroup (kBase + 2, { { 7, MakeContent (0x77) } });

        Assert::AreEqual (kBase + 2, log.GetLastVersion());
        Assert::AreEqual (0x11, GetFill (log, kBase + 2, 1));
        Assert::AreEqual (-1,   GetFill (log, kBase + 2, 2));
        Assert::AreEqual (0x77, GetFill (log, kBase + 2, 7));
    }


    //  ONE WRITE THAT MATCHES A GROUP'S FIRST BLOCK drops the group, since the
    //  version now has one block.
    TEST_METHOD (Append_AWriteInPlaceOfAGroupDropsIt)
    {
        BlockWriteLog  log;



        Fill (log);
        log.AppendGroup (kBase + 4, { { 1, MakeContent (0x44) }, { 5, MakeContent (0x55) } });
        log.Append      (kBase + 4, 1, MakeContent (0x44));

        Assert::AreEqual (kBase + 4, log.GetLastVersion());
        Assert::AreEqual (0x44, GetFill (log, kBase + 4, 1));
        Assert::AreEqual (-1,   GetFill (log, kBase + 4, 5));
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
};
