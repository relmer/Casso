#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/DiskComparison.h"
#include "Ui/DiskInspector/DiskInspectorPalette.h"
#include "Ui/DiskInspector/EditController.h"
#include "Ui/DiskInspector/FindMarks.h"
#include "Ui/DiskInspector/InspectorViewModel.h"
#include "Shell/InspectorStatusPublisher.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorHead
//
//  The drive's head as the platter and the strip draw it: its quarter
//  track, the turn of the record under it, and what it is doing (FR-064,
//  FR-066).
//
////////////////////////////////////////////////////////////////////////////////

struct InspectorHead
{
    bool          isShown      = false;
    int           quarterTrack = -1;
    double        turn         = 0.0;
    HeadActivity  activity     = HeadActivity::Idle;
};





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorViewContext
//
//  What every view of the inspector window reads: the disk's analysis, the
//  view model it changes, the resolved palette, and the call to make after
//  it changes the selection so the other views follow, and while comparing
//  the comparison and B's analysis.
//
////////////////////////////////////////////////////////////////////////////////

struct InspectorViewContext
{
    const DiskAnalysis        * analysis          = nullptr;
    InspectorViewModel        * model             = nullptr;
    DiskInspectorPalette        palette           = DiskInspectorPalette::MakeFallback (true);
    bool                        hasDisk           = false;
    bool                        isTimingMode      = false;
    double                      timingRange       = 0.05;
    const FileMap             * fileMap           = nullptr;
    int                         selectedFile      = -1;
    bool                        isFilesOverlay    = false;
    bool                        isFileHighlighted = false;
    POINT                       hoverPx           = { SHRT_MIN, SHRT_MIN };
    RECT                        scenePx           = {};
    bool                        isDiffsOverlay    = false;
    bool                        isIssuesOverlay   = false;
    InspectorHead               head;
    const DriveHeadState      * drive             = nullptr;
    bool                        isReadsOverlay    = false;
    bool                        isWritesOverlay   = false;
    bool                        isScansOverlay    = false;
    const DiskComparison      * comparison        = nullptr;
    bool                        isSecondImage     = false;   // the view is of B's image, so a difference is at its B nibbles
    const DiskAnalysis        * analysisB         = nullptr;
    const TrackAnalysis       * trackB            = nullptr;
    const vector<Difference>  * nibbleDiffs       = nullptr;
    const vector<int>         * diffCells         = nullptr;
    const FindMarks           * findMarks         = nullptr;
    EditController            * edits             = nullptr;
    const IDxuiControl        * selectionSource   = nullptr;
    HWND                        hwnd              = nullptr;   // the inspector's window, for the views' menus
    std::function<void ()>    onSelectionChanged;

    //  The selection made from an error finding: its quarter track, sector
    //  and nibbles, until another selection replaces it.
    int                         errorQuarterTrack = -1;
    int                         errorSector       = -1;
    int                         errorFirstNibble  = -1;
    int                         errorNibbleCount  = 0;

    //  No selection from an error finding: after another disk is opened or
    //  the disk is analyzed again from the start, its findings are new.
    void  ClearErrorSelection ()
    {
        errorQuarterTrack = -1;
        errorSector       = -1;
        errorFirstNibble  = -1;
        errorNibbleCount  = 0;
    }

    bool  IsErrorSelected () const
    {
        return model != nullptr && errorQuarterTrack >= 0 && model->GetQuarterTrack() == errorQuarterTrack && model->GetSectorIndex() == errorSector &&
               model->GetFirstNibble() == errorFirstNibble && model->GetNibbleCount() == errorNibbleCount;
    }

    const TrackAnalysis *  GetTrack () const { return (model != nullptr && hasDisk) ? model->GetTrack() : nullptr; }

    //  The name a comparison's text uses for a side: its file name, with a
    //  folder added where the two match, from DiskComparer::GetSideNames.
    std::wstring  GetSideName (int side) const { return (comparison != nullptr) ? comparison->names.Get (side) : SideNames().Get (side); }
};





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorView
//
//  A view of the inspector window: a Dxui control laid out in pixels, which
//  gives the tooltip for a point when it has one.
//
////////////////////////////////////////////////////////////////////////////////

class InspectorView : public IDxuiControl
{
public:
    static constexpr float  kTextDip  = 13.0f;
    static constexpr float  kSmallDip = 11.0f;

    explicit InspectorView (InspectorViewContext & context) : m_context (context) {}

    void  Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler) override
    {
        SetBounds (boundsDip);
        m_scaler = scaler;
    }

    //  A swatch beside each tooltip line about a color under a point; false
    //  when the tip has no color lines.
    virtual bool  GetTooltipSwatches (POINT pointPx, vector<DxuiTooltipSwatch> & outSwatches) const
    {
        (void) pointPx;
        (void) outSwatches;
        return false;
    }

    //  A color for each tooltip line drawn in other than the text color,
    //  such as an error; false when every line is in the text color.
    virtual bool  GetTooltipLineColors (POINT pointPx, vector<uint32_t> & outArgbs) const
    {
        (void) pointPx;
        (void) outArgbs;
        return false;
    }

    //  The text and the rectangle it describes, for the window's tooltip.
    virtual bool  GetTooltip (POINT pointPx, std::wstring & outText, RECT & outAnchorPx) const
    {
        (void) pointPx;
        (void) outText;
        (void) outAnchorPx;
        return false;
    }

    //  The moving part of the view's shimmer alone, drawn over a copy of the
    //  window's content while InspectorMarquee::GetPart is Band.
    virtual void  PaintSweep (IDxuiPainter & painter, const IDxuiTheme & theme)
    {
        (void) painter;
        (void) theme;
    }

    //  Called when a focusable view gets the focus, by Tab or by a click, so
    //  the window can move the keys to it.
    using FocusFn = std::function<void()>;
    void  SetOnFocus (FocusFn fn) { m_onFocus = std::move (fn); }

    //  The rows of the view's context menu. With it set, a right-click on the
    //  view opens the menu at the pointer, and the Menu key and Shift+F10 open
    //  it at the view's top left while the keys go to the view.
    using MenuFn = std::function<std::vector<DxuiPopupMenuItem> ()>;
    virtual void  SetOnContextMenu (MenuFn fn) { m_contextMenu = std::move (fn); }

    bool  TryGetContextMenu (const DxuiContextMenuRequest & request, std::vector<DxuiPopupMenuItem> & outItems, POINT & outAt) override
    {
        bool  isShown = m_contextMenu && (request.isKeyboard || PtInRect (&m_boundsDip, request.pointPx));



        if (isShown)
        {
            outItems = m_contextMenu();
            outAt    = request.isKeyboard ? POINT { m_boundsDip.left, m_boundsDip.top } : request.pointPx;
        }

        return isShown && !outItems.empty();
    }

    void  OnFocusChanged (bool isFocused) override
    {
        if (isFocused && m_onFocus)
        {
            m_onFocus();
        }
    }

    //  Whether the keys go to this view now, for its focused look.
    void  SetHasKeys (bool hasKeys) { m_hasKeys = hasKeys; }

protected:
    //  The theme for content over a near-black panel (FR-150): the
    //  window's on a dark surface, the dark theme on a light one.
    const IDxuiTheme &  GetPanelTheme (const IDxuiTheme & surface) const
    {
        static const DxuiTheme  s_kDark = DxuiTheme::Dark();



        return m_context.palette.isDarkSurface ? surface : s_kDark;
    }

    //  The context's selectionSource is this view for the call.
    void  NotifySelection() const
    {
        if (m_context.onSelectionChanged)
        {
            m_context.selectionSource = this;
            m_context.onSelectionChanged();
            m_context.selectionSource = nullptr;
        }
    }

    float  GetWidth  () const { return static_cast<float> (m_boundsDip.right - m_boundsDip.left); }
    float  GetHeight () const { return static_cast<float> (m_boundsDip.bottom - m_boundsDip.top); }

    InspectorViewContext &  m_context;
    FocusFn                 m_onFocus;
    MenuFn                  m_contextMenu;
    bool                    m_hasKeys = false;
    DxuiDpiScaler           m_scaler;
};
