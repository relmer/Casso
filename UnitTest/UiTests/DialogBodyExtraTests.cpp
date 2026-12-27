#include "Pch.h"

#include "Ui/Dialogs/DialogBodyContent.h"
#include "Ui/Dialogs/DialogCheckboxExtra.h"
#include "Ui/Dialogs/DialogDefinition.h"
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


    //  The rows on screen change with the option below them.
    TEST_METHOD (ACheckboxChangesTheRowsText)
    {
        DialogBodyContent                     body;
        DialogTextRun                         row;
        bool                                  isOn    = false;
        std::shared_ptr<DialogCheckboxExtra>  control;
        DxuiKeyEvent                          space;



        row.text      = L"Left Alt";
        row.rightText = L"Open";
        body.SetRuns ({ row });

        control = std::make_shared<DialogCheckboxExtra> (L"Option", false,
                                                         [&isOn] (bool isChecked) { isOn = isChecked; },
                                                         [&isOn, row] ()
                                                         {
                                                             DialogTextRun  changed = row;

                                                             changed.text = isOn ? L"Left Windows" : L"Left Alt";

                                                             return std::vector<DialogTextRun> { changed };
                                                         });

        body.SetBodyExtra (control);
        control->SetTextUpdater ([&body] (const std::vector<DialogTextRun> & runs) { body.UpdateColumnText (runs); });
        control->OnFocusChanged (true);

        space.kind = DxuiKeyEventKind::Down;
        space.vk   = VK_SPACE;

        Assert::IsTrue   (control->OnKey (space));
        Assert::IsTrue   (isOn);
        Assert::AreEqual (std::wstring (L"Left Windows"), static_cast<DxuiLabel *> (body.GetChild (0))->GetText());

        Assert::IsTrue   (control->OnKey (space));
        Assert::AreEqual (std::wstring (L"Left Alt"), static_cast<DxuiLabel *> (body.GetChild (0))->GetText());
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
};
