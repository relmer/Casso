#pragma once

#include "Pch.h"
#include "Core/IDxuiControl.h"
#include "Core/IDxuiLayout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPanel
//
//  Container control. Owns its children (std::unique_ptr<IDxuiControl>)
//  and an optional layout policy. The layout policy is invoked by
//  Layout() to assign bounds to each visible child; Paint(), OnMouse(),
//  OnKey(), Tick(), and OnThemeChanged() are auto-fanned-out across
//  children.
//
//  Visibility uses Collapsed-only semantics (FR-011): SetVisible(false)
//  on a child triggers a relayout on the next pump so siblings reclaim
//  the freed space.
//
//  All public methods are called on the UI thread (FR-083); each entry
//  point asserts this in debug builds.
//
////////////////////////////////////////////////////////////////////////////////



class DxuiPanel : public IDxuiControl
{
public:
    DxuiPanel  ();
    ~DxuiPanel() override;

    template <class T, class... Args>
    T &  Add  (Args &&... args)
    {
        std::unique_ptr<T>  child = std::make_unique<T> (std::forward<Args> (args)...);
        T *                 raw   = child.get();
        AppendChild (std::move (child));
        return *raw;
    }

    //
    //  CreateChild — MFC/CreateWindow-style factory. Constructs a child
    //  of type T (forwarding any common-property constructor arguments,
    //  e.g. a label / text), parents it into this panel's child list
    //  (owning), and returns a raw observer pointer. The `<T>` is the
    //  type-safe analog of CreateWindow's class argument. Callers keep
    //  the returned pointer only for controls they touch later; pure-
    //  display children (static labels) can ignore the return value.
    //  Geometry is NOT passed here -- child bounds come from the layout
    //  pass (Layout() / an IDxuiLayout), which reflows on resize / DPI.
    //
    template <class T, class... Args>
    T *  CreateChild  (Args &&... args)
    {
        std::unique_ptr<T>  child = std::make_unique<T> (std::forward<Args> (args)...);
        T *                 raw   = child.get();
        AppendChild (std::move (child));
        return raw;
    }

    //
    //  Adopt — non-owning child registration. The panel includes the
    //  adopted control in the unified child list so it participates in
    //  paint, input, focus, theme, tick, and DPI walks alongside Add'd
    //  children. Adopted entries are interleaved in insertion order
    //  with owned entries so the paint front-to-back and input
    //  back-to-front guarantees are preserved.
    //
    //  Lifetime contract: the caller retains ownership and MUST keep
    //  the adopted child alive at least as long as the panel keeps a
    //  reference to it. Failure causes use-after-free during paint or
    //  input dispatch. Use RemoveAdopted / ClearAdopted before the
    //  child is destroyed, or destroy the panel first.
    //
    //  Re-adopting the same pointer is a no-op (returns without
    //  reparenting). Adopting a control already owned by this panel
    //  via Add<T>() is a programming error and asserts.
    //
    void     Adopt         (IDxuiControl & nonOwnedChild);
    HRESULT  RemoveAdopted (IDxuiControl & child);
    void     ClearAdopted  ();

    HRESULT  Remove        (IDxuiControl * child);

    //  Moves an owned child out with its ownership, and in again, so a control
    //  can pass between panels or windows intact (R-023). DetachChild returns
    //  null for a child this panel does not own.
    std::unique_ptr<IDxuiControl>    DetachChild (IDxuiControl * child);
    IDxuiControl                   * AttachChild (std::unique_ptr<IDxuiControl> child);
    void                             Clear       ();
    void                             SetLayout   (std::unique_ptr<IDxuiLayout> layout);

    void  PropagateDpi   (const DxuiDpiScaler & scaler);
    void  PropagateTheme ();

    //  The zoom for the panel's contents, 1 by default: the children are laid
    //  out with the panel's scaler zoomed by it. A change relays them out on
    //  the next layout pass.
    void   SetZoom        (float zoom);
    float  GetZoom        () const { return m_zoom; }

    bool  IsDirty        () const { return m_dirty; }
    void  ClearDirty     ()       { m_dirty = false; }

    void              Layout       (const RECT          & boundsDip,
                                    const DxuiDpiScaler & scaler) override;
    void              Paint        (IDxuiPainter        & painter,
                                    IDxuiTextRenderer   & text,
                                    const IDxuiTheme    & theme) override;
    bool     OnMouse           (const DxuiMouseEvent & ev) override;
    LPCWSTR  GetCursorForPoint (POINT clientPx) const     override;
    bool     IsHitAt           (POINT pointPx) const override;
    bool     TryGetTip         (POINT pointPx, DxuiTip & tip) const override;
    bool     OnKey             (const DxuiKeyEvent   & ev) override;
    void     OnThemeChanged    ()                       override;
    void     Tick              (int64_t nowMs)            override;

    void              OnChildVisibilityChanged (IDxuiControl * child);

    //  Children painted above the rest, as a pane that slides out over the
    //  others: Paint passes over them, and PaintTopLayer paints them, in
    //  their order, for a window to flush after the page. Text is drawn after
    //  every fill of a flush, so a child painted with the rest could not
    //  cover the text of those beneath it. A subclass can add what it draws
    //  around them. Each pass then runs PaintAfterSiblings on the children it
    //  painted, outside their clips, so their chrome lies over their
    //  neighbors.
    void              SetTopLayer   (std::vector<IDxuiControl *> children) { m_topLayer = std::move (children); }
    virtual bool      HasTopLayer   () const                               { return !m_topLayer.empty() || m_raised != nullptr; }

    //  One child painted above even the top layer while it is lifted off its
    //  place, as a toolbar carried by its handle is, so its shadow falls
    //  over its neighbors and their text; null for none.
    void            SetRaisedChild (IDxuiControl * child)                { m_raised = child; }
    IDxuiControl  * GetRaisedChild () const                              { return m_raised; }
    virtual void    PaintTopLayer  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme);

    size_t            GetChildCount () const                   override { return m_children.size(); }
    IDxuiControl *    GetChild      (size_t index) const       override { return (index < m_children.size()) ? m_children[index].raw : nullptr; }

    //  A rectangle a child's painting stays inside, as a pane's controls stay
    //  inside the pane: fills and text past it are cut off.
    void              SetChildClip    (const IDxuiControl * child, const RECT & clip) { m_childClips[child] = clip; }
    void              ClearChildClip  (const IDxuiControl * child)                    { m_childClips.erase (child); }
    bool              TryGetChildClip (const IDxuiControl * child, RECT & clip) const;

protected:
    void              OnVisibilityChanged() override;

    //  Whether the hit test counts a child, for a window whose children are
    //  on screen in more than one window, as the debugger's floating panes
    //  are: a point in one window lies on that window's controls only.
    virtual bool      IsChildHitTestable (const IDxuiControl & child) const { (void) child; return true; }

    const IDxuiControl *  FindChildAt (POINT pointPx, POINT & childPx) const;

private:
    void              AppendChild  (std::unique_ptr<IDxuiControl> child);
    void              MarkDirty    ();
    void              PaintChild   (IDxuiControl * child, IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme);

    //
    //  Unified child entry. Owned entries hold `owned` (a unique_ptr
    //  to the child) with `raw == owned.get()`. Adopted entries hold
    //  `owned == nullptr` and `raw == <external pointer>`. Insertion
    //  order is preserved across Add / Adopt calls so the paint
    //  back-to-front and input front-to-back walks see one unified
    //  list.
    //
    struct ChildSlot
    {
        IDxuiControl *                  raw   = nullptr;
        std::unique_ptr<IDxuiControl>   owned;
    };

    std::vector<ChildSlot>                          m_children;
    std::vector<IDxuiControl *>                     m_topLayer;
    IDxuiControl                                  * m_raised        = nullptr;
    std::unordered_map<const IDxuiControl *, RECT>  m_childClips;
    std::unique_ptr<IDxuiLayout>                    m_layout;
    bool                                            m_dirty         = false;
    RECT                                            m_lastBoundsDip = {};
    DxuiDpiScaler                                   m_lastScaler;
    bool                                            m_haveLast      = false;
    float                                           m_zoom          = 1.0f;
};
