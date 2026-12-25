#pragma once

#include "Pch.h"

#include "Core/IWorkQueue.h"
#include "Core/ThreadPoolWorkQueue.h"
#include "Debugger/Reverse/HistoryCellGrid.h"
#include "Debugger/Reverse/HistoryImageCache.h"
#include "Debugger/Reverse/HistoryMarks.h"
#include "Debugger/Reverse/HistoryPlayhead.h"
#include "Debugger/Reverse/KeyframeUnpacker.h"

class IHistoryFrameRenderer;
class KeyframeStore;
enum class KeyframeDrop;





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails
//
//  Pictures of the screen at evenly spaced points of reverse execution's
//  history, for a strip of them: the oldest keyframe held first, the live end
//  last. The points between lie on a grid fixed to absolute positions, every
//  multiple of a step chosen from the span held and the cell count, so while
//  history scrolls -- new keyframes at the live end, the oldest dropped -- a
//  point stays put: cells leave at the left and arrive at the right, and
//  only the new ones need drawing. The step changes only when the span moves
//  well away from what it was chosen for. Each point is the keyframe at or
//  before its grid position, so its picture is that keyframe's screen
//  exactly, and seeking to its position lands on what it shows. The live end
//  is drawn from the newest keyframe.
//
//  Threads. The strip's side (IDxuiImageStripSource, SetVisible) runs on the
//  UI thread. Service runs on the thread that runs the machine, once a
//  frame: it lays the points out over the keyframes, and while the strip is
//  visible copies at most one keyframe a turn out of the store still packed,
//  a few kilobytes, for a worker to unpack and draw through an
//  IHistoryFrameRenderer, so the machine's thread never unpacks or draws.
//  Thumbnails are paced by what they cost: the next goes once the time
//  since the last is kWorkShare times what that one took, so the worker is
//  busy at most a quarter of the time however slow the computer, and on a
//  fast one the strip fills at one picture a frame. Nothing is drawn while
//  the strip is hidden or while one is being drawn.
//
//  Each picture is drawn at full size. The strip keeps, for every point it
//  has drawn, a base copy at a fixed size no wider than kBaseMaxWidth and a
//  copy at its cell size made from that, the most recently used first out.
//  It keeps the full-size pictures of the cells the pointer rested on and of
//  the kPrefetchReach cells either side, and those of other points only in
//  room to spare. The cell under the pointer and then those around it are
//  drawn ahead of every thumbnail and without waiting out the thumbnails'
//  pace, so a preview turns sharp as soon as one picture can be drawn, and
//  at once on a move to a neighbor. A new cell size is met by scaling the
//  base copies again, not by drawing anything again. A cell whose point has
//  no picture yet shows the last picture it showed, so the live end does not
//  blink out each time it moves on. After a resize moves the points, a cell
//  with none shows the nearest point's picture until its own is drawn. Whatever
//  picture a cell shows, its preview and its own labels are of that
//  picture's snapshot, so the time a cell gives always matches the screen
//  it shows.
//
//  Along the strip, every point is a cycle: the cells' points by their
//  cycles, a straight line between one and the next, the leading end the
//  oldest history and the trailing end where history ends. The labels under
//  the pointer give that cycle and the host's clock there, and a click
//  seeks to it, as a drag of the playhead line does. A line let go stays
//  where it was dropped, labeled for that point, until the seek there has
//  landed, so it never springs back to where the machine stood.
//
//  Where the machine stands, live or replaying history, is told to it by
//  the machine thread every turn, so the strip can mark that cell.
//
//  The marks along the strip, a reset or a gap in recording, are published
//  by the machine thread with SetMarks, each at a history cycle, and drawn
//  at that cycle's offset along the cells.
//
//  Any number of strips can display the same history at once. Each strip
//  opened with OpenStrip has a separate cell count and size, points,
//  thumbnails at that cell size, hovered cell and visibility. The keyframes'
//  pictures, their base copies and the full-size previews are shared, so a
//  picture drawn for one strip is scaled for every other and nothing is
//  drawn twice. The source methods of HistoryThumbnails itself act on the
//  first strip, the debugger's.
//
////////////////////////////////////////////////////////////////////////////////

class HistoryThumbnails : public IDxuiImageStripSource
{
public:
    class StripView;

    using SeekFn   = std::function<void (const HistoryThumbnailCell & cell)>;
    using ClockFn  = std::function<double()>;
    using RowFn    = std::function<void (const KeyframeBranch & branch, std::wstring & outRanFor, std::wstring & outLeftAt)>;
    using BranchFn = std::function<void (uint32_t branchId)>;

    static constexpr int     kWorkShare               = 4;
    static constexpr size_t  kPreviewCount            = 16;
    static constexpr size_t  kMinThumbCount           = 64;
    static constexpr int     kBaseMaxWidth            = 192;
    static constexpr size_t  kPrefetchReach           = 2;

    //  The fork row of the branch the machine is on, which no branch left
    //  behind has as its id.
    static constexpr uint32_t  kActiveBranchId        = UINT32_MAX;

                       HistoryThumbnails  (IHistoryFrameRenderer & renderer);
                       ~HistoryThumbnails () override;

    HistoryThumbnails             (const HistoryThumbnails &) = delete;
    HistoryThumbnails & operator= (const HistoryThumbnails &) = delete;

    //  Production runs the drawing on a pool thread of its own; a test hands
    //  in a queue it runs itself, and a clock it moves itself.
    void               SetWorkQueue (IWorkQueue * queue);
    void               SetClock     (ClockFn clock)  { m_clock = std::move (clock); }
    void               SetOnSeek    (SeekFn onSeek)  { m_onSeek = std::move (onSeek); }

    //  A fork mark's rows: their text, the row under the pointer (0 once
    //  none is), and a click on one, which switches to that branch.
    void               SetRowLabeler      (RowFn labeler)     { m_rowLabeler = std::move (labeler); }
    void               SetOnBranchHover   (BranchFn onHover)  { m_onBranchHover = std::move (onHover); }
    void               SetOnBranchSwitch  (BranchFn onSwitch) { m_onBranchSwitch = std::move (onSwitch); }

    //  UI thread. SetVisible, GetCells and GetCellLayout are the first
    //  strip's; IsVisible is true while any strip is visible.
    void      SetVisible    (bool visible)   { SetVisible (kFirstStrip, visible); }
    bool      IsVisible     () const;
    uint64_t  GetVersion    () const         { return m_version.load (std::memory_order_acquire); }
    void      GetCells      (std::vector<HistoryThumbnailCell> & outCells) const;
    void      GetCellLayout (int & outCount, SIZE & outCellPx) const { GetCellLayout (kFirstStrip, outCount, outCellPx); }

    //  Another strip over the same history, closed when the view is
    //  destroyed.
    std::unique_ptr<StripView>  OpenStrip ();

    void          SetCellLayout            (int count, SIZE cellPx) override                                         { SetCellLayout (kFirstStrip, count, cellPx); }
    Image         GetCellImage             (int index) override                                                      { return GetCellImage (kFirstStrip, index); }
    Image         GetPreviewImage          (int index) override                                                      { return GetPreviewImage (kFirstStrip, index); }
    void          OnCellClicked            (int index) override                                                      { OnCellClicked (kFirstStrip, index); }
    int           GetMarkedCell            () override                                                               { return GetMarkedCell (kFirstStrip); }
    void          SetHoveredCell           (int index) override                                                      { SetHoveredCell (kFirstStrip, index); }
    bool          TryGetCellLabels         (int index, std::wstring & outTop, std::wstring & outBottom) override     { return TryGetCellLabels (kFirstStrip, index, outTop, outBottom); }
    bool          TryGetLabelsAt           (int index, float offset, std::wstring & outTop, std::wstring & outBottom) override { return TryGetLabelsAt (kFirstStrip, index, offset, outTop, outBottom); }
    void          OnStripClicked           (int index, float offset) override                                        { OnStripClicked (kFirstStrip, index, offset); }
    bool          TryGetPlayhead           (float & outOffset, std::wstring & outTop, std::wstring & outBottom) override { return TryGetPlayhead (kFirstStrip, outOffset, outTop, outBottom); }
    void          OnPlayheadDragged        (float offset, bool isFinal) override                                     { OnPlayheadDragged (kFirstStrip, offset, isFinal); }
    std::wstring  GetLeadingLabel          () override { return m_playhead.GetLeadingLabel(); }
    std::wstring  GetLeadingTip            () override;
    void          OnLeadingLabelClicked    () override { OnCellClicked (0); }
    std::wstring  GetTrailingLabel         () override;
    bool          IsTrailingLabelAccented  () override { return !m_playhead.HasEnded() && !m_playhead.IsBehindLive(); }
    bool          IsTrailingLabelClickable () override { return !m_playhead.HasEnded() && m_playhead.IsBehindLive(); }
    std::wstring  GetTrailingTip           () override;
    void          OnTrailingLabelClicked   () override;
    void          GetMarks                 (std::vector<DxuiStripMark> & outMarks) override                          { GetMarks (kFirstStrip, outMarks); }
    void          GetForkRows              (uint64_t markId, std::vector<DxuiStripForkRow> & outRows) override;
    void          OnForkRowHovered         (uint64_t rowId) override { if (m_onBranchHover) { m_onBranchHover (static_cast<uint32_t> (rowId)); } }
    void          OnForkRowClicked         (uint64_t rowId) override;

    //  UI thread: the picture of a branch's live end, or of the active path's
    //  at kActiveBranchId, null until drawn.
    Image         GetBranchPicture         (uint32_t branchId);
    bool          IsBehindLive             () const { return m_playhead.IsBehindLive(); }

    //  The machine's position and the line the user drags.
    HistoryPlayhead  & GetPlayhead () { return m_playhead; }

    //  Machine thread. The marks on the active path, and the branches left
    //  behind, are published with the cells.
    HRESULT  Service        (KeyframeStore & keyframes);
    void     Clear          ();
    void     SetMarks       (std::vector<HistoryTimelineMark> marks);
    void     SetBranches    (std::vector<KeyframeBranch> branches);

    //  The store whose drops the pictures follow: a keyframe dropped from
    //  the new end removes the pictures at its position, so a new keyframe
    //  taken at the same position is drawn again. Null detaches.
    void               Attach       (KeyframeStore * keyframes);
    void               WaitForWork  ();

    //  The time one picture took to unpack and draw, and how many have been
    //  drawn.
    double             GetLastRenderMs () const      { return m_lastRenderMs.load (std::memory_order_relaxed); }
    uint64_t           GetRenderCount  () const      { return m_renderCount.load (std::memory_order_relaxed); }

    //  Whether a thumbnail may go to the worker now, at nowMs, after the last
    //  went at lastSubmitMs and took lastWorkMs: so the worker is busy at most
    //  one part in kWorkShare of the time.
    static bool        IsRenderDue   (double nowMs, double lastSubmitMs, double lastWorkMs);

    //  What the timeline calls the state the machine is in.
    static PCWSTR      GetModeText      (bool isBehindLive);

    //  The glyph drawn for a mark, and the text its tip begins with.
    static wchar_t     GetMarkGlyph     (HistoryMarkKind kind);
    static PCWSTR      GetMarkText      (HistoryMarkKind kind);

    //  The fixed-size copy every cell size is scaled from: the picture itself
    //  when it is no wider than kBaseMaxWidth, else shrunk by a whole factor
    //  to fit.
    static Image       MakeBase      (const Image & full);

private:
    using PointMap = std::unordered_map<uint64_t, HistoryThumbnailCell>;

    static constexpr int  kFirstStrip = 0;

    //  The picture a cell last showed and the snapshot it is of, which is
    //  not the cell's point while that point is not drawn yet.
    struct ShownPicture
    {
        Image                 image;
        HistoryThumbnailCell  point;
    };

    //  One strip's cells over the history.
    struct StripState
    {
        int                                count       = 0;
        SIZE                               cellPx      = {};
        uint64_t                           layoutId    = 0;       // changes with the cell size, which outdates the thumbnails
        std::vector<HistoryThumbnailCell>  cells;
        HistoryImageCache                  thumbs      { kMinThumbCount };
        std::vector<ShownPicture>          shown;                 // the last picture each cell showed
        int                                hoveredCell = -1;
        bool                               useStandIns = false;   // set once a layout changes over pictures drawn
        bool                               isVisible   = false;
    };

    using StripMap = std::map<int, StripState>;

    //  The one picture in flight.
    struct Job
    {
        HistoryThumbnails      * owner     = nullptr;
        PackedKeyframe           packed;
        std::vector<Byte>        state;
        HistoryThumbnailCell     point;
        uint64_t                 position  = 0;
        SIZE                     thumbPx   = {};
        uint64_t                 layoutId  = 0;
        int                      strip     = -1;      // the strip the thumbnail is for
        uint64_t                 cutCount  = 0;       // m_cutCount when it went; a picture of a dropped keyframe is discarded
        uint32_t                 branchId  = 0;       // a branch's live end, not a point on the active path
        bool                     isPreview = false;   // asked for at full size, not only as a thumbnail
    };

    //  A strip's side, for the strip with id `strip`.
    void          SetVisible        (int strip, bool visible);
    void          GetCellLayout     (int strip, int & outCount, SIZE & outCellPx) const;
    void          SetCellLayout     (int strip, int count, SIZE cellPx);
    Image         GetCellImage      (int strip, int index);
    Image         GetPreviewImage   (int strip, int index);
    void          OnCellClicked     (int strip, int index);
    int           GetMarkedCell     (int strip);
    void          SetHoveredCell    (int strip, int index);
    bool          TryGetCellLabels  (int strip, int index, std::wstring & outTop, std::wstring & outBottom);
    bool          TryGetLabelsAt    (int strip, int index, float offset, std::wstring & outTop, std::wstring & outBottom);
    void          OnStripClicked    (int strip, int index, float offset);
    bool          TryGetPlayhead    (int strip, float & outOffset, std::wstring & outTop, std::wstring & outBottom);
    void          OnPlayheadDragged (int strip, float offset, bool isFinal);
    void          GetMarks          (int strip, std::vector<DxuiStripMark> & outMarks);
    void          CloseStrip        (int strip);

    static void   RunJob          (void * context);
    void          Draw            (Job & job);
    void          PutPoint        (const Job & job, const Image & full);
    bool          HasBranch       (uint32_t id) const;
    void          LayOutCells     (const KeyframeStore & keyframes);
    bool          TryPickWanted   (uint64_t & outPosition, bool & outIsPreview, int & outStrip);
    bool          TryPickThumb    (const StripState & strip, uint64_t & outPosition) const;
    bool          TryPickFull     (const StripState & strip, uint64_t & outPosition) const;
    HRESULT       TrySubmitBranch (KeyframeStore & keyframes, bool & outIsSubmitted);
    HRESULT       Submit          (int strip);
    bool          HasPicture      (const StripState & strip, uint64_t position) const;
    bool          IsWanted        (const StripState & strip, uint64_t position) const;
    Image         ScaleBase       (uint64_t position, SIZE cellPx);
    ShownPicture  ResolveShown    (StripState & strip, size_t index);
    bool          TryGetPointAt   (int strip, float offset, HistoryThumbnailCell & outPoint);
    StripState  * FindStrip       (int strip);
    void          SizeBases       ();
    void          PrunePoints     ();
    void          ForgetPoint     (uint64_t position);
    void          OnKeyframeDrop  (KeyframeDrop drop);
    void          ForgetPictures  (uint64_t from);
    void          ForgetBranches  ();
    double        GetNowMs        () const;
    void          Bump            ()              { m_version.fetch_add (1, std::memory_order_acq_rel); }

    IHistoryFrameRenderer           & m_renderer;
    ThreadPoolWorkQueue               m_ownQueue;
    IWorkQueue                      * m_queue        = nullptr;
    ClockFn                           m_clock;
    SeekFn                            m_onSeek;
    RowFn                             m_rowLabeler;
    BranchFn                          m_onBranchHover;
    BranchFn                          m_onBranchSwitch;

    std::atomic<uint64_t>             m_version      = 0;
    std::atomic<bool>                 m_isInFlight   = false;
    std::atomic<double>               m_lastRenderMs = 0.0;
    std::atomic<uint64_t>             m_renderCount  = 0;
    HistoryPlayhead                   m_playhead;

    //  Shared between the threads, under the lock.
    mutable std::mutex                m_lock;
    StripMap                          m_strips;
    int                               m_nextStrip    = kFirstStrip + 1;
    uint64_t                          m_cutCount     = 0;     // changes with each drop at the new end, which outdates the picture in flight
    HistoryImageCache                 m_bases        { kMinThumbCount };
    HistoryImageCache                 m_previews     { kPreviewCount };
    std::optional<uint64_t>           m_wantedPreview;
    PointMap                          m_points;              // the snapshot of every base copy held

    //  The marks and the branches left behind, published with the cells, and
    //  the pictures of the branches' live ends, under the lock too.
    std::vector<HistoryTimelineMark>     m_marks;
    std::vector<KeyframeBranch>          m_branches;
    std::unordered_map<uint32_t, Image>  m_branchPictures;   // each branch's live end, drawn
    std::set<uint32_t>                   m_wantedBranches;   // listed by a flyout and not drawn yet

    //  Machine thread's own.
    KeyframeStore                   * m_keyframes    = nullptr;
    Job                               m_job;
    KeyframeUnpacker                  m_unpacker;            // the worker's while a picture is in flight
    double                            m_lastSubmitMs = 0.0;
    std::optional<uint64_t>           m_pendingPick;         // a keyframe still being packed, passed over this turn
    bool                              m_hasSubmitted = false;
    std::map<int, uint64_t>           m_steps;               // each strip's grid step
};





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::StripView
//
//  A separate strip over the thumbnails' history, as an image strip
//  source. The end labels and their clicks are the history's, the same for
//  every strip. Its fork marks have no flyout.
//
////////////////////////////////////////////////////////////////////////////////

class HistoryThumbnails::StripView : public IDxuiImageStripSource
{
public:
    StripView  (HistoryThumbnails & owner, int id) : m_owner (owner), m_id (id) {}
    ~StripView () override                         { m_owner.CloseStrip (m_id); }

    StripView             (const StripView &) = delete;
    StripView & operator= (const StripView &) = delete;

    void          SetVisible    (bool visible)                         { m_owner.SetVisible (m_id, visible); }
    void          GetCellLayout (int & outCount, SIZE & outCellPx) const { m_owner.GetCellLayout (m_id, outCount, outCellPx); }

    void          SetCellLayout            (int count, SIZE cellPx) override                                         { m_owner.SetCellLayout (m_id, count, cellPx); }
    Image         GetCellImage             (int index) override                                                      { return m_owner.GetCellImage (m_id, index); }
    Image         GetPreviewImage          (int index) override                                                      { return m_owner.GetPreviewImage (m_id, index); }
    void          OnCellClicked            (int index) override                                                      { m_owner.OnCellClicked (m_id, index); }
    int           GetMarkedCell            () override                                                               { return m_owner.GetMarkedCell (m_id); }
    void          SetHoveredCell           (int index) override                                                      { m_owner.SetHoveredCell (m_id, index); }
    bool          TryGetCellLabels         (int index, std::wstring & outTop, std::wstring & outBottom) override     { return m_owner.TryGetCellLabels (m_id, index, outTop, outBottom); }
    bool          TryGetLabelsAt           (int index, float offset, std::wstring & outTop, std::wstring & outBottom) override { return m_owner.TryGetLabelsAt (m_id, index, offset, outTop, outBottom); }
    void          OnStripClicked           (int index, float offset) override                                        { m_owner.OnStripClicked (m_id, index, offset); }
    bool          TryGetPlayhead           (float & outOffset, std::wstring & outTop, std::wstring & outBottom) override { return m_owner.TryGetPlayhead (m_id, outOffset, outTop, outBottom); }
    void          OnPlayheadDragged        (float offset, bool isFinal) override                                     { m_owner.OnPlayheadDragged (m_id, offset, isFinal); }
    std::wstring  GetLeadingLabel          () override                                                               { return m_owner.GetLeadingLabel(); }
    std::wstring  GetLeadingTip            () override                                                               { return m_owner.GetLeadingTip(); }
    void          OnLeadingLabelClicked    () override                                                               { OnCellClicked (0); }
    std::wstring  GetTrailingLabel         () override                                                               { return m_owner.GetTrailingLabel(); }
    bool          IsTrailingLabelAccented  () override                                                               { return m_owner.IsTrailingLabelAccented(); }
    bool          IsTrailingLabelClickable () override                                                               { return m_owner.IsTrailingLabelClickable(); }
    std::wstring  GetTrailingTip           () override                                                               { return m_owner.GetTrailingTip(); }
    void          OnTrailingLabelClicked   () override                                                               { m_owner.OnTrailingLabelClicked(); }
    void          GetMarks                 (std::vector<DxuiStripMark> & outMarks) override;

private:
    HistoryThumbnails  & m_owner;
    int                  m_id = 0;
};
