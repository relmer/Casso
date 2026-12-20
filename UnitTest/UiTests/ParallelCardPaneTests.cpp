#include "Pch.h"

#include "Ui/Settings/ParallelCardPane.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "Core/JsonParser.h"
#include "SettingsRecordingSink.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ParallelCardPaneTests
//
//  A parallel printer card's "Attached" dropdown against a staged card.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ParallelCardPaneTests)
{
public:

    static constexpr const char *  kTwoCards = R"JSON({
        "$cassoMachineVersion": 1,
        "name": "TestMachine",
        "internalDevices": [ { "type": "keyboard" } ],
        "slots": [ { "slot": 1, "device": "parallel-printer" },
                   { "slot": 5, "device": "parallel-printer", "ports": [ "" ] } ]
    })JSON";


    static JsonValue ParseOrFail (const char * text)
    {
        JsonValue        value;
        JsonParseError   error;
        HRESULT          hr = JsonParser::Parse (text, value, error);



        Assert::IsTrue (SUCCEEDED (hr));

        return value;
    }


    static void Pick (DxuiComboBox & combo, int index)
    {
        combo.Open();

        while (combo.GetHighlightIndex() < index)
        {
            combo.HandleKey (VK_DOWN);
        }

        while (combo.GetHighlightIndex() > index)
        {
            combo.HandleKey (VK_UP);
        }

        combo.HandleKey (VK_RETURN);
    }


    //  The dropdown lists the ImageWriter II and Nothing, and is set from
    //  the card in the pane's slot.
    TEST_METHOD (TheDropdownFollowsTheCardInItsSlot)
    {
        SettingsPanelState  state;
        ParallelCardPane    pane;
        JsonValue           machine = ParseOrFail (kTwoCards);



        AssertSucceeded (state.LoadFromMachine ("X", machine, machine));
        pane.SetState (&state);

        Assert::AreEqual (std::wstring (L"Attached:"), pane.GetLabel());
        Assert::IsTrue   (pane.GetDropdown().GetItems() == std::vector<std::wstring> { L"ImageWriter II", L"Nothing" });

        pane.SetSlot (1);
        pane.Rebuild();
        Assert::AreEqual ((int) ParallelCardPane::kPrinterChoice, pane.GetDropdown().GetSelectedIndex(), L"a card listing nothing has the printer");

        pane.SetSlot (5);
        pane.Rebuild();
        Assert::AreEqual ((int) ParallelCardPane::kNothingChoice, pane.GetDropdown().GetSelectedIndex(), L"a card with an empty connector");
    }


    //  A pick is staged for the pane's card alone, reported, and applied
    //  without a restart.
    TEST_METHOD (APickIsStagedForItsCard)
    {
        using Kind = PrinterConnection::Kind;

        SettingsPanelState     state;
        ParallelCardPane       pane;
        SettingsRecordingSink  sink;
        JsonValue              machine = ParseOrFail (kTwoCards);
        JsonValue              outJson;
        int                    reports = 0;



        AssertSucceeded (state.LoadFromMachine ("X", machine, machine));
        pane.SetState (&state);
        pane.SetOnChange ([&reports] (HRESULT hr) { reports += SUCCEEDED (hr) ? 1 : 0; });
        pane.SetSlot (5);
        pane.Rebuild();

        Pick (pane.GetDropdown(), ParallelCardPane::kPrinterChoice);

        Assert::AreEqual (1, reports);
        Assert::IsTrue   (state.GetPrinterConnections() == std::vector<PrinterConnection> { { Kind::ParallelCard, 1 }, { Kind::ParallelCard, 5 } }, L"slot 1's card has it too");
        Assert::IsFalse  (state.RequiresReset());

        pane.SetSlot (1);
        pane.Rebuild();
        Pick (pane.GetDropdown(), ParallelCardPane::kNothingChoice);

        Assert::IsTrue (state.GetPrinterConnections() == std::vector<PrinterConnection> { { Kind::ParallelCard, 5 } });

        AssertSucceeded (state.Apply (sink, outJson));
        Assert::IsTrue (sink.serialConnects == std::vector<std::string> ({ "parallel 1 off", "parallel 5 on" }));
    }


    //  The controls are placed in the label and controls columns, and the
    //  dropdown is wide enough for its longest choice.
    TEST_METHOD (LayoutPlacesTheLabelAndTheDropdown)
    {
        constexpr int     kX        = 40;
        constexpr int     kY        = 20;
        constexpr int     kLabel    = 90;
        constexpr int     kControls = 200;
        constexpr int     kRow      = 28;
        ParallelCardPane  pane;
        DxuiPanel         panel;
        DxuiDpiScaler     scaler;
        int               bottom    = 0;
        RECT              box       = {};



        pane.AdoptInto (panel);
        bottom = pane.Layout (kX, kY, kLabel, kControls, kRow, scaler);
        box    = pane.GetDropdown().GetBounds();

        Assert::AreEqual (kY + kRow, bottom);
        Assert::AreEqual ((LONG) (kX + kLabel), box.left);
        Assert::AreEqual ((LONG) (kX + kLabel + kControls), box.right);
        Assert::IsTrue   (pane.GetControlsMinWidthPx (scaler) > 0 && pane.GetControlsMinWidthPx (scaler) <= kControls);

        pane.SetVisible (false);
        Assert::IsFalse (pane.GetDropdown().IsVisible());
    }
};