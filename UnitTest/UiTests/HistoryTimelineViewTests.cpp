#include "Pch.h"

#include "Debugger/Reverse/HistoryThumbnails.h"
#include "Debugger/Reverse/IHistoryFrameRenderer.h"
#include "Shell/EmulatorShell.h"
#include "Ui/Dialogs/DialogBodyContent.h"
#include "Ui/Dialogs/DialogDefinition.h"
#include "Ui/Dialogs/HistoryTimelineView.h"
#include "Ui/Dialogs/IDialogBodyExtra.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FakeBodyExtra
//
//  A control above a dialog's body. Its bounds are set where it is laid out.
//
////////////////////////////////////////////////////////////////////////////////

class FakeBodyExtra : public IDialogBodyExtra
{
public:
    static constexpr int  kHeightDip = 40;

    explicit FakeBodyExtra (DialogExtraPlacement placement = DialogExtraPlacement::Above) : m_placement (placement) {}

    DialogExtraPlacement  GetPlacement() const override { return m_placement; }

    int   GetHeightDip     () const override                                              { return kHeightDip; }
    void  AttachToWindow   (DxuiWindow & window) override                                 { (void) window; }
    void  DetachFromWindow() override                                                     {}
    void  Layout           (const RECT & boundsPx, const DxuiDpiScaler & scaler) override { (void) scaler; SetBounds (boundsPx); laidOut = true; }
    void  Paint            (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override { (void) painter; (void) text; (void) theme; }

    bool  laidOut = false;

private:
    DialogExtraPlacement  m_placement = DialogExtraPlacement::Above;
};





////////////////////////////////////////////////////////////////////////////////
//
//  NullHistoryFrameRenderer
//
////////////////////////////////////////////////////////////////////////////////

class NullHistoryFrameRenderer : public IHistoryFrameRenderer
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
//  DialogBodyExtraTests
//
//  A control above a dialog's body: the body makes room for it above the
//  text, across its whole width.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DialogBodyExtraTests)
{
public:

    static constexpr int  kWidthPx = 300;
    static constexpr int  kGapDip  = 12;


    TEST_METHOD (TheBodyIsTallerByTheControlAndAGap)
    {
        DialogBodyContent               plain;
        DialogBodyContent               above;
        std::shared_ptr<FakeBodyExtra>  control = std::make_shared<FakeBodyExtra>();
        DialogTextRun                   run;



        run.text = L"Text";
        plain.SetRuns      ({ run });
        above.SetRuns      ({ run });
        above.SetBodyExtra (control);

        Assert::AreEqual (FakeBodyExtra::kHeightDip + kGapDip, above.GetPreferredHeightDip() - plain.GetPreferredHeightDip());
    }


    TEST_METHOD (TheControlIsLaidOutAboveTheText)
    {
        DialogBodyContent               body;
        std::shared_ptr<FakeBodyExtra>  control = std::make_shared<FakeBodyExtra>();
        DialogTextRun                   run;
        DxuiDpiScaler                   scaler;
        RECT                            text    = {};



        scaler.SetDpi (96);
        run.text = L"Text";
        body.SetRuns      ({ run });
        body.SetBodyExtra (control);
        body.Layout       (RECT { 0, 0, kWidthPx, 200 }, scaler);

        text = body.GetChild (0)->GetBounds();

        Assert::IsTrue   (control->laidOut);
        Assert::AreEqual (0L,                              control->GetBounds().top);
        Assert::AreEqual ((LONG) kWidthPx,                 control->GetBounds().right, L"the body's whole width");
        Assert::AreEqual ((LONG) FakeBodyExtra::kHeightDip, control->GetBounds().bottom);
        Assert::AreEqual ((LONG) (FakeBodyExtra::kHeightDip + kGapDip), text.top, L"the text starts below it");
    }


    TEST_METHOD (TheControlIsLaidOutBelowTheText)
    {
        DialogBodyContent               body;
        std::shared_ptr<FakeBodyExtra>  control = std::make_shared<FakeBodyExtra> (DialogExtraPlacement::Below);
        DialogTextRun                   run;
        DxuiDpiScaler                   scaler;
        RECT                            text    = {};



        scaler.SetDpi (96);
        run.text = L"Text";
        body.SetRuns      ({ run });
        body.SetBodyExtra (control);
        body.Layout       (RECT { 0, 0, kWidthPx, 200 }, scaler);

        text = body.GetChild (0)->GetBounds();

        Assert::AreEqual (0L,                                      text.top, L"the text starts at the top");
        Assert::AreEqual ((LONG) (text.bottom + kGapDip),          control->GetBounds().top, L"the control starts a gap below the text");
        Assert::AreEqual ((LONG) (text.bottom + kGapDip + FakeBodyExtra::kHeightDip), control->GetBounds().bottom);
        Assert::AreEqual ((LONG) kWidthPx,                         control->GetBounds().right, L"the body's whole width");
    }


    TEST_METHOD (TheTimelineIsBelowTheWarningsText)
    {
        NullHistoryFrameRenderer  renderer;
        HistoryThumbnails         thumbnails (renderer);
        HistoryTimelineView       view (thumbnails);



        Assert::IsTrue (view.GetPlacement() == DialogExtraPlacement::Below);
    }


    TEST_METHOD (TheHistoryWarningShowsTheTimeline)
    {
        std::shared_ptr<FakeBodyExtra>  control = std::make_shared<FakeBodyExtra>();
        DialogDefinition                withHistory    = EmulatorShell::MakeHistoryWarningDialog (EmulatorShell::HistoryWarning::PowerCycle, EmulatorShell::GetPowerCycleLine (L"Apple //e"), control);
        DialogDefinition                withoutHistory = EmulatorShell::MakeHistoryWarningDialog (EmulatorShell::HistoryWarning::PowerCycle, EmulatorShell::GetPowerCycleLine (L"Apple //e"));



        Assert::IsTrue   (withHistory.bodyExtra == control);
        Assert::AreEqual ((size_t) 1, withHistory.body.size(), L"the same one line of text");
        Assert::IsTrue   (withoutHistory.bodyExtra == nullptr, L"no history, no timeline");
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryTimelineViewTests
//
//  The view draws the thumbnails while it exists, and puts back the layout
//  and visibility set for another timeline.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (HistoryTimelineViewTests)
{
public:

    TEST_METHOD (TheViewDrawsThroughAStripOfItsOwn)
    {
        NullHistoryFrameRenderer  renderer;
        HistoryThumbnails         thumbnails (renderer);
        DxuiDpiScaler             scaler;
        int                       count      = 0;
        SIZE                      cellPx     = {};



        scaler.SetDpi (96);
        thumbnails.SetCellLayout (7, SIZE { 20, 14 });

        {
            HistoryTimelineView  view (thumbnails);

            Assert::IsTrue (thumbnails.IsVisible(), L"drawn while the view exists");

            view.Layout (RECT { 0, 0, 400, HistoryTimelineView::kHeightDip }, scaler);
            view.GetStrip().GetCellLayout (count, cellPx);
            Assert::AreNotEqual (7, count, L"laid out for the view");

            thumbnails.GetCellLayout (count, cellPx);
            Assert::AreEqual (7, count, L"the first strip's layout stays");
        }

        Assert::IsFalse (thumbnails.IsVisible(), L"hidden again");
    }


    //  Eight frames fit across the warning's strip at its full width.
    TEST_METHOD (TheStripShowsEightFrames)
    {
        constexpr int             kFrames    = 8;
        NullHistoryFrameRenderer  renderer;
        HistoryThumbnails         thumbnails (renderer);
        HistoryTimelineView       view (thumbnails);
        DxuiDpiScaler             scaler;
        int                       count      = 0;
        SIZE                      cellPx     = {};



        scaler.SetDpi (96);
        view.Layout (RECT { 0, 0, HistoryTimelineView::kWidthDip, HistoryTimelineView::kHeightDip }, scaler);
        view.GetStrip().GetCellLayout (count, cellPx);

        Assert::AreEqual (kFrames, count);
    }


    //  The debugger's strip lays out the same thumbnails while the warning is
    //  up. Each strip has separate cells at the same time, so the view's cells
    //  never index the debugger's.
    TEST_METHOD (TwoStripsKeepTheirOwnLayoutsAtOnce)
    {
        NullHistoryFrameRenderer  renderer;
        HistoryThumbnails         thumbnails (renderer);
        HistoryTimelineView       view (thumbnails);
        DxuiDpiScaler             scaler;
        int                       count      = 0;
        SIZE                      cellPx     = {};



        scaler.SetDpi (96);
        view.Layout (RECT { 0, 0, HistoryTimelineView::kWidthDip, HistoryTimelineView::kHeightDip }, scaler);
        thumbnails.SetCellLayout (30, SIZE { 24, 16 });

        view.GetStrip().GetCellLayout (count, cellPx);
        Assert::AreEqual (8, count, L"the view's layout");

        thumbnails.GetCellLayout (count, cellPx);
        Assert::AreEqual (30,  count, L"the debugger's layout");
        Assert::AreEqual (24L, cellPx.cx);
    }


    TEST_METHOD (APressOverTheStripDoesNothing)
    {
        NullHistoryFrameRenderer  renderer;
        HistoryThumbnails         thumbnails (renderer);
        HistoryTimelineView       view (thumbnails);
        DxuiDpiScaler             scaler;
        DxuiMouseEvent            ev;
        int                       seeks      = 0;



        scaler.SetDpi (96);
        thumbnails.SetOnSeek ([&seeks] (const HistoryThumbnailCell & cell) { (void) cell; seeks++; });
        view.Layout (RECT { 0, 0, 400, HistoryTimelineView::kHeightDip }, scaler);

        ev.kind        = DxuiMouseEventKind::Down;
        ev.positionDip = POINT { 50, 20 };
        Assert::IsTrue (view.OnMouse (ev), L"taken");

        ev.kind = DxuiMouseEventKind::Up;
        Assert::IsTrue   (view.OnMouse (ev));
        Assert::AreEqual (0, seeks, L"no seek");
    }
};
