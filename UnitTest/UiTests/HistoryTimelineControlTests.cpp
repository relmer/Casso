#include "Pch.h"

#include "Ui/Debugger/HistoryTimelineControl.h"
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
