#include "Pch.h"

#include "HResultAssert.h"
#include "Core/UnicodeSymbols.h"
#include "Debugger/Reverse/HistoryMarks.h"
#include "Debugger/Reverse/HistoryThumbnails.h"
#include "Debugger/Reverse/IHistoryFrameRenderer.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Debugger/Reverse/KeyframeStore.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;


static constexpr size_t    s_kMarkStateBytes = 256;
static constexpr uint64_t  s_kMarkInterval   = 1000;
static constexpr uint64_t  s_kMarkStride     = 100;
static constexpr SIZE      s_kMarkCell       = { 4, 2 };





////////////////////////////////////////////////////////////////////////////////
//
//  BlankFrameRenderer
//
//  Draws every snapshot as one black pixel; the mark tests draw nothing.
//
////////////////////////////////////////////////////////////////////////////////

class BlankFrameRenderer : public IHistoryFrameRenderer
{
public:
    HRESULT Render (const std::vector<Byte>  & state,
                    std::vector<uint32_t>    & outBgra,
                    int                      & outWidth,
                    int                      & outHeight) override
    {
        (void) state;

        outWidth  = 1;
        outHeight = 1;
        outBgra.assign (1, 0xFF000000u);
        return S_OK;
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  MarkRig
//
//  Keyframes every s_kMarkStride positions, s_kMarkInterval cycles apart,
//  and a journal stamped with a position the test moves.
//
////////////////////////////////////////////////////////////////////////////////

class MarkRig
{
public:
    KeyframeStore                     store;
    InputJournal                      journal;
    HistoryMarks                      marks;
    std::vector<HistoryTimelineMark>  list;
    uint64_t                          position     = 0;
    bool                              isConfigured = false;



    MarkRig()
    {
        journal.SetOn             (true);
        journal.SetPositionSource (&position);
    }


    void Fill (size_t count, size_t first = 0)
    {
        KeyframeSettings   settings;
        std::vector<Byte>  state (s_kMarkStateBytes);
        HRESULT            hr = S_OK;



        settings.intervalCycles = s_kMarkInterval;

        if (!isConfigured)
        {
            store.Configure (settings);
            isConfigured = true;
        }

        for (size_t i = first; i < first + count; i++)
        {
            hr = store.Add (i * s_kMarkStride, i * s_kMarkInterval, state);
            AssertSucceeded (hr, L"Add");
        }
    }


    void RecordAt (uint64_t at, InputKind kind)
    {
        position = at;
        journal.Record (0, kind, 0, 0, std::string_view());
    }


    //  A fork at position: the keyframes from there on and the records
    //  made from there on go to a branch.
    void Fork (uint64_t at)
    {
        size_t   index = journal.GetBeginIndex();
        HRESULT  hr    = S_OK;



        while (index < journal.GetEndIndex() && journal.GetRecord (index).position < at)
        {
            index++;
        }

        hr = store.Fork (at, at / s_kMarkStride * s_kMarkInterval, journal, index);
        AssertSucceeded (hr, L"Fork");
    }

    bool Update()
    {
        uint64_t  endPosition = (store.GetArena().GetCount() > 0) ? store.GetArena().GetInfo (store.GetArena().GetCount() - 1).position : 0;
        uint64_t  endCycle    = (store.GetArena().GetCount() > 0) ? store.GetArena().GetInfo (store.GetArena().GetCount() - 1).cycle    : 0;



        return marks.Update (store, journal, endPosition, endCycle, list);
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryMarkTests
//
//  The marks on the timeline: one for each reset, power cycle, disk change,
//  write-protect change and state load in the journal, and one for each gap
//  in recording, each at the cycle its position falls at between the
//  keyframes; the journal read once, again after a cut; and the strip's
//  glyph, offset and tip for each.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (HistoryMarkTests)
{
public:

    TEST_METHOD (MarkingRecordsMakeMarksAtTheirCycles)
    {
        MarkRig  rig;



        rig.Fill (10);

        rig.RecordAt (120, InputKind::KeyPress);
        rig.RecordAt (150, InputKind::Reset);
        rig.RecordAt (420, InputKind::DiskEject);
        rig.RecordAt (420, InputKind::DiskMount);
        rig.RecordAt (700, InputKind::PowerCycle);
        rig.RecordAt (810, InputKind::StateLoad);

        Assert::IsTrue (rig.Update(), L"the first update lists the marks");

        Assert::AreEqual<size_t>   (4,    rig.list.size(),      L"a keystroke makes none, and a swap makes one");
        Assert::IsTrue             (HistoryMarkKind::Reset      == rig.list[0].kind, L"the reset first");
        Assert::AreEqual<uint64_t> (1500, rig.list[0].cycle,    L"halfway between the keyframes at 100 and 200");
        Assert::IsTrue             (HistoryMarkKind::DiskChange == rig.list[1].kind, L"then the swap");
        Assert::AreEqual<uint64_t> (4200, rig.list[1].cycle,    L"a fifth past the keyframe at 400");
        Assert::IsTrue             (HistoryMarkKind::PowerCycle == rig.list[2].kind, L"then the power cycle");
        Assert::AreEqual<uint64_t> (7000, rig.list[2].cycle,    L"on a keyframe exactly");
        Assert::IsTrue             (HistoryMarkKind::StateLoad  == rig.list[3].kind, L"then the state load");
    }


    TEST_METHOD (AGapMarksTheKeyframeAfterIt)
    {
        MarkRig  rig;



        rig.Fill (5);
        rig.store.MarkNewestGap (350);

        Assert::IsTrue (rig.Update(), L"the gap is listed");

        Assert::AreEqual<size_t>   (1,    rig.list.size(),   L"one mark");
        Assert::IsTrue             (HistoryMarkKind::Gap == rig.list[0].kind, L"a gap");
        Assert::AreEqual<uint64_t> (400,  rig.list[0].position, L"at the keyframe after it");
        Assert::AreEqual<uint64_t> (4000, rig.list[0].cycle,    L"at that keyframe's cycle");
    }


    TEST_METHOD (AnUpdateWithNothingNewReportsNoChange)
    {
        MarkRig  rig;



        rig.Fill (10);
        rig.RecordAt (150, InputKind::Reset);

        Assert::IsTrue  (rig.Update(), L"the first update");
        Assert::IsFalse (rig.Update(), L"nothing new");

        rig.RecordAt (160, InputKind::KeyPress);

        Assert::IsFalse (rig.Update(), L"a keystroke changes nothing");

        rig.RecordAt (170, InputKind::Reset);

        Assert::IsTrue           (rig.Update(), L"a second reset is new");
        Assert::AreEqual<size_t> (2, rig.list.size(), L"both resets");
    }


    TEST_METHOD (ACutAtTheEndReadsTheJournalAgain)
    {
        MarkRig  rig;
        size_t   cutAt = 0;



        rig.Fill (10);
        rig.RecordAt (150, InputKind::Reset);

        cutAt = rig.journal.GetEndIndex();

        rig.RecordAt (650, InputKind::PowerCycle);

        Assert::IsTrue           (rig.Update(), L"the first update");
        Assert::AreEqual<size_t> (2, rig.list.size(), L"both marks");

        rig.journal.Truncate (cutAt);
        rig.RecordAt (660, InputKind::Reset);

        Assert::IsTrue           (rig.Update(), L"the cut is seen");
        Assert::AreEqual<size_t> (2, rig.list.size(), L"the reset before the cut and the one after it");
        Assert::IsTrue           (HistoryMarkKind::Reset == rig.list[1].kind, L"the power cycle cut away");
        Assert::AreEqual<uint64_t> (660, rig.list[1].position, L"the reset made after the cut");
    }


    TEST_METHOD (MarksBeforeTheOldestKeyframeAreLeftOut)
    {
        MarkRig  rig;



        rig.Fill (9, 1);

        rig.RecordAt (50,  InputKind::Reset);
        rig.RecordAt (250, InputKind::Reset);

        Assert::IsTrue             (rig.Update(), L"the update lists the marks");
        Assert::AreEqual<size_t>   (1,   rig.list.size(),      L"only the reset inside history");
        Assert::AreEqual<uint64_t> (250, rig.list[0].position, L"the one at 250");
    }


    TEST_METHOD (AForkMarksWhereABranchBeginsWithTheCountThere)
    {
        MarkRig  rig;



        rig.Fill (10);
        rig.Fork (500);
        rig.Fill (5, 5);
        rig.Fork (500);
        rig.Fill (5, 5);
        rig.Fork (700);
        rig.Fill (3, 7);

        Assert::IsTrue (rig.Update(), L"the marks");

        Assert::AreEqual<size_t>   (2,    rig.list.size(), L"a mark at each fork position");
        Assert::IsTrue             (HistoryMarkKind::Fork == rig.list[0].kind, L"a fork");
        Assert::AreEqual<uint64_t> (500,  rig.list[0].position, L"at 500");
        Assert::AreEqual<int>      (2,    rig.list[0].count, L"where two branches begin");
        Assert::AreEqual<uint64_t> (5000, rig.list[0].cycle, L"at the cycle there");
        Assert::AreEqual<uint64_t> (700,  rig.list[1].position, L"and one at 700");
        Assert::AreEqual<int>      (1,    rig.list[1].count, L"where one begins");
    }


    TEST_METHOD (ABranchOfABranchMakesNoMark)
    {
        MarkRig  rig;



        rig.Fill (10);
        rig.Fork (700);
        rig.Fill (3, 7);
        rig.Fork (400);
        rig.Fill (6, 4);

        Assert::IsTrue (rig.Update(), L"the marks");

        Assert::AreEqual<size_t>   (1,   rig.list.size(), L"only the fork on the active path");
        Assert::AreEqual<uint64_t> (400, rig.list[0].position, L"at 400");
    }


    TEST_METHOD (AForkMarksRowsAreItsBranches)
    {
        MarkRig                        rig;
        BlankFrameRenderer             renderer;
        HistoryThumbnails              thumbnails (renderer);
        std::vector<KeyframeBranch>    branches;
        std::vector<DxuiStripForkRow>  rows;



        rig.Fill (10);
        rig.Fork (500);
        rig.Fill (5, 5);

        rig.store.GetArena().GetBranches (branches);

        thumbnails.SetBranches   (branches);
        thumbnails.SetRowLabeler ([] (const KeyframeBranch & branch, std::wstring & outRanFor, std::wstring & outLeftAt)
        {
            outRanFor = std::to_wstring (branch.liveEndCycle - branch.forkCycle);
            outLeftAt = std::to_wstring (branch.id);
        });

        thumbnails.GetForkRows (500, rows);

        Assert::AreEqual<size_t>   (2, rows.size(), L"the active branch's row and the branch's");
        Assert::AreEqual<uint64_t> (HistoryThumbnails::kActiveBranchId, rows[0].id, L"the active branch first");
        Assert::AreEqual<uint64_t> (branches[0].id, rows[1].id, L"keyed by the branch");
        Assert::AreEqual           (std::wstring (L"4000"), rows[1].ranFor, L"labeled by the labeler");
        Assert::IsNull             (rows[1].picture.get(), L"with no picture until one is drawn");

        thumbnails.GetForkRows (600, rows);

        Assert::IsTrue (rows.empty(), L"no rows at a position with no fork");
    }


    TEST_METHOD (AForkMarksBranchesAreListedTheMostRecentlyLeftFirst)
    {
        BlankFrameRenderer             renderer;
        HistoryThumbnails              thumbnails (renderer);
        std::vector<KeyframeBranch>    branches (3);
        std::vector<DxuiStripForkRow>  rows;
        std::vector<uint32_t>          switched;



        for (size_t i = 0; i < branches.size(); i++)
        {
            branches[i].id           = (uint32_t) i + 1;
            branches[i].forkPosition = 500;
            branches[i].forkCycle    = 5000;
        }

        branches[0].leftAtWallTime = 200;
        branches[1].leftAtWallTime = 300;
        branches[2].leftAtWallTime = 100;

        thumbnails.SetBranches             (branches);
        thumbnails.GetPlayhead().SetTime   (9000, 0, 9000);
        thumbnails.SetOnBranchSwitch       ([&] (uint32_t id) { switched.push_back (id); });
        thumbnails.SetRowLabeler           ([] (const KeyframeBranch & branch, std::wstring & outRanFor, std::wstring & outLeftAt)
        {
            outRanFor = std::to_wstring (branch.liveEndCycle - branch.forkCycle);
            outLeftAt = std::to_wstring (branch.id);
        });

        thumbnails.GetForkRows (500, rows);

        Assert::AreEqual<size_t>   (4, rows.size(), L"the active branch's row and the three branches'");
        Assert::AreEqual<uint64_t> (HistoryThumbnails::kActiveBranchId, rows[0].id, L"the active branch first");
        Assert::AreEqual           (std::wstring (L"4000"), rows[0].ranFor, L"which ran from the fork to where history ends");
        Assert::AreEqual<uint64_t> (2, rows[1].id, L"then the branch left last");
        Assert::AreEqual<uint64_t> (1, rows[2].id, L"then the one left before it");
        Assert::AreEqual<uint64_t> (3, rows[3].id, L"and the one left first");

        thumbnails.OnForkRowClicked (HistoryThumbnails::kActiveBranchId);
        thumbnails.OnForkRowClicked (2);

        Assert::AreEqual<size_t>   (1, switched.size(), L"a click on the active branch's row switches nothing");
        Assert::AreEqual<uint32_t> (2, switched[0], L"a click on another row switches to its branch");
    }

    TEST_METHOD (TheStripGetsEachMarksGlyphOffsetAndTip)
    {
        MarkRig                             rig;
        BlankFrameRenderer                  renderer;
        HistoryThumbnails                   thumbnails (renderer);
        std::vector<DxuiStripMark>          strip;
        std::vector<HistoryThumbnailCell>   cells;
        HRESULT                             hr = S_OK;



        rig.Fill (10);
        rig.RecordAt (300, InputKind::Reset);

        thumbnails.SetCellLayout              (4, s_kMarkCell);
        thumbnails.GetPlayhead().SetTime      (9000, 0, 9000);
        thumbnails.GetPlayhead().SetLabeler   ([] (uint64_t cycle, uint64_t wallTime, std::wstring & outTop, std::wstring & outBottom)
        {
            (void) wallTime;

            outTop    = std::to_wstring (cycle);
            outBottom.clear();
        });

        hr = thumbnails.Service (rig.store);
        AssertSucceeded (hr, L"Service");

        Assert::IsTrue (rig.Update(), L"the marks");

        thumbnails.SetMarks (rig.list);
        thumbnails.GetMarks (strip);
        thumbnails.GetCells (cells);

        Assert::AreEqual<size_t> (1, strip.size(), L"one mark on the strip");
        Assert::AreEqual (HistoryCellGrid::GetPlayheadOffset (cells, 3000, 9000), strip[0].offset, L"at its cycle's offset");
        Assert::AreEqual (s_kpszMdl2Refresh[0], strip[0].glyph, L"a reset's glyph");
        Assert::AreEqual (std::wstring (L"Reset at 3000"), strip[0].tip, L"its text and the labeler's top line");
        Assert::IsFalse  (strip[0].hasRows, L"no flyout");
    }
};
