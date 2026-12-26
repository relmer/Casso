#include "Pch.h"

#include "Core/DxuiPanel.h"
#include "Core/DxuiThread.h"
#include "Core/DxuiTip.h"
#include "Render/IDxuiTextRenderer.h"
#include "Render/IDxuiPainter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPanel
//
////////////////////////////////////////////////////////////////////////////////

DxuiPanel::DxuiPanel()
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ~DxuiPanel
//
////////////////////////////////////////////////////////////////////////////////

DxuiPanel::~DxuiPanel()
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppendChild
//
//  Internal helper used by Add<T>(). Sets the child's parent pointer
//  to this panel, then moves it into the children vector.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPanel::AppendChild (std::unique_ptr<IDxuiControl> child)
{
    DXUI_ASSERT_UI_THREAD();

    if (child)
    {
        ChildSlot  slot;

        child->SetParent (this);
        slot.raw   = child.get();
        slot.owned = std::move (child);
        m_children.push_back (std::move (slot));
        MarkDirty();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Adopt
//
//  Registers a non-owned child. The panel includes it in paint /
//  input / focus / tick / theme / DPI walks but does NOT destroy it
//  when the panel is destroyed. Caller retains lifetime ownership.
//  Re-adopting the same pointer is a no-op; adopting a pointer
//  already owned by this panel asserts.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPanel::Adopt (IDxuiControl & nonOwnedChild)
{
    ChildSlot  slot;



    DXUI_ASSERT_UI_THREAD();

    for (const auto & existing : m_children)
    {
        if (existing.raw == &nonOwnedChild)
        {
            _ASSERTE (existing.owned == nullptr && "Adopt called on a control already owned via Add<T>().");
            return;
        }
    }

    nonOwnedChild.SetParent (this);
    slot.raw = &nonOwnedChild;
    m_children.push_back (std::move (slot));
    MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RemoveAdopted
//
//  Drops a previously adopted child by pointer match. Fails for
//  children not present or for owned children (use Remove for
//  those). The pointer's lifetime is unaffected; only the panel's
//  participation reference is removed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiPanel::RemoveAdopted (IDxuiControl & child)
{
    HRESULT  hr      = S_OK;
    auto     found   = m_children.end();
    auto     it      = m_children.begin();
    bool     located = false;



    DXUI_ASSERT_UI_THREAD();

    // Locate first, erase after: erase() invalidates the iterator, so it must
    // not happen while the loop still owns one.
    //
    // `owned == nullptr` is what makes a slot adopted rather than owned, so an
    // owned match is passed over and reported as not found.
    for ( ; found == m_children.end() && it != m_children.end(); ++it)
    {
        if (it->raw == &child && it->owned == nullptr)
        {
            found = it;
        }
    }

    located = found != m_children.end();
    CBR (located);

    found->raw->SetParent (nullptr);
    m_children.erase (found);
    MarkDirty();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClearAdopted
//
//  Drops every adopted entry. Owned children added via Add<T> are
//  left untouched.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPanel::ClearAdopted()
{
    DXUI_ASSERT_UI_THREAD();

    for (auto it = m_children.begin(); it != m_children.end(); )
    {
        if (it->owned == nullptr)
        {
            it->raw->SetParent (nullptr);
            it = m_children.erase (it);
        }
        else
        {
            ++it;
        }
    }

    MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Remove
//
//  Drops the matching child. Fails for null inputs or for controls
//  that aren't owned by this panel.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiPanel::Remove (IDxuiControl * child)
{
    HRESULT  hr      = S_OK;
    auto     found   = m_children.end();
    auto     it      = m_children.begin();
    bool     located = false;



    DXUI_ASSERT_UI_THREAD();

    CBREx (child != nullptr, E_INVALIDARG);

    // Mirror of RemoveAdopted, with the ownership test inverted: this one
    // takes only OWNED children.
    for ( ; found == m_children.end() && it != m_children.end(); ++it)
    {
        if (it->raw == child && it->owned != nullptr)
        {
            found = it;
        }
    }

    located = found != m_children.end();
    CBR (located);

    found->owned->SetParent (nullptr);
    m_children.erase (found);
    MarkDirty();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DetachChild
//
//  Takes an owned child out of this panel and hands its ownership back,
//  unparented, so it can be attached to another panel, in this window or
//  another, without being rebuilt (R-023). Controls hold no device resources,
//  so nothing about the old window travels with it; the new panel lays it
//  out at its own DPI on its next layout. Null for a child this panel does
//  not own.
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<IDxuiControl> DxuiPanel::DetachChild (IDxuiControl * child)
{
    std::unique_ptr<IDxuiControl>  detached;



    DXUI_ASSERT_UI_THREAD();

    for (auto it = m_children.begin(); it != m_children.end(); ++it)
    {
        if (it->raw == child && it->owned != nullptr)
        {
            detached = std::move (it->owned);
            m_children.erase (it);
            detached->SetParent (nullptr);

            if (m_raised == child)
            {
                m_raised = nullptr;
            }

            MarkDirty();
            break;
        }
    }

    return detached;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AttachChild
//
//  Takes ownership of a control, detached from another panel or new, and
//  returns the observer pointer.
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * DxuiPanel::AttachChild (std::unique_ptr<IDxuiControl> child)
{
    IDxuiControl  * raw = child.get();



    AppendChild (std::move (child));
    return raw;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Clear
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPanel::Clear()
{
    DXUI_ASSERT_UI_THREAD();

    for (auto & slot : m_children)
    {
        slot.raw->SetParent (nullptr);
    }

    m_children.clear();
    MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetLayout
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPanel::SetLayout (std::unique_ptr<IDxuiLayout> layout)
{
    DXUI_ASSERT_UI_THREAD();

    m_layout = std::move (layout);
    MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PropagateDpi
//
//  Recursively notifies every child panel that the effective DPI has
//  changed. Non-panel children inherit DPI implicitly via their
//  parent's next Layout() call; panels in turn re-propagate.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPanel::PropagateDpi (const DxuiDpiScaler & scaler)
{
    DXUI_ASSERT_UI_THREAD();

    m_lastScaler = scaler;
    m_haveLast   = (m_lastBoundsDip.right > m_lastBoundsDip.left);

    for (auto & slot : m_children)
    {
        DxuiPanel *  childPanel = dynamic_cast<DxuiPanel *> (slot.raw);

        if (childPanel != nullptr)
        {
            childPanel->PropagateDpi (scaler.Zoomed (m_zoom));
        }
    }

    MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PropagateTheme
//
//  Recursively invokes OnThemeChanged() on every child.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPanel::PropagateTheme()
{
    DXUI_ASSERT_UI_THREAD();

    OnThemeChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Layout
//
//  Stores the requested bounds and scaler then asks the layout policy
//  to arrange each child. A panel with no layout policy leaves child
//  bounds untouched (e.g., absolute positioning).
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPanel::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    std::vector<IDxuiControl *>  visibleRaw;
    DxuiDpiScaler                zoomed     = scaler.Zoomed (m_zoom);



    DXUI_ASSERT_UI_THREAD();

    SetBounds (boundsDip);
    m_lastBoundsDip = boundsDip;
    m_lastScaler    = scaler;
    m_haveLast      = true;
    m_dirty         = false;

    if (m_layout)
    {
        visibleRaw.reserve (m_children.size());
        for (auto & slot : m_children)
        {
            if (slot.raw->IsVisible())
            {
                visibleRaw.push_back (slot.raw);
            }
        }

        m_layout->Arrange (boundsDip,
                           zoomed,
                           std::span<IDxuiControl * const> (visibleRaw.data(), visibleRaw.size()));
    }

    //
    //  Propagate the layout pass to every visible child (not just child
    //  panels). A layout's Arrange positions children via SetBounds, which
    //  does NOT update a leaf widget's DPI scaler -- so DxuiLabel /
    //  DxuiButton fonts would render at the base 96-DPI size. Calling
    //  Layout on every child threads the real scaler down so leaf widgets
    //  scale their text; child panels recurse as before. Layout is cheap
    //  and idempotent (bounds were just set; this re-applies them plus the
    //  scaler), and IDxuiControl::Layout is implemented by every control.
    //  The children of a zoomed panel are laid out with the zoomed scaler.
    //
    for (auto & slot : m_children)
    {
        if (slot.raw->IsVisible())
        {
            slot.raw->Layout (slot.raw->GetBounds(), zoomed);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Paint
//
//  Two passes over the visible children, in insertion order. The first
//  paints each one, inside its clip, back to front, so later siblings paint
//  on top. The second runs each one's PaintAfterSiblings, with no child clip,
//  so a control's chrome lies over every neighbor whatever the child order.
//  A clip pushed per child for the second pass would double the clip work of
//  a window with many children, and the pass exists to draw past them.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPanel::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    DXUI_ASSERT_UI_THREAD();

    for (auto & slot : m_children)
    {
        if (slot.raw->IsVisible() && slot.raw != m_raised && std::find (m_topLayer.begin(), m_topLayer.end(), slot.raw) == m_topLayer.end())
        {
            PaintChild (slot.raw, painter, text, theme);

#if defined (DXUI_DEBUG_BOUNDS)
            //
            //  Layout-debugging aid: outline every child's bounds so a
            //  screenshot reveals exact geometry (zero-size widgets,
            //  overflow, overlap). Compile with /D DXUI_DEBUG_BOUNDS.
            //
            {
                RECT  b = slot.raw->GetBounds();

                painter.OutlineRect ((float) b.left,
                                     (float) b.top,
                                     (float) (b.right  - b.left),
                                     (float) (b.bottom - b.top),
                                     2.0f,
                                     0xFFFF00FF);
            }
#endif
        }
    }

    for (auto & slot : m_children)
    {
        if (slot.raw->IsVisible() && slot.raw != m_raised && std::find (m_topLayer.begin(), m_topLayer.end(), slot.raw) == m_topLayer.end())
        {
            slot.raw->PaintAfterSiblings (painter, text, theme);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintTopLayer
//
//  The children Paint passed over, in the order they were given, then the
//  PaintAfterSiblings of each, as Paint runs it; then the raised child and
//  its own. One removed since it was given is no longer a child and is
//  skipped, never touched.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPanel::PaintTopLayer (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    DXUI_ASSERT_UI_THREAD();

    for (IDxuiControl * child : m_topLayer)
    {
        bool  isChild = std::any_of (m_children.begin(), m_children.end(), [child] (const ChildSlot & slot) { return slot.raw == child; });

        if (isChild && child->IsVisible())
        {
            PaintChild (child, painter, text, theme);
        }
    }

    for (IDxuiControl * child : m_topLayer)
    {
        bool  isChild = std::any_of (m_children.begin(), m_children.end(), [child] (const ChildSlot & slot) { return slot.raw == child; });

        if (isChild && child->IsVisible())
        {
            child->PaintAfterSiblings (painter, text, theme);
        }
    }

    if (m_raised != nullptr && m_raised->IsVisible())
    {
        PaintChild (m_raised, painter, text, theme);
        m_raised->PaintAfterSiblings (painter, text, theme);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintChild
//
//  One child, inside its clip when it has one.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPanel::PaintChild (IDxuiControl * child, IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    HRESULT  hr      = S_OK;
    RECT     clip    = {};
    bool     clipped = TryGetChildClip (child, clip);
    float    width   = 0.0f;
    float    height  = 0.0f;



    if (!clipped)
    {
        child->Paint (painter, text, theme);
        return;
    }

    width  = (float) (std::max) (0L, clip.right  - clip.left);
    height = (float) (std::max) (0L, clip.bottom - clip.top);

    painter.PushClip ((float) clip.left, (float) clip.top, width, height);
    hr = text.PushClipRect ((float) clip.left, (float) clip.top, width, height);
    IGNORE_RETURN_VALUE (hr, S_OK);

    child->Paint (painter, text, theme);

    hr = text.PopClipRect();
    IGNORE_RETURN_VALUE (hr, S_OK);
    painter.PopClip();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryGetChildClip
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPanel::TryGetChildClip (const IDxuiControl * child, RECT & clip) const
{
    auto  found = m_childClips.find (child);



    if (found == m_childClips.end())
    {
        return false;
    }

    clip = found->second;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnMouse
//
//  Dispatch front-to-back (last-added child first). First child that
//  returns true consumes the event; subsequent children are skipped.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPanel::OnMouse (const DxuiMouseEvent & ev)
{
    auto  it       = m_children.rbegin();
    bool  consumed = false;



    DXUI_ASSERT_UI_THREAD();

    // Reverse order is front-to-back: the last-added child paints on top, so
    // it gets first refusal. The consumed test in the condition is what makes
    // "first taker wins" true.
    for ( ; !consumed && it != m_children.rend(); ++it)
    {
        IDxuiControl *  child = it->raw;

        if (child->IsVisible() && child->IsEnabled())
        {
            consumed = child->OnMouse (ev);
        }
    }

    return consumed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindChildAt
//
//  The front child under a point, in the order the panel paints them,
//  backward: the raised child, the top layer from its last, then the rest
//  from the last added. A child under the point is found whether or not it
//  has a tip, so it covers the children behind it. A child that takes local
//  points has the point moved to its top-left in `childPx`.
//
////////////////////////////////////////////////////////////////////////////////

const IDxuiControl * DxuiPanel::FindChildAt (POINT pointPx, POINT & childPx) const
{
    std::vector<const IDxuiControl *>  order;



    DXUI_ASSERT_UI_THREAD();

    order.reserve (m_children.size() + 1);

    if (m_raised != nullptr)
    {
        order.push_back (m_raised);
    }

    for (auto it = m_topLayer.rbegin(); it != m_topLayer.rend(); ++it)
    {
        order.push_back (*it);
    }

    for (auto it = m_children.rbegin(); it != m_children.rend(); ++it)
    {
        if (it->raw != m_raised && std::find (m_topLayer.begin(), m_topLayer.end(), it->raw) == m_topLayer.end())
        {
            order.push_back (it->raw);
        }
    }

    for (const IDxuiControl * child : order)
    {
        RECT  bounds = {};

        if (child == nullptr || !child->IsVisible())
        {
            continue;
        }

        bounds  = child->GetBounds();
        childPx = child->UsesLocalPoints() ? POINT { pointPx.x - bounds.left, pointPx.y - bounds.top } : pointPx;

        //  The point first: which window a child is in costs more to find.
        if (child->IsHitAt (childPx) && IsChildHitTestable (*child))
        {
            return child;
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsHitAt
//
//  Under a child, or anywhere in its bounds while the panel has tip text or a
//  tip function. The panel doesn't paint a background, so elsewhere the
//  control behind it is visible and is under the pointer.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPanel::IsHitAt (POINT pointPx) const
{
    POINT  childPx = {};



    if (!IsVisible())
    {
        return false;
    }

    return FindChildAt (pointPx, childPx) != nullptr || (HasTip() && PtInRect (&m_boundsDip, pointPx) != FALSE);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryGetTip
//
//  The tip of the front child under the point, and only that child's: a
//  child behind it is covered, whatever tip it has. With no tip there, the
//  panel's tip text or function. A child that takes local points has its
//  anchor moved back into the panel's pixels.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPanel::TryGetTip (POINT pointPx, DxuiTip & tip) const
{
    POINT                  childPx = {};
    const IDxuiControl   * child   = FindChildAt (pointPx, childPx);
    RECT                   bounds  = (child != nullptr) ? child->GetBounds() : RECT {};



    if (child != nullptr && child->TryGetTip (childPx, tip))
    {
        if (child->UsesLocalPoints())
        {
            OffsetRect (&tip.anchor, bounds.left, bounds.top);
        }

        return true;
    }

    return IDxuiControl::TryGetTip (pointPx, tip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCursorForPoint
//
//  Fans the cursor query front-to-back (last-added child first), mirroring
//  OnMouse. The first child that advertises a cursor wins; children that
//  have no preference return nullptr and the walk continues.
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR DxuiPanel::GetCursorForPoint (POINT clientPx) const
{
    LPCWSTR  cursor = nullptr;



    DXUI_ASSERT_UI_THREAD();

    for (auto it = m_children.rbegin(); it != m_children.rend(); ++it)
    {
        const IDxuiControl *  child = it->raw;

        if (child->IsVisible())
        {
            cursor = child->GetCursorForPoint (clientPx);

            if (cursor != nullptr)
            {
                break;
            }
        }
    }

    return cursor;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnKey
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPanel::OnKey (const DxuiKeyEvent & ev)
{
    auto  it       = m_children.rbegin();
    bool  consumed = false;



    DXUI_ASSERT_UI_THREAD();

    // Same front-to-back fanout as OnMouse.
    for ( ; !consumed && it != m_children.rend(); ++it)
    {
        IDxuiControl *  child = it->raw;

        if (child->IsVisible() && child->IsEnabled())
        {
            consumed = child->OnKey (ev);
        }
    }

    return consumed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnThemeChanged
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPanel::OnThemeChanged()
{
    DXUI_ASSERT_UI_THREAD();

    for (auto & slot : m_children)
    {
        slot.raw->OnThemeChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Tick
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPanel::Tick (int64_t nowMs)
{
    DXUI_ASSERT_UI_THREAD();

    for (auto & slot : m_children)
    {
        slot.raw->Tick (nowMs);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnVisibilityChanged
//
//  When this panel's own visibility changes, propagate dirty up to the
//  parent so the parent relayouts on next pump.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPanel::OnVisibilityChanged()
{
    DxuiPanel *  parentPanel = dynamic_cast<DxuiPanel *> (GetParent());



    MarkDirty();
    if (parentPanel != nullptr)
    {
        parentPanel->MarkDirty();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnChildVisibilityChanged
//
//  Called by IDxuiControl::SetVisible when a child toggles visibility.
//  Marks the panel dirty so the next pump relayouts.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPanel::OnChildVisibilityChanged (IDxuiControl * /*child*/)
{
    MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MarkDirty
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPanel::MarkDirty()
{
    m_dirty = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetZoom
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPanel::SetZoom (float zoom)
{
    zoom = (zoom > 0.0f) ? zoom : 1.0f;

    if (zoom != m_zoom)
    {
        m_zoom = zoom;
        MarkDirty();
    }
}
