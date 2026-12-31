#pragma once

#include "Pch.h"
#include "Debugger/Reply.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FlameGraphView
//
//  The profile's call tree as rows of bars, Top level across the top and
//  each routine under its caller, as wide as its total. A zoomed routine
//  spans the width under its callers' bars. A click on a bar selects its
//  routine, outlining the bar, and moves the disassembly to it; a
//  double-click zooms to it, so a double-click on Top level zooms out.
//
//  The view is the part of the zoomed routine's width on screen, so a bar
//  too narrow to read can be widened without a zoom to its routine.
//
//  Bounds are pixels, like every Dxui control.
//
////////////////////////////////////////////////////////////////////////////////

class FlameGraphView : public IDxuiControl
{
public:
    FlameGraphView() { m_focusable = true; }

    struct Bar
    {
        size_t  node  = 0;
        int     row   = 0;
        float   x     = 0.0f;
        float   width = 0.0f;
    };

    //  The first and last place in view, as shares of the zoomed node's width.
    using View = std::pair<double, double>;

    static constexpr View    kWholeView = { 0.0, 1.0 };
    static constexpr double  kMinView   = 1e-7;

    using  ActivateFn          = std::function<void (const DebugAddress & at)>;
    using  ActivateProcedureFn = std::function<void (const PascalPosition & procedure)>;
    using  SelectFn            = std::function<void (size_t routine)>;
    using  ZoomFn              = std::function<void (size_t node)>;

    static constexpr int  kRowDip   = 20;
    static constexpr int  kLabelDip = 24;

    //  The ring around the clicked routine's other bars, and the line inside
    //  it.
    static constexpr float     kOtherRingDip  = 2.5f;
    static constexpr uint32_t  kOtherRingArgb = 0xFFFFFFFF;
    static constexpr uint32_t  kOtherLineArgb = 0xFF101010;

    void  SetData       (const std::optional<ProfileData> & profile);
    void  SetOnActivate (ActivateFn activate) { m_activate = std::move (activate); }

    //  For a Pascal procedure, which has no address.
    void  SetOnActivateProcedure (ActivateProcedureFn activate) { m_activateProcedure = std::move (activate); }
    void  SetOnSelect            (SelectFn select)     { m_select   = std::move (select); }
    void  SetOnZoom              (ZoomFn zoom)         { m_onZoom   = std::move (zoom); }
    //  A node to zoom to, with all of its width in view; and the part of the
    //  width in view.
    void  SetZoom       (size_t node);
    void  SetView       (const View & view);

    size_t                    GetZoom     () const { return m_zoom; }
    const View              & GetView     () const { return m_view; }
    std::optional<size_t>     GetSelected () const { return m_selected; }

    //  Where a zoom from the keyboard is centered: the middle of the selected
    //  bar, or of the graph when the bar is out of view or none is selected.
    int                       GetZoomX    () const;
    const std::vector<Bar>  & GetBars     () const { return m_bars; }

    //  The bars over a width: the zoomed node's callers full width, one row
    //  each, then the zoomed node, then its callees by their share of its
    //  total. A bar under a pixel wide is left out, with its callees, and so
    //  is one out of view; one partly in view is cut to it.
    static std::vector<Bar>  LayoutBars (const std::vector<ProfileTreeEntry> & tree, size_t zoom, float left, float width, const View & view = kWholeView);

    //  The view scaled by factor around the place at x, less than 1 zooming
    //  in, and moved along by a share of its width.
    View  ZoomAround (int x, double factor) const;
    View  Pan        (double share) const;

    //  A routine's color, one of a few hues by its place in the routines.
    static uint32_t  GetRoutineColor (size_t routine);

    std::optional<size_t>  FindBarAt     (POINT point) const;

    //  The routine of the bar at a point, an index in the profile's
    //  routines, or none.
    std::optional<size_t>  FindRoutineAt (POINT point) const;
    bool                   TryGetTipAt   (POINT point, std::wstring & text) const;

    void                Layout            (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void                Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool                OnMouse           (const DxuiMouseEvent & ev) override;

    //  A routine's tip head in place of GetTipHead, as the Profiler's lists have it.
    void                SetTipHead        (std::function<std::string (const ProfileRoutineEntry & routine)> tipHead) { m_tipHead = std::move (tipHead); }

    //  Takes the time the clicked bar's dashes march to; true while they do.
    bool                Animate           (int64_t nowMs);
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Custom; }
    std::wstring        GetAccessibleName () const override { return L"Flame graph"; }
    void                OnFocusChanged    (bool isFocused) override { m_isFocused = isFocused; }

private:
    struct Click
    {
        ULONGLONG  time = 0;
        POINT      at   = {};
        size_t     node = 0;
    };

    void   Relayout   ();

    static std::vector<uint64_t>  GetPath   (const std::vector<ProfileTreeEntry> & tree, const std::vector<ProfileRoutineEntry> & routines, size_t node);
    static std::optional<size_t>  FindPath  (const std::vector<ProfileTreeEntry> & tree, const std::vector<ProfileRoutineEntry> & routines, const std::vector<uint64_t> & path);
    float                         GetRowTop (int row) const;

    std::vector<ProfileTreeEntry>     m_tree;
    std::vector<ProfileRoutineEntry>  m_routines;
    std::string                       m_topTip;
    std::function<std::string (const ProfileRoutineEntry & routine)>  m_tipHead;
    std::vector<Bar>       m_bars;
    size_t                 m_zoom              = 0;
    View                   m_view              = kWholeView;
    std::optional<size_t>  m_selected;
    bool                   m_isFocused         = false;
    int64_t                m_nowMs             = 0;
    std::optional<Click>   m_click;
    ActivateFn             m_activate;
    ActivateProcedureFn    m_activateProcedure;
    SelectFn               m_select;
    ZoomFn                 m_onZoom;
    DxuiDpiScaler          m_scaler;
};
