#include "Pch.h"

#include "Debugger/Reverse/HistoryThumbnails.h"
#include "Debugger/Reverse/IHistoryFrameRenderer.h"
#include "Ui/Debugger/HistoryTimelineControl.h"
#include "../Dxui/MockDxuiTextRenderer.h"
#include "Ui/Debugger/ViewOnlyStripSource.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FakeTimelineSource
//
//  Counts the calls from a strip.
//
////////////////////////////////////////////////////////////////////////////////

class FakeTimelineSource : public IDxuiImageStripSource
{
public:
    void   SetCellLayout     (int count, SIZE cellPx) override       { layoutCount = count; (void) cellPx; }
    Image  GetCellImage      (int index) override                    { (void) index; imageCalls++; return nullptr; }
    Image  GetPreviewImage   (int index) override                    { (void) index; previewCalls++; return nullptr; }
    void   OnCellClicked     (int index) override                    { (void) index; clicks++; }
    void   SetHoveredCell    (int index) override                    { hovered = index; }
    void   OnStripClicked    (int index, float offset) override      { (void) index; (void) offset; clicks++; }
    void   OnPlayheadDragged (float offset, bool isFinal) override   { (void) offset; (void) isFinal; clicks++; }
    void   OnLeadingLabelClicked() override                          { clicks++; }
    void   OnTrailingLabelClicked() override                         { clicks++; }
    std::wstring  GetLeadingLabel()  override                       { return leading; }
    std::wstring  GetTrailingLabel() override                       { return trailing; }

    std::wstring  leading;
    std::wstring  trailing;

    int  layoutCount  = -1;
    int  imageCalls   = 0;
    int  previewCalls = 0;
    int  clicks       = 0;
    int  hovered      = -1;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ViewOnlyStripSourceTests
//
//  A strip that is only looked at: its pictures come through, and its clicks
//  and drags go nowhere.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ViewOnlyStripSourceTests)
{
public:

    TEST_METHOD (PicturesAndHoverPassThrough)
    {
        FakeTimelineSource   inner;
        ViewOnlyStripSource  view (inner);



        view.SetCellLayout (5, SIZE { 10, 10 });
        (void) view.GetCellImage    (1);
        (void) view.GetPreviewImage (2);
        view.SetHoveredCell (3);

        Assert::AreEqual (5, inner.layoutCount);
        Assert::AreEqual (1, inner.imageCalls);
        Assert::AreEqual (1, inner.previewCalls);
        Assert::AreEqual (3, inner.hovered);
    }


    TEST_METHOD (ClicksAndDragsGoNowhere)
    {
        FakeTimelineSource   inner;
        ViewOnlyStripSource  view (inner);



        view.OnCellClicked     (0);
        view.OnStripClicked    (0, 0.5f);
        view.OnPlayheadDragged (1.0f, true);
        view.OnLeadingLabelClicked();
        view.OnTrailingLabelClicked();

        Assert::AreEqual (0, inner.clicks);
        Assert::IsFalse  (view.IsTrailingLabelClickable());
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineControlTests
//
//  The timeline as a control: a layout sets the source's cells across its
//  width, a move over it hovers a cell, and a click on it calls the source
//  unless it is view only.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (HistoryTimelineControlTests)
{
public:

    static constexpr int  kWidthPx  = 400;
    static constexpr int  kHeightPx = 72;


    static DxuiMouseEvent MakeEvent (DxuiMouseEventKind kind, int x, int y)
    {
        DxuiMouseEvent  ev;



        ev.kind        = kind;
        ev.positionDip = POINT { x, y };

        return ev;
    }


    static void LayOut (HistoryTimelineControl & control)
    {
        DxuiDpiScaler  scaler;



        scaler.SetDpi (96);
        control.Layout (RECT { 0, 0, kWidthPx, kHeightPx }, scaler);
    }


    TEST_METHOD (LayoutSetsTheSourcesCells)
    {
        FakeTimelineSource      source;
        HistoryTimelineControl  control;



        control.SetSource (&source);
        LayOut (control);

        Assert::IsTrue   (source.layoutCount > 0, L"cells across the width");
        Assert::AreEqual (source.layoutCount, control.GetCellCount());
    }


    TEST_METHOD (AMoveHoversTheCellUnderThePointer)
    {
        FakeTimelineSource      source;
        HistoryTimelineControl  control;



        control.SetSource (&source);
        LayOut (control);

        Assert::IsTrue   (control.OnMouse (MakeEvent (DxuiMouseEventKind::Move, 5, kHeightPx / 2)));
        Assert::AreEqual (0, source.hovered);

        Assert::IsFalse  (control.OnMouse (MakeEvent (DxuiMouseEventKind::Move, kWidthPx + 10, kHeightPx / 2)), L"off the strip");
        Assert::AreEqual (-1, source.hovered, L"the hover is cleared");
    }


    TEST_METHOD (AClickReachesTheSource)
    {
        FakeTimelineSource      source;
        HistoryTimelineControl  control;



        control.SetSource (&source);
        LayOut (control);

        (void) control.OnMouse (MakeEvent (DxuiMouseEventKind::Down, 5, kHeightPx / 2));
        (void) control.OnMouse (MakeEvent (DxuiMouseEventKind::Up,   5, kHeightPx / 2));

        Assert::IsTrue (source.clicks > 0);
    }


    TEST_METHOD (AClickOnAViewOnlyTimelineDoesNothing)
    {
        FakeTimelineSource      source;
        HistoryTimelineControl  control;



        control.SetSource   (&source);
        control.SetViewOnly (true);
        LayOut (control);

        Assert::IsTrue (control.OnMouse (MakeEvent (DxuiMouseEventKind::Down, 5, kHeightPx / 2)), L"taken");
        Assert::IsTrue (control.OnMouse (MakeEvent (DxuiMouseEventKind::Up,   5, kHeightPx / 2)));

        Assert::AreEqual (0, source.clicks);
        Assert::IsTrue   (source.layoutCount > 0, L"the pictures come from the source");
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlankHistoryFrameRenderer
//
////////////////////////////////////////////////////////////////////////////////

class BlankHistoryFrameRenderer : public IHistoryFrameRenderer
{
public:
    HRESULT Render (const std::vector<Byte>  & state,
                    std::vector<uint32_t>    & outBgra,
                    int                      & outWidth,
                    int                      & outHeight) override
    {
        (void) state;
        (void) outBgra;
        (void) outWidth;
        (void) outHeight;

        return E_NOTIMPL;
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineLabelTests
//
//  A timeline over a machine's history has time labels with no debugger
//  window: the start time at its leading end, the mode at its trailing end,
//  and the times under the pointer.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (HistoryTimelineLabelTests)
{
public:

    static constexpr uint64_t  kCycle    = 1'020'484;   // one second of a 1.02 MHz machine
    static constexpr uint64_t  kWallTime = 133'000'000'000'000'000ULL;


    TEST_METHOD (ThePointerHasTimeLabelsWithNoDebugger)
    {
        BlankHistoryFrameRenderer  renderer;
        HistoryThumbnails          thumbnails (renderer);
        std::wstring               top;
        std::wstring               bottom;



        Assert::IsTrue  (thumbnails.GetPlayhead().Label (kCycle, kWallTime, top, bottom));
        Assert::IsFalse (top.empty(),    L"the host's time");
        Assert::IsFalse (bottom.empty(), L"the time since power-on");
    }


    TEST_METHOD (TheEndsHaveLabelsWithNoDebugger)
    {
        BlankHistoryFrameRenderer  renderer;
        HistoryThumbnails          thumbnails (renderer);
        HistoryTimelineControl     control;
        MockDxuiTextRenderer       text;
        DxuiDpiScaler              scaler;
        RECT                       bounds   = { 0, 0, 600, 72 };



        scaler.SetDpi (96);
        thumbnails.GetPlayhead().SetBegin (kCycle, kWallTime);

        control.SetSource        (&thumbnails);
        control.SetViewOnly      (true);
        control.SetLabelsOutside (true);
        control.SetTextRenderer  (&text);
        control.Layout           (bounds, scaler);

        Assert::IsFalse (thumbnails.GetLeadingLabel().empty(),  L"the start time");
        Assert::IsFalse (thumbnails.GetTrailingLabel().empty(), L"the mode");
        Assert::IsTrue  (control.GetStrip().GetPicturesRect().left  > bounds.left,  L"room for the leading label");
        Assert::IsTrue  (control.GetStrip().GetPicturesRect().right < bounds.right, L"room for the trailing label");
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineEndLabelTests
//
//  End labels under the pictures, as an option: the start under the first
//  frame and aligned to its left edge, the end under the last frame and
//  aligned to its right edge. Off, the labels go beside the pictures. The
//  newest end reads Live while recording is on, and the time history ends
//  at with recording off.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (HistoryTimelineEndLabelTests)
{
public:

    static constexpr uint64_t  kBeginCycle = 1'020'484;
    static constexpr uint64_t  kEndCycle   = 61'229'040;   // a minute of a 1.02 MHz machine
    static constexpr uint64_t  kWallTime   = 133'000'000'000'000'000ULL;


    static void LayOut (HistoryTimelineControl & control, MockDxuiTextRenderer & text, const RECT & bounds)
    {
        DxuiDpiScaler  scaler;



        scaler.SetDpi (96);
        control.SetTextRenderer  (&text);
        control.SetLabelsOutside (true);
        control.Layout           (bounds, scaler);
    }


    TEST_METHOD (EndLabelsGoUnderTheEndFrames)
    {
        FakeTimelineSource      source;
        HistoryTimelineControl  control;
        MockDxuiTextRenderer    text;
        RECT                    bounds = { 0, 0, 800, 160 };
        RECT                    pics   = {};
        RECT                    lead   = {};
        RECT                    trail  = {};



        source.leading  = L"4:23:56 PM";
        source.trailing = L"Live";

        control.SetSource         (&source);
        control.SetEndLabelsBelow (true);
        LayOut (control, text, bounds);

        pics  = control.GetStrip().GetPicturesRect();
        lead  = control.GetStrip().GetLeadingLabelRect();
        trail = control.GetStrip().GetTrailingLabelRect();

        Assert::AreEqual (bounds.left,  pics.left,  L"the pictures take the whole width");
        Assert::AreEqual (bounds.right, pics.right);
        Assert::IsTrue   (pics.bottom < bounds.bottom, L"a row under the pictures");
        Assert::IsTrue   (lead.top  >= pics.bottom && trail.top >= pics.bottom, L"the labels are under the pictures");
        Assert::AreEqual (pics.left,  lead.left,   L"the start lines up with the first frame's left edge");
        Assert::AreEqual (pics.right, trail.right, L"the end lines up with the last frame's right edge");
    }


    TEST_METHOD (EndLabelsGoBesideThePicturesByDefault)
    {
        FakeTimelineSource      source;
        HistoryTimelineControl  control;
        MockDxuiTextRenderer    text;
        RECT                    bounds = { 0, 0, 800, 72 };
        RECT                    pics   = {};



        source.leading  = L"4:23:56 PM";
        source.trailing = L"Live";

        control.SetSource (&source);
        LayOut (control, text, bounds);

        pics = control.GetStrip().GetPicturesRect();

        Assert::IsTrue   (pics.left > bounds.left && pics.right < bounds.right, L"beside the pictures");
        Assert::AreEqual (bounds.bottom, pics.bottom, L"no row under them");
    }


    TEST_METHOD (TheNewestEndIsLiveWhileRecording)
    {
        BlankHistoryFrameRenderer  renderer;
        HistoryThumbnails          thumbnails (renderer);



        thumbnails.GetPlayhead().SetBegin     (kBeginCycle, kWallTime);
        thumbnails.GetPlayhead().SetTime      (kEndCycle, kWallTime, kEndCycle);
        thumbnails.GetPlayhead().SetRecording (true);

        Assert::AreEqual (std::wstring (L"Live"), thumbnails.GetTrailingLabel());
        Assert::IsTrue   (thumbnails.IsTrailingLabelAccented(), L"with the live dot");
    }


    TEST_METHOD (TheNewestEndIsTheEndTimeOnceNotRecording)
    {
        BlankHistoryFrameRenderer  renderer;
        HistoryThumbnails          thumbnails (renderer);
        std::wstring               top;
        std::wstring               bottom;



        thumbnails.GetPlayhead().SetBegin     (kBeginCycle, kWallTime);
        thumbnails.GetPlayhead().SetTime      (kEndCycle, kWallTime, kEndCycle);
        thumbnails.GetPlayhead().SetRecording (false);
        (void) thumbnails.GetPlayhead().LabelAt (kEndCycle, top, bottom);

        Assert::IsFalse  (top.empty());
        Assert::AreEqual (top, thumbnails.GetTrailingLabel(), L"the start's format, at the end of history");
        Assert::IsFalse  (thumbnails.IsTrailingLabelAccented(), L"no live dot");
        Assert::IsFalse  (thumbnails.IsTrailingLabelClickable());
    }
};
