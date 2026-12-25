#include "Pch.h"

#include "Debugger/Reverse/HistoryThumbnails.h"
#include "Video/ImageShrink.h"
#include "Debugger/Reverse/IHistoryFrameRenderer.h"
#include "Debugger/Reverse/KeyframeStore.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::HistoryThumbnails
//
////////////////////////////////////////////////////////////////////////////////

HistoryThumbnails::HistoryThumbnails (IHistoryFrameRenderer & renderer) :
    m_renderer (renderer)
{
    m_job.owner = this;

    m_strips.try_emplace (kFirstStrip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::~HistoryThumbnails
//
//  The picture in flight draws into this object, so it finishes first.
//
////////////////////////////////////////////////////////////////////////////////

HistoryThumbnails::~HistoryThumbnails()
{
    WaitForWork();
    Attach (nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::SetWorkQueue
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::SetWorkQueue (IWorkQueue * queue)
{
    WaitForWork();

    m_queue = queue;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::WaitForWork
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::WaitForWork()
{
    if (m_queue != nullptr)
    {
        m_queue->WaitAll();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::GetCells
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::GetCells (std::vector<HistoryThumbnailCell> & outCells) const
{
    std::lock_guard<std::mutex>  held (m_lock);



    outCells = m_strips.at (kFirstStrip).cells;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::IsVisible
//
////////////////////////////////////////////////////////////////////////////////

bool HistoryThumbnails::IsVisible() const
{
    std::lock_guard<std::mutex>  held (m_lock);



    return std::any_of (m_strips.begin(), m_strips.end(), [] (const StripMap::value_type & entry) { return entry.second.isVisible; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::SetVisible
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::SetVisible (
    int   strip,
    bool  visible)
{
    std::lock_guard<std::mutex>  held (m_lock);
    StripState                 * state = FindStrip (strip);



    if (state != nullptr)
    {
        state->isVisible = visible;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::OpenStrip
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<HistoryThumbnails::StripView> HistoryThumbnails::OpenStrip()
{
    int  id = 0;



    {
        std::lock_guard<std::mutex>  held (m_lock);

        id = m_nextStrip++;
        m_strips.try_emplace (id);
    }

    return std::make_unique<StripView> (*this, id);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::CloseStrip
//
//  A picture in flight for the strip is filed only in the shared caches
//  when it lands.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::CloseStrip (int strip)
{
    {
        std::lock_guard<std::mutex>  held (m_lock);

        m_strips.erase (strip);
        SizeBases();
    }

    Bump();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::FindStrip
//
//  Under the lock. Null for a strip closed since.
//
////////////////////////////////////////////////////////////////////////////////

HistoryThumbnails::StripState * HistoryThumbnails::FindStrip (int strip)
{
    StripMap::iterator  found = m_strips.find (strip);



    return (found != m_strips.end()) ? &found->second : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::SizeBases
//
//  Under the lock. The base copies are shared, so there is room for twice
//  the cells of the strip with the most.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::SizeBases()
{
    size_t  capacity = kMinThumbCount;



    for (const StripMap::value_type & entry : m_strips)
    {
        capacity = (std::max) (capacity, (size_t) entry.second.count * 2);
    }

    m_bases.SetCapacity (capacity);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::GetCellLayout
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::GetCellLayout (
    int     strip,
    int   & outCount,
    SIZE  & outCellPx) const
{
    std::lock_guard<std::mutex>  held (m_lock);
    StripMap::const_iterator     found  = m_strips.find (strip);
    bool                         isOpen = found != m_strips.end();



    outCount  = isOpen ? found->second.count  : 0;
    outCellPx = isOpen ? found->second.cellPx : SIZE {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::SetCellLayout
//
//  A new cell size outdates every thumbnail of the strip, though not the
//  base copies they are scaled from. A new count moves the points, so each
//  cell's last picture is cleared. The caches have room for twice the cell
//  count, so the thumbnails just scrolled past are not dropped.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::SetCellLayout (
    int   strip,
    int   count,
    SIZE  cellPx)
{
    std::lock_guard<std::mutex>  held (m_lock);
    StripState                 * state      = FindStrip (strip);
    bool                         isNewSize  = false;
    bool                         isNewCount = false;



    if (state == nullptr)
    {
        return;
    }

    isNewSize  = cellPx.cx != state->cellPx.cx || cellPx.cy != state->cellPx.cy;
    isNewCount = count != state->count;

    if (!isNewSize && !isNewCount)
    {
        return;
    }

    if (isNewSize)
    {
        state->cellPx = cellPx;
        state->layoutId++;
        state->thumbs.Clear();
    }

    state->count       = (std::max) (count, 0);
    state->useStandIns = state->useStandIns || m_bases.GetCount() > 0;

    state->thumbs.SetCapacity ((std::max) (kMinThumbCount, (size_t) state->count * 2));
    state->shown.assign ((size_t) state->count, ShownPicture {});
    SizeBases();

    Bump();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::GetCellImage
//
////////////////////////////////////////////////////////////////////////////////

HistoryThumbnails::Image HistoryThumbnails::GetCellImage (
    int  strip,
    int  index)
{
    std::lock_guard<std::mutex>  held (m_lock);
    StripState                 * state = FindStrip (strip);



    if (state == nullptr || index < 0 || (size_t) index >= state->cells.size())
    {
        return nullptr;
    }

    return ResolveShown (*state, (size_t) index).image;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::ResolveShown
//
//  Under the lock: the picture cell `index` shows and the snapshot it is
//  of. A thumbnail missing at this cell size is scaled from its point's base
//  copy and kept. A cell whose point is not drawn yet keeps the picture it
//  last showed, so it never goes blank between one point and the next. With
//  none, once a layout has changed over pictures already drawn, it shows the
//  nearest point drawn, scaled once and kept as shown, so a resize never
//  empties the strip while the new points are drawn.
//
////////////////////////////////////////////////////////////////////////////////

HistoryThumbnails::ShownPicture HistoryThumbnails::ResolveShown (
    StripState  & strip,
    size_t        index)
{
    const HistoryThumbnailCell  & cell    = strip.cells[index];
    Image                         image;
    uint64_t                      nearest = 0;
    bool                          isNear  = false;
    PointMap::const_iterator      found;



    if (strip.shown.size() < strip.cells.size())
    {
        strip.shown.resize (strip.cells.size());
    }

    image = strip.thumbs.Find (cell.position);

    if (image == nullptr)
    {
        image = ScaleBase (cell.position, strip.cellPx);

        if (image != nullptr)
        {
            strip.thumbs.Put (cell.position, image);
        }
    }

    if (image != nullptr)
    {
        strip.shown[index] = ShownPicture { image, cell };
        return strip.shown[index];
    }

    if (strip.shown[index].image != nullptr || !strip.useStandIns)
    {
        return strip.shown[index];
    }

    isNear = m_bases.TryFindNearest (cell.position, nearest);
    found  = isNear ? m_points.find (nearest) : m_points.end();

    if (found != m_points.end())
    {
        strip.shown[index] = ShownPicture { ScaleBase (nearest, strip.cellPx), found->second };
    }

    return strip.shown[index];
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::GetPreviewImage
//
//  The full-size picture of the snapshot the cell shows, so the preview and
//  the cell's labels agree with its picture; while the cell still shows an
//  older snapshot, that one's when there is one to hand. The cell's own
//  point not drawn at full size yet is asked for, ahead of every thumbnail.
//
////////////////////////////////////////////////////////////////////////////////

HistoryThumbnails::Image HistoryThumbnails::GetPreviewImage (
    int  strip,
    int  index)
{
    std::lock_guard<std::mutex>  held (m_lock);
    StripState                 * state    = FindStrip (strip);
    ShownPicture                 shown;
    uint64_t                     position = 0;



    if (state == nullptr || index < 0 || (size_t) index >= state->cells.size())
    {
        return nullptr;
    }

    shown    = ResolveShown (*state, (size_t) index);
    position = state->cells[(size_t) index].position;

    if (!m_previews.Contains (position))
    {
        m_wantedPreview = position;
    }

    return m_previews.Find ((shown.image != nullptr) ? shown.point.position : position);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::OnCellClicked
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::OnCellClicked (
    int  strip,
    int  index)
{
    HistoryThumbnailCell  cell;
    bool                  isCell = false;



    {
        std::lock_guard<std::mutex>  held (m_lock);
        StripState                 * state = FindStrip (strip);

        isCell = state != nullptr && index >= 0 && (size_t) index < state->cells.size();

        if (isCell)
        {
            cell = state->cells[(size_t) index];
        }
    }

    if (isCell && m_onSeek)
    {
        m_onSeek (cell);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::GetTrailingLabel
//
//  Live while recording is on; with recording off, the time history ends
//  at, in the start time's format.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring HistoryThumbnails::GetTrailingLabel()
{
    return m_playhead.HasEnded() ? m_playhead.GetEndLabel() : std::wstring (GetModeText (false));
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::GetTrailingTip
//
////////////////////////////////////////////////////////////////////////////////

std::wstring HistoryThumbnails::GetTrailingTip()
{
    if (m_playhead.HasEnded())
    {
        return L"End of history";
    }

    return m_playhead.IsBehindLive() ? L"Return to live" : L"Running live";
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::GetLeadingTip
//
//  A click on the start time seeks to the first cell, the oldest keyframe
//  held.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring HistoryThumbnails::GetLeadingTip()
{
    return L"Go to the start of history";
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::OnTrailingLabelClicked
//
//  Replaying, Live goes live, as a seek to the live end does; live, it has
//  nowhere to go.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::OnTrailingLabelClicked()
{
    HistoryThumbnailCell  live;



    if (!m_playhead.IsBehindLive() || !m_onSeek)
    {
        return;
    }

    live.isLive = true;

    m_onSeek (live);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::Service
//
//  Lays the points out again, and while the strip shows and nothing is being
//  drawn, copies the keyframe the next wanted picture comes from out of the
//  store, still packed, and hands it to the worker to unpack and draw: a
//  full-size picture for the pointer at once, a thumbnail once IsRenderDue.
//  Copying is the only part on this thread, and it never waits for a
//  keyframe being packed; one still in flight is asked for again next turn.
//  Copying first collects the keyframes in flight, which can drop the
//  oldest; a point dropped that way is forgotten, the points are laid out
//  again over what history holds now, and the next wanted picture is tried
//  in the same turn, so the first cell moves to the new oldest keyframe
//  without waiting a turn for every drop. The worker's unpacker is read
//  here only while nothing is in flight.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT HistoryThumbnails::Service (KeyframeStore & keyframes)
{
    constexpr int  kAttempts = 2;



    HRESULT       hr          = S_OK;
    uint64_t      position    = 0;
    size_t        index       = 0;
    KeyframeCopy  copy        = KeyframeCopy::Gone;
    bool          isPicked    = false;
    bool          isIdle      = false;
    bool          isPreview   = false;
    bool          isDue       = false;
    bool          isHeld      = false;
    bool          isSubmitted = false;
    int           attempt     = 0;
    int           strip       = kFirstStrip;



    LayOutCells (keyframes);

    isIdle = IsVisible() && !m_isInFlight.load (std::memory_order_acquire);
    BAIL_OUT_IF (!isIdle, S_OK);

    //  A flyout's pictures of branches go first: the pointer rests on them.
    hr = TrySubmitBranch (keyframes, isSubmitted);
    CHR (hr);
    BAIL_OUT_IF (isSubmitted, S_OK);

    m_pendingPick.reset();

    for (attempt = 0; attempt < kAttempts && copy != KeyframeCopy::Copied; attempt++)
    {
        isPicked = TryPickWanted (position, isPreview, strip);

        if (!isPicked)
        {
            break;
        }

        //  Only the thumbnails keep the pace; a full-size picture for the
        //  pointer goes now.
        isDue = isPreview || !m_hasSubmitted || IsRenderDue (GetNowMs(), m_lastSubmitMs, GetLastRenderMs());

        if (!isDue)
        {
            break;
        }

        hr = keyframes.CopyPacked (position, m_unpacker, m_job.packed, copy);
        CHR (hr);

        if (copy == KeyframeCopy::Pending)
        {
            m_pendingPick = position;
        }
        else if (copy == KeyframeCopy::Gone)
        {
            ForgetPoint (position);
            LayOutCells (keyframes);
        }
    }

    BAIL_OUT_IF (copy != KeyframeCopy::Copied, S_OK);

    //  The snapshot the picture is of, so a cell showing it gives its time.
    isHeld = HistoryCellGrid::TryFindAtOrBefore (keyframes, position, index);
    CBRA (isHeld);

    m_job.point.position = keyframes.GetArena().GetInfo (index).position;
    m_job.point.cycle    = keyframes.GetArena().GetInfo (index).cycle;
    m_job.point.wallTime = keyframes.GetArena().GetInfo (index).wallTime;

    m_job.position  = position;
    m_job.isPreview = isPreview;
    m_job.branchId  = 0;

    hr = Submit (strip);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::Submit
//
//  The job copied out goes to the worker, on the thumbnails' pool thread
//  unless a test set a queue. The thumbnail is drawn at the strip's cell size.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT HistoryThumbnails::Submit (int strip)
{
    HRESULT  hr = S_OK;



    if (m_queue == nullptr)
    {
        hr = m_ownQueue.Create (1, L"Casso history thumbnails");
        CHRA (hr);

        m_queue = &m_ownQueue;
    }

    {
        std::lock_guard<std::mutex>  held (m_lock);
        StripState                 * state = FindStrip (strip);

        m_job.thumbPx  = (state != nullptr) ? state->cellPx   : SIZE {};
        m_job.layoutId = (state != nullptr) ? state->layoutId : 0;
        m_job.strip    = strip;
        m_job.cutCount = m_cutCount;
    }

    m_isInFlight.store (true, std::memory_order_release);
    m_lastSubmitMs = GetNowMs();
    m_hasSubmitted = true;

    hr = m_queue->Submit (&RunJob, &m_job);

    if (FAILED (hr))
    {
        m_isInFlight.store (false, std::memory_order_release);
    }

    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::LayOutCells
//
//  Each strip's points over the keyframes in the store, published only
//  when they changed, and the clock times of the keyframes, for the time
//  under the pointer.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::LayOutCells (const KeyframeStore & keyframes)
{
    std::vector<std::pair<int, int>>  counts;



    m_playhead.GetWallTimes().Sync (keyframes);

    {
        std::lock_guard<std::mutex>  held (m_lock);

        for (const StripMap::value_type & entry : m_strips)
        {
            counts.emplace_back (entry.first, entry.second.count);
        }
    }

    std::erase_if (m_steps, [&counts] (const std::pair<const int, uint64_t> & step)
                            { return std::none_of (counts.begin(), counts.end(), [&step] (const std::pair<int, int> & each) { return each.first == step.first; }); });

    for (const std::pair<int, int> & each : counts)
    {
        std::vector<HistoryThumbnailCell>  cells;

        HistoryCellGrid::PlanCells (keyframes, each.second, m_steps[each.first], cells);

        std::lock_guard<std::mutex>  held (m_lock);
        StripState                 * state = FindStrip (each.first);

        if (state != nullptr &&
            (cells.size() != state->cells.size() || !std::equal (cells.begin(), cells.end(), state->cells.begin(),
                                                                 [] (const HistoryThumbnailCell & a, const HistoryThumbnailCell & b)
                                                                 { return a.position == b.position && a.isLive == b.isLive; })))
        {
            state->cells = std::move (cells);
            Bump();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::Clear
//
//  For a history begun again: every point and picture belongs to the old
//  one.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::Clear()
{
    WaitForWork();

    {
        std::lock_guard<std::mutex>  held (m_lock);

        for (StripMap::value_type & entry : m_strips)
        {
            entry.second.cells.clear();
            entry.second.shown.clear();
            entry.second.thumbs.Clear();

            entry.second.useStandIns = false;
        }

        m_marks.clear();
        m_branches.clear();
        m_branchPictures.clear();
        m_wantedBranches.clear();
        m_bases.Clear();
        m_previews.Clear();
        m_points.clear();
        m_wantedPreview.reset();
    }

    m_playhead.GetWallTimes().Clear();

    m_steps.clear();

    Bump();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::Attach
//
//  Machine thread, as the store's drops are.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::Attach (KeyframeStore * keyframes)
{
    if (m_keyframes != nullptr)
    {
        m_keyframes->SetDropListener (this, nullptr);
    }

    m_keyframes = keyframes;

    if (m_keyframes != nullptr)
    {
        m_keyframes->SetDropListener (this, [this] (KeyframeDrop drop) { OnKeyframeDrop (drop); });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::OnKeyframeDrop
//
//  After a keyframe is dropped from the new end, as when history is cut at
//  an edit in the past, a keyframe of another state can be taken at the same
//  position, so the pictures at that position are removed; a switch to
//  another branch removes those from its fork position on. A drop of the
//  oldest removes nothing: positions only grow, so no later keyframe takes
//  the same position. A drop of every keyframe removes the branches'
//  pictures too, since a history loaded next can have branches with the same
//  ids.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::OnKeyframeDrop (KeyframeDrop drop)
{
    if (drop == KeyframeDrop::All)
    {
        ForgetBranches();
        ForgetPictures (0);
    }
    else if (drop == KeyframeDrop::Newest && m_keyframes != nullptr && m_keyframes->GetArena().GetCount() > 0)
    {
        ForgetPictures (m_keyframes->GetArena().GetInfo (m_keyframes->GetArena().GetCount() - 1).position);
    }
    else if (drop == KeyframeDrop::PathChanged && m_keyframes != nullptr)
    {
        ForgetPictures (m_keyframes->GetArena().GetPathChangePosition());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::ForgetPictures
//
//  Every picture at or past `from` is removed, as is each cell's last
//  picture from there. The picture in flight is discarded when it lands.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::ForgetPictures (uint64_t from)
{
    {
        std::lock_guard<std::mutex>  held (m_lock);

        m_bases.EraseFrom (from);
        m_previews.EraseFrom (from);
        PrunePoints();

        for (StripMap::value_type & entry : m_strips)
        {
            entry.second.thumbs.EraseFrom (from);

            for (ShownPicture & shown : entry.second.shown)
            {
                if (shown.image != nullptr && shown.point.position >= from)
                {
                    shown = ShownPicture();
                }
            }
        }

        if (m_wantedPreview.has_value() && *m_wantedPreview >= from)
        {
            m_wantedPreview.reset();
        }

        m_cutCount++;
    }

    Bump();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::RunJob
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::RunJob (void * context)
{
    Job  * job = static_cast<Job *> (context);



    job->owner->Draw (*job);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::Draw
//
//  Worker thread. The keyframe is unpacked here, then drawn. A snapshot that
//  cannot be unpacked or drawn still files a picture, an empty one, so it is
//  not asked for again and again; the strip shows its cell empty. The
//  thumbnail is scaled from the base copy, as every later cell size will be;
//  one drawn for a cell size since replaced is dropped, and the base copy
//  kept. A full-size picture drawn only for a thumbnail is kept in room to
//  spare, never in place of one the pointer wanted. What the whole took
//  paces the next thumbnail. A branch's picture is discarded when history was
//  cut while it was drawn, and the branch is drawn again if a row needs it.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::Draw (Job & job)
{
    HRESULT                         hr    = S_OK;
    std::shared_ptr<DxuiIconImage>  full  = std::make_shared<DxuiIconImage>();
    double                          start = GetNowMs();



    hr = m_unpacker.Unpack (job.packed, job.state);

    if (SUCCEEDED (hr))
    {
        hr = m_renderer.Render (job.state, full->bgraPremul, full->width, full->height);
    }

    if (FAILED (hr))
    {
        full->width  = 0;
        full->height = 0;
        full->bgraPremul.clear();
    }

    if (job.branchId != 0)
    {
        std::lock_guard<std::mutex>  held (m_lock);

        if (job.cutCount == m_cutCount && HasBranch (job.branchId))
        {
            m_branchPictures[job.branchId] = full;
            m_wantedBranches.erase (job.branchId);
        }
    }
    else
    {
        PutPoint (job, full);
    }

    m_lastRenderMs.store (GetNowMs() - start, std::memory_order_relaxed);
    m_renderCount.fetch_add (1, std::memory_order_relaxed);
    m_isInFlight.store (false, std::memory_order_release);

    Bump();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::PutPoint
//
//  A point's picture into the caches: its base copy, its thumbnail at the
//  cell size it was drawn for, and the full picture, unless history was cut
//  at the new end while it was drawn.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::PutPoint (
    const Job    & job,
    const Image  & full)
{
    std::shared_ptr<DxuiIconImage>  thumb = std::make_shared<DxuiIconImage>();
    Image                           base  = MakeBase (full);



    ImageShrink::Shrink (*base, (base->width > 0) ? job.thumbPx.cx : 0, (base->height > 0) ? job.thumbPx.cy : 0, *thumb);

    {
        std::lock_guard<std::mutex>  held (m_lock);
        StripState                 * strip = FindStrip (job.strip);

        if (job.cutCount != m_cutCount)
        {
            return;
        }

        if (strip != nullptr && job.layoutId == strip->layoutId)
        {
            strip->thumbs.Put (job.position, thumb);
        }

        m_bases.Put (job.position, base);
        m_points[job.position] = job.point;
        PrunePoints();

        if (job.isPreview)
        {
            m_previews.Put (job.position, full);
        }
        else
        {
            m_previews.PutSpare (job.position, full);
        }

        if (m_wantedPreview == job.position)
        {
            m_wantedPreview.reset();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::TryPickWanted
//
//  The full-size pictures around any visible strip's pointer first
//  (outIsPreview), then for each visible strip in turn, in outStrip: the
//  live end if it has never had a picture, then the first cell, which moves
//  to the new oldest keyframe each time the oldest are dropped and must show
//  where history begins, then the points newest first, where history
//  scrolling brings new ones in, and then the live end's latest. The live
//  end moves on with every keyframe and keeps its last picture meanwhile, so
//  redrawing it first every time would leave the points waiting for as long
//  as the machine runs.
//
////////////////////////////////////////////////////////////////////////////////

bool HistoryThumbnails::TryPickWanted (
    uint64_t  & outPosition,
    bool      & outIsPreview,
    int       & outStrip)
{
    std::lock_guard<std::mutex>  held (m_lock);



    outPosition  = 0;
    outIsPreview = false;
    outStrip     = kFirstStrip;

    for (const StripMap::value_type & entry : m_strips)
    {
        if (entry.second.isVisible && TryPickFull (entry.second, outPosition))
        {
            outIsPreview = true;
            outStrip     = entry.first;
            return true;
        }
    }

    for (const StripMap::value_type & entry : m_strips)
    {
        if (entry.second.isVisible && TryPickThumb (entry.second, outPosition))
        {
            outStrip = entry.first;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::TryPickThumb
//
//  Under the lock: the next picture missing from the strip's cells, in the
//  order in the comment on TryPickWanted.
//
////////////////////////////////////////////////////////////////////////////////

bool HistoryThumbnails::TryPickThumb (
    const StripState  & strip,
    uint64_t          & outPosition) const
{
    bool      hasCellSize = strip.cellPx.cx > 0 && strip.cellPx.cy > 0;
    uint64_t  live        = 0;
    bool      isLiveShown = false;
    bool      hasLivePast = false;
    size_t    i           = 0;



    if (!hasCellSize || strip.cells.empty())
    {
        return false;
    }

    live        = strip.cells.back().position;
    isLiveShown = HasPicture (strip, live);
    hasLivePast = strip.shown.size() == strip.cells.size() && strip.shown.back().image != nullptr;

    if (!isLiveShown && !hasLivePast && m_pendingPick != live)
    {
        outPosition = live;
        return true;
    }

    if (IsWanted (strip, strip.cells.front().position))
    {
        outPosition = strip.cells.front().position;
        return true;
    }

    for (i = strip.cells.size() - 1; i-- > 0; )
    {
        if (IsWanted (strip, strip.cells[i].position))
        {
            outPosition = strip.cells[i].position;
            return true;
        }
    }

    if (!isLiveShown && m_pendingPick != live)
    {
        outPosition = live;
        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::TryPickFull
//
//  Under the lock: the next full-size picture the pointer wants. The one
//  asked for first, then the cell under the pointer and the cells nearest
//  it out to kPrefetchReach either side, so a move to a neighbor finds its
//  picture ready.
//
////////////////////////////////////////////////////////////////////////////////

bool HistoryThumbnails::TryPickFull (
    const StripState  & strip,
    uint64_t          & outPosition) const
{
    int  count    = (int) strip.cells.size();
    int  hovered  = strip.hoveredCell;
    int  distance = 0;



    if (m_wantedPreview.has_value() && !m_previews.Contains (*m_wantedPreview) && m_pendingPick != m_wantedPreview)
    {
        outPosition = *m_wantedPreview;
        return true;
    }

    if (hovered < 0 || hovered >= count)
    {
        return false;
    }

    for (distance = 0; distance <= (int) kPrefetchReach; distance++)
    {
        for (int index : { hovered + distance, hovered - distance })
        {
            if (index < 0 || index >= count || m_previews.Contains (strip.cells[(size_t) index].position) || m_pendingPick == strip.cells[(size_t) index].position)
            {
                continue;
            }

            outPosition = strip.cells[(size_t) index].position;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::ForgetPoint
//
//  The keyframe at position is gone from history. A preview asked for there
//  is dropped, or it would be picked again every turn; the cells are laid
//  out again over what history still holds on the next turn.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::ForgetPoint (uint64_t position)
{
    std::lock_guard<std::mutex>  held (m_lock);



    if (m_wantedPreview == position)
    {
        m_wantedPreview.reset();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::IsRenderDue
//
//  The pace follows the cost: a picture that took lastWorkMs is followed no
//  sooner than kWorkShare times that after it went, so the worker draws at
//  most one part in kWorkShare of the time. A fast computer is held only by
//  the one picture a turn Service hands over; a slow one, or a Debug build,
//  draws as fast as that share allows rather than at a rate chosen for
//  either.
//
////////////////////////////////////////////////////////////////////////////////

bool HistoryThumbnails::IsRenderDue (
    double  nowMs,
    double  lastSubmitMs,
    double  lastWorkMs)
{
    return nowMs - lastSubmitMs >= lastWorkMs * kWorkShare;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::GetNowMs
//
//  Milliseconds, finer than a tick: a picture takes well under one.
//
////////////////////////////////////////////////////////////////////////////////

double HistoryThumbnails::GetNowMs() const
{
    constexpr double  kMsPerSecond = 1000.0;



    LARGE_INTEGER  now  = {};
    LARGE_INTEGER  freq = {};



    if (m_clock)
    {
        return m_clock();
    }

    QueryPerformanceFrequency (&freq);
    QueryPerformanceCounter   (&now);

    return (double) now.QuadPart * kMsPerSecond / (double) freq.QuadPart;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::HasPicture
//
//  Under the lock. A point with a base copy needs no drawing: any cell size
//  is scaled from it.
//
////////////////////////////////////////////////////////////////////////////////

bool HistoryThumbnails::HasPicture (
    const StripState  & strip,
    uint64_t            position) const
{
    return strip.thumbs.Contains (position) || m_bases.Contains (position);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::IsWanted
//
//  Under the lock: a point with no picture yet, unless its keyframe is still
//  being packed this turn, when the next one wanted goes instead.
//
////////////////////////////////////////////////////////////////////////////////

bool HistoryThumbnails::IsWanted (
    const StripState  & strip,
    uint64_t            position) const
{
    return !HasPicture (strip, position) && m_pendingPick != position;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::ScaleBase
//
//  Under the lock: the base copy of the point at a cell size, or null when
//  the point has none.
//
////////////////////////////////////////////////////////////////////////////////

HistoryThumbnails::Image HistoryThumbnails::ScaleBase (
    uint64_t  position,
    SIZE      cellPx)
{
    Image                           base  = m_bases.Find (position);
    std::shared_ptr<DxuiIconImage>  thumb;
    bool                            isSet = base != nullptr && base->width > 0 && base->height > 0;



    if (base == nullptr)
    {
        return nullptr;
    }

    thumb = std::make_shared<DxuiIconImage>();

    ImageShrink::Shrink (*base, isSet ? (int) cellPx.cx : 0, isSet ? (int) cellPx.cy : 0, *thumb);

    return thumb;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::PrunePoints
//
//  Under the lock: the snapshots of base copies no longer held are
//  forgotten, as nothing can stand in with their pictures any more.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::PrunePoints()
{
    std::erase_if (m_points, [this] (const PointMap::value_type & entry) { return !m_bases.Contains (entry.first); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::MakeBase
//
//  A whole factor keeps the box filter's boxes the same size everywhere.
//
////////////////////////////////////////////////////////////////////////////////

HistoryThumbnails::Image HistoryThumbnails::MakeBase (const Image & full)
{
    std::shared_ptr<DxuiIconImage>  base;
    int                             factor = 0;



    if (full->width <= kBaseMaxWidth)
    {
        return full;
    }

    factor = (full->width + kBaseMaxWidth - 1) / kBaseMaxWidth;
    base   = std::make_shared<DxuiIconImage>();

    ImageShrink::Shrink (*full, full->width / factor, (std::max) (1, full->height / factor), *base);

    return base;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::TryGetPlayhead
//
//  Behind live, the line is at the playhead's cycle among the points,
//  labeled by the labeler. Live, the strip has no line, and the live end is
//  marked.
//
////////////////////////////////////////////////////////////////////////////////

bool HistoryThumbnails::TryGetPlayhead (
    int             strip,
    float         & outOffset,
    std::wstring  & outTop,
    std::wstring  & outBottom)
{
    uint64_t  cycle = 0;
    uint64_t  wall  = 0;



    m_playhead.GetLineTime (GetNowMs(), cycle, wall);

    if (!m_playhead.IsBehindLive())
    {
        return false;
    }

    {
        std::lock_guard<std::mutex>  held (m_lock);
        StripState                 * state = FindStrip (strip);

        outOffset = (state != nullptr) ? HistoryCellGrid::GetPlayheadOffset (state->cells, cycle, m_playhead.GetEndCycle()) : -1.0f;
    }

    if (outOffset < 0.0f)
    {
        return false;
    }

    (void) m_playhead.Label (cycle, wall, outTop, outBottom);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::OnPlayheadDragged
//
//  The line is held where it was dragged, from this move on, until a seek
//  there lands.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::OnPlayheadDragged (
    int    strip,
    float  offset,
    bool   isFinal)
{
    uint64_t  cycle  = 0;
    bool      isOpen = false;



    {
        std::lock_guard<std::mutex>  held (m_lock);
        StripState                 * state = FindStrip (strip);

        isOpen = state != nullptr;
        cycle  = isOpen ? HistoryCellGrid::GetCycleAtOffset (state->cells, offset, m_playhead.GetEndCycle()) : 0;
    }

    if (!isOpen)
    {
        return;
    }

    m_playhead.DropLine (cycle, isFinal, GetNowMs());
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::GetMarkedCell
//
////////////////////////////////////////////////////////////////////////////////

int HistoryThumbnails::GetMarkedCell (int strip)
{
    std::lock_guard<std::mutex>  held (m_lock);
    StripState                 * state = FindStrip (strip);



    return (state != nullptr) ? HistoryCellGrid::FindPlayheadCell (state->cells, m_playhead.GetPosition(), m_playhead.IsBehindLive()) : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::GetModeText
//
////////////////////////////////////////////////////////////////////////////////

PCWSTR HistoryThumbnails::GetModeText (bool isBehindLive)
{
    return isBehindLive ? L"Replay" : L"Live";
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::SetHoveredCell
//
//  The cells around the one under the pointer are drawn at full size next,
//  so a move to one of them shows it sharp at once.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::SetHoveredCell (
    int  strip,
    int  index)
{
    std::lock_guard<std::mutex>  held (m_lock);
    StripState                 * state = FindStrip (strip);



    if (state != nullptr)
    {
        state->hoveredCell = index;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::TryGetCellLabels
//
//  The labeler's lines for the time the snapshot the cell shows was taken,
//  as the playhead line's are for where the machine stands. That is the
//  cell's own keyframe once it is drawn; until then, the snapshot of the
//  picture the cell still shows, so the time matches the picture.
//
////////////////////////////////////////////////////////////////////////////////

bool HistoryThumbnails::TryGetCellLabels (
    int             strip,
    int             index,
    std::wstring  & outTop,
    std::wstring  & outBottom)
{
    HistoryThumbnailCell  cell;
    ShownPicture          shown;
    bool                  isCell = false;



    {
        std::lock_guard<std::mutex>  held (m_lock);
        StripState                 * state = FindStrip (strip);

        isCell = state != nullptr && index >= 0 && (size_t) index < state->cells.size();

        if (isCell)
        {
            shown = ResolveShown (*state, (size_t) index);
            cell  = (shown.image != nullptr) ? shown.point : state->cells[(size_t) index];
        }
    }

    outTop.clear();
    outBottom.clear();

    return isCell && m_playhead.Label (cell.cycle, cell.wallTime, outTop, outBottom);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::TryGetLabelsAt
//
//  The labeler's lines for the point under the pointer: its own cycle, on
//  the scale the cells and the playhead line use, and the host's clock at
//  that cycle, so they read as the playhead's will once the machine stands
//  there. The picture under the pointer is still the cell's snapshot; only
//  the time is the pointer's.
//
////////////////////////////////////////////////////////////////////////////////

bool HistoryThumbnails::TryGetLabelsAt (
    int             strip,
    int             index,
    float           offset,
    std::wstring  & outTop,
    std::wstring  & outBottom)
{
    HistoryThumbnailCell  point;
    bool                  isPoint = false;



    UNREFERENCED_PARAMETER (index);

    isPoint = TryGetPointAt (strip, offset, point);

    outTop.clear();
    outBottom.clear();

    return isPoint && m_playhead.LabelAt (point.cycle, outTop, outBottom);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::OnStripClicked
//
//  A seek to the cycle under the pointer; the trailing end, where history
//  ends, is the live end.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::OnStripClicked (
    int    strip,
    int    index,
    float  offset)
{
    HistoryThumbnailCell  point;
    bool                  isPoint = false;



    UNREFERENCED_PARAMETER (index);

    isPoint = TryGetPointAt (strip, offset, point);

    if (isPoint && m_onSeek)
    {
        m_onSeek (point);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::TryGetPointAt
//
//  The cycle at an offset along the strip, and whether it is where history
//  ends. False with no cells.
//
////////////////////////////////////////////////////////////////////////////////

bool HistoryThumbnails::TryGetPointAt (
    int                     strip,
    float                   offset,
    HistoryThumbnailCell  & outPoint)
{
    std::lock_guard<std::mutex>  held (m_lock);
    StripState                 * state = FindStrip (strip);
    uint64_t                     end   = m_playhead.GetEndCycle();



    outPoint = HistoryThumbnailCell();

    if (state == nullptr || state->cells.empty())
    {
        return false;
    }

    outPoint.cycle  = HistoryCellGrid::GetCycleAtOffset (state->cells, offset, end);
    outPoint.isLive = outPoint.cycle >= std::max (end, state->cells.back().cycle);

    return true;
}
