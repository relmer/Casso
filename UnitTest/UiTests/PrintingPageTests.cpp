#include "Pch.h"

#include "Ui/Settings/PrintingPage.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "Core/JsonParser.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPageTests
//
//  The Printing tab's lines: one for each connector with the printer, or
//  one to the tab where it is attached, and the tab and row each opens.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PrintingPageTests)
{
public:
    using Kind = PrinterConnection::Kind;

    static constexpr const char *  kApple2c = R"JSON({
        "$cassoMachineVersion": 1,
        "name": "Apple2c",
        "internalDevices": [ { "type": "keyboard" } ],
        "ports": [ { "name": "disk",    "device": "" },
                   { "name": "serial1", "device": "" },
                   { "name": "serial2", "device": "imagewriter" } ]
    })JSON";

    static constexpr const char *  kSlots = R"JSON({
        "$cassoMachineVersion": 1,
        "name": "Apple2e",
        "internalDevices": [ { "type": "keyboard" } ],
        "slots": [ { "slot": 4, "device": "super-serial-card", "enabled": true },
                   { "slot": 5, "device": "parallel-printer", "ports": [ "" ] },
                   { "slot": 6, "device": "disk-ii" } ]
    })JSON";

    static constexpr const char *  kSlotsAndPort = R"JSON({
        "$cassoMachineVersion": 1,
        "name": "X",
        "internalDevices": [ { "type": "keyboard" } ],
        "slots": [ { "slot": 1, "device": "parallel-printer", "ports": [ "imagewriter" ] } ],
        "ports": [ { "name": "serial1", "device": "imagewriter" } ]
    })JSON";


    static void Load (SettingsPanelState & state, const char * text)
    {
        JsonValue       json;
        JsonParseError  error;
        HRESULT         hr = JsonParser::Parse (text, json, error);



        Assert::IsTrue (SUCCEEDED (hr));

        hr = state.LoadFromMachine ("X", json, json);
        Assert::IsTrue (SUCCEEDED (hr));
    }


    TEST_METHOD (EachKindOfConnectorHasItsLine)
    {
        Assert::AreEqual (std::wstring (L"ImageWriter II on Port 1"),                           PrintingPage::GetConnectionText ({ Kind::SerialPort, 1 }));
        Assert::AreEqual (std::wstring (L"ImageWriter II on the Super Serial Card in slot 2"), PrintingPage::GetConnectionText ({ Kind::SerialCard, 2 }));
        Assert::AreEqual (std::wstring (L"ImageWriter II on the parallel card in slot 1"),     PrintingPage::GetConnectionText ({ Kind::ParallelCard, 1 }));
    }


    TEST_METHOD (WithNoPrinter_TheLineIsToTheTabThatAttachesIt)
    {
        Assert::IsTrue (PrintingPage::GetLineTexts ({}, true)  == std::vector<std::wstring> { L"No printer is attached. Attach one on the Ports tab." });
        Assert::IsTrue (PrintingPage::GetLineTexts ({}, false) == std::vector<std::wstring> { L"No printer is attached. Attach one on the Slots tab." });
    }


    TEST_METHOD (TwoConnectorsHaveALineEach)
    {
        Assert::IsTrue (PrintingPage::GetLineTexts ({ { Kind::ParallelCard, 1 }, { Kind::SerialCard, 2 } }, false) ==
                        std::vector<std::wstring> { L"ImageWriter II on the parallel card in slot 1", L"ImageWriter II on the Super Serial Card in slot 2" });
    }


    //  A port opens its row on the Ports tab, and a card its slot on the
    //  Slots tab. With no printer, Port 1 on a //c, or the first turned-on
    //  parallel or Super Serial Card, or slot 1.
    TEST_METHOD (EachLineOpensItsConnectorsRow)
    {
        SettingsPanelState  iic;
        SettingsPanelState  slots;
        SettingsPanelState  bare;
        std::wstring        error;
        HRESULT             hr = S_OK;



        Load (iic,   kApple2c);
        Load (slots, kSlots);
        Load (bare,  kSlots);

        Assert::IsTrue (PrintingPage::GetLinkTarget ({ Kind::SerialPort, 2 },   iic)   == PrinterLinkTarget { true, 1 });
        Assert::IsTrue (PrintingPage::GetLinkTarget ({},                        iic)   == PrinterLinkTarget { true, 0 });
        Assert::IsTrue (PrintingPage::GetLinkTarget ({ Kind::SerialCard, 4 },   slots) == PrinterLinkTarget { false, 4 });
        Assert::IsTrue (PrintingPage::GetLinkTarget ({ Kind::ParallelCard, 5 }, slots) == PrinterLinkTarget { false, 5 });
        Assert::IsTrue (PrintingPage::GetLinkTarget ({},                        slots) == PrinterLinkTarget { false, 4 }, L"the first card that can have the printer");

        hr = bare.SetSlotCard (4, "", error);
        Assert::IsTrue (SUCCEEDED (hr));
        hr = bare.SetSlotCard (5, "", error);
        Assert::IsTrue (SUCCEEDED (hr));
        Assert::IsTrue (PrintingPage::GetLinkTarget ({}, bare) == PrinterLinkTarget { false, 1 }, L"slot 1 with no such card");
    }


    //  With slots and a built-in port, each line opens the tab that has its
    //  connector.
    TEST_METHOD (OnAMachineWithSlotsAndPorts_EachLineOpensItsTab)
    {
        SettingsPanelState  both;



        Load (both, kSlotsAndPort);

        Assert::IsTrue (PrintingPage::GetLinkTarget ({ Kind::SerialPort, 1 },   both) == PrinterLinkTarget { true, 0 });
        Assert::IsTrue (PrintingPage::GetLinkTarget ({ Kind::ParallelCard, 1 }, both) == PrinterLinkTarget { false, 1 });
    }


    //  A click and Enter on a line each call back with its connector, and
    //  the page's controls are enabled with no printer attached.
    TEST_METHOD (APressOnALineCallsBackWithItsConnector)
    {
        SettingsPanelState                  state;
        GlobalUserPrefs                     prefs;
        std::unique_ptr<PrintingPage>       pageOwner = std::make_unique<PrintingPage>();
        PrintingPage                      & page      = *pageOwner;
        DxuiDpiScaler                       scaler;
        std::vector<PrinterConnection>      opened;
        DxuiKeyEvent                        enter     = {};
        HRESULT                             hr        = S_OK;



        Load (state, kSlots);
        page.SetPrefs  (&prefs);
        page.SetState  (&state);
        page.SetOnOpen ([&opened] (const PrinterConnection & connection) { opened.push_back (connection); });
        page.Layout    ({ 0, 0, 800, 600 }, scaler);

        Assert::AreEqual ((size_t) 1, page.GetLineCount());
        Assert::AreEqual (std::wstring (L"No printer is attached. Attach one on the Slots tab."), page.GetLineText (0));
        Assert::IsTrue   (page.GetLine (0).IsVisible() && !page.GetLine (1).IsVisible());
        Assert::IsTrue   (page.GetResolutionDropdown().IsEnabled() && page.GetDotStyleDropdown().IsEnabled());

        page.GetLine (0).Click();
        Assert::IsTrue (opened == std::vector<PrinterConnection> { PrinterConnection() });

        hr = state.SetSerialCardAttachment (4, kpszImageWriterDevice, "");
        Assert::IsTrue (SUCCEEDED (hr));
        hr = state.SetParallelPrinter (5, true);
        Assert::IsTrue (SUCCEEDED (hr));
        page.Sync();

        Assert::AreEqual ((size_t) 2, page.GetLineCount());
        Assert::AreEqual (std::wstring (L"ImageWriter II on the Super Serial Card in slot 4"), page.GetLineText (0));
        Assert::IsTrue   (page.GetLine (1).GetBounds().top > page.GetLine (0).GetBounds().top);

        enter.vk = VK_RETURN;
        page.GetLine (1).OnFocusChanged (true);
        Assert::IsTrue (static_cast<IDxuiControl &> (page.GetLine (1)).OnKey (enter));
        Assert::IsTrue (opened.back() == PrinterConnection { Kind::ParallelCard, 5 });
    }


    //  A mouse press and release on a line's text calls back with its
    //  connector.
    TEST_METHOD (AMouseClickOnALineCallsBackWithItsConnector)
    {
        SettingsPanelState                  state;
        GlobalUserPrefs                     prefs;
        std::unique_ptr<PrintingPage>       pageOwner = std::make_unique<PrintingPage>();
        PrintingPage                      & page      = *pageOwner;
        DxuiDpiScaler                       scaler;
        std::vector<PrinterConnection>      opened;
        DxuiMouseEvent                      ev        = {};
        RECT                                bounds    = {};



        Load (state, kSlots);
        page.SetPrefs  (&prefs);
        page.SetState  (&state);
        page.SetOnOpen ([&opened] (const PrinterConnection & connection) { opened.push_back (connection); });
        page.Layout    ({ 0, 0, 800, 600 }, scaler);

        bounds         = page.GetLine (0).GetBounds();
        ev.positionDip = { bounds.left + 4, (bounds.top + bounds.bottom) / 2 };
        ev.button      = DxuiMouseButton::Left;

        ev.kind = DxuiMouseEventKind::Move;
        static_cast<IDxuiControl &> (page).OnMouse (ev);
        ev.kind = DxuiMouseEventKind::Down;
        static_cast<IDxuiControl &> (page).OnMouse (ev);
        ev.kind = DxuiMouseEventKind::Up;
        static_cast<IDxuiControl &> (page).OnMouse (ev);

        Assert::AreEqual ((size_t) 1, opened.size());
    }


    //  Built on a //e and synced after the state takes a //c's stage, the
    //  page has the //c's printer, and Tab goes through it as it does on a
    //  page built on the //c.
    TEST_METHOD (SyncedAfterAPickShowsThePickedMachinesPrinter)
    {
        SettingsPanelState                  state;
        SettingsPanelState                  iic;
        GlobalUserPrefs                     prefs;
        std::unique_ptr<PrintingPage>       pageOwner = std::make_unique<PrintingPage>();
        PrintingPage                      & page      = *pageOwner;
        std::unique_ptr<PrintingPage>       iicOwner  = std::make_unique<PrintingPage>();
        PrintingPage                      & iicPage   = *iicOwner;
        DxuiDpiScaler                       scaler;
        DxuiFocusManager                    focus;
        DxuiFocusManager                    iicFocus;
        RECT                                actual    = {};
        RECT                                want      = {};



        Load (state, kSlots);
        Load (iic,   kApple2c);
        page.SetPrefs (&prefs);
        page.SetState (&state);
        page.Layout   ({ 0, 0, 800, 600 }, scaler);
        Assert::AreEqual (std::wstring (L"No printer is attached. Attach one on the Slots tab."), page.GetLineText (0));

        state.ImportStage (iic.ExportStage());
        page.Sync();
        page.Layout ({ 0, 0, 800, 600 }, scaler);

        iicPage.SetPrefs (&prefs);
        iicPage.SetState (&iic);
        iicPage.Layout   ({ 0, 0, 800, 600 }, scaler);

        Assert::AreEqual ((size_t) 1, page.GetLineCount());
        Assert::AreEqual (std::wstring (L"ImageWriter II on Port 2"), page.GetLineText (0));

        focus.Attach (&page);
        focus.Rebuild();
        iicFocus.Attach (&iicPage);
        iicFocus.Rebuild();

        Assert::IsTrue   (iicFocus.GetTabOrderCount() > 0);
        Assert::AreEqual (iicFocus.GetTabOrderCount(), focus.GetTabOrderCount());

        for (size_t i = 0; i < focus.GetTabOrderCount(); i++)
        {
            actual = focus.GetTabOrderAt (i)->GetBounds();
            want   = iicFocus.GetTabOrderAt (i)->GetBounds();
            Assert::IsTrue (EqualRect (&actual, &want) != FALSE);
        }
    }
};