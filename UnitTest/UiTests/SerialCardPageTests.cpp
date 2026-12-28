#include "Pch.h"

#include "Ui/Settings/SerialCardPage.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "Core/JsonParser.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPageTests
//
//  The Serial card page against a staged slot entry.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SerialCardPageTests)
{
public:

    static constexpr const char *  kShipped = R"JSON({
        "$cassoMachineVersion": 1,
        "name": "TestMachine",
        "internalDevices": [ { "type": "keyboard" } ],
        "slots": [ { "slot": 2, "device": "super-serial-card", "firmware": "SSC.rom", "enabled": true } ]
    })JSON";


    static JsonValue ParseOrFail (const char * text)
    {
        JsonValue        value;
        JsonParseError   error;
        HRESULT          hr = JsonParser::Parse (text, value, error);



        AssertSucceeded (hr);
        return value;
    }


    //  A port clash the card's connector causes is a warning on this page,
    //  read again each tick, and gone once the port opens.
    TEST_METHOD (APortTheConnectorHas_IsAWarningUntilItOpens)
    {
        std::unique_ptr<SerialCardPage>    pPage   = std::make_unique<SerialCardPage>();
        SerialCardPage                   & page    = *pPage;
        std::wstring                       problem = L"The Uthernet II cannot listen on TCP port 6502.";



        page.SetListenProblem ([&problem] () { return problem; });

        Assert::IsTrue (page.IsListenShown());
        Assert::IsTrue (page.GetListenText() == problem);

        problem.clear();
        page.SyncListenProblem();

        Assert::IsFalse (page.IsListenShown(), L"the port opened");
    }


    //  The connector offers TCP port 6500 plus the slot for CassoLink, and
    //  a staged device of that port selects it.
    TEST_METHOD (TheConnectorOffersATcpPortForItsSlot)
    {
        constexpr int                     kCassoLinkChoice = 6;                                   // after None, the printer, Loopback, the files and the COM port
        SettingsPanelState                state;
        std::unique_ptr<SerialCardPage>   owned            = std::make_unique<SerialCardPage>();  // on the heap: the page is too big for a test's stack
        SerialCardPage                  & page             = *owned;
        JsonValue                         shipped          = ParseOrFail (kShipped);



        AssertSucceeded (state.LoadFromMachine ("X", shipped, shipped));
        AssertSucceeded (state.SetSerialCardAttachment (2, "tcp:6502", ""));

        page.SetState (&state);
        page.Rebuild();

        Assert::AreEqual (std::string ("tcp:6502"), page.GetAttachment().GetDevices()[kCassoLinkChoice]);
        Assert::AreEqual (std::wstring (L"TCP port 6502 on this PC"), page.GetAttachDropdown().GetItems()[kCassoLinkChoice]);
        Assert::AreEqual (kCassoLinkChoice, page.GetAttachDropdown().GetSelectedIndex(), L"the staged port is selected");
    }


    //  Another TCP port is a TCP connection, with the port in its box.
    TEST_METHOD (AnotherTcpPortIsATcpConnection)
    {
        constexpr int                     kTcpChoice = 7;
        SettingsPanelState                state;
        std::unique_ptr<SerialCardPage>   owned      = std::make_unique<SerialCardPage>();    // on the heap: the page is too big for a test's stack
        SerialCardPage                  & page       = *owned;
        JsonValue                         shipped    = ParseOrFail (kShipped);



        AssertSucceeded (state.LoadFromMachine ("X", shipped, shipped));
        AssertSucceeded (state.SetSerialCardAttachment (2, "tcp:6600", ""));

        page.SetState (&state);
        page.Rebuild();

        Assert::AreEqual (kTcpChoice, page.GetAttachDropdown().GetSelectedIndex());
        Assert::AreEqual (std::wstring (L"6600"), page.GetAttachment().GetPortInput().GetText());
    }


    //  Restore defaults stages the switches as the card ships and nothing on
    //  the connector, and the drop-downs follow.
    TEST_METHOD (RestoreDefaultsStagesTheShippedSwitchesAndNoConnector)
    {
        SettingsPanelState                 state;
        std::unique_ptr<SerialCardPage>    pPage    = std::make_unique<SerialCardPage>();
        SerialCardPage                   & page     = *pPage;
        JsonValue                          shipped  = ParseOrFail (kShipped);
        SscSwitches                        defaults = SscSwitches::MakeDefault();
        int                                index    = -1;



        AssertSucceeded (state.LoadFromMachine ("X", shipped, shipped));
        AssertSucceeded (state.SetSerialCardSwitches (2, "on on on on off off on", "off off off off on on off"));
        AssertSucceeded (state.SetSerialCardAttachment (2, "serial-loopback", ""));

        page.SetState (&state);
        page.GetRestoreButton().Click();

        index = state.FindSerialCard();
        Assert::IsTrue (index >= 0);

        const HardwareEntry &  entry = state.GetHardware()[static_cast<size_t> (index)];

        Assert::AreEqual (defaults.GetBankText (SscBank::Sw1), entry.switchesSw1, L"SW1 as shipped");
        Assert::AreEqual (defaults.GetBankText (SscBank::Sw2), entry.switchesSw2, L"SW2 as shipped");
        Assert::IsTrue   (entry.ports.empty() || entry.ports.front().empty(), L"nothing on the connector");
        Assert::AreEqual (0, page.GetAttachDropdown().GetSelectedIndex(), L"the connector drop-down is at None");
        Assert::AreEqual (SscSettingsModel::GetChoiceIndex (SscSetting::Mode, defaults), page.GetRowDropdown (0).GetSelectedIndex(),
                          L"the mode drop-down follows");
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


    //  The ImageWriter II picked for the connector sets the mode row to
    //  printer mode. A change to another mode empties the connector, and the
    //  reason is in the note under it until another device is picked.
    TEST_METHOD (ThePrinterSetsPrinterMode_AndAnotherModeDisconnectsIt)
    {
        constexpr int                      kPrinterChoice  = 1;
        constexpr int                      kLoopbackChoice = 2;
        SettingsPanelState                 state;
        std::unique_ptr<SerialCardPage>    pPage           = std::make_unique<SerialCardPage>();
        SerialCardPage                   & page            = *pPage;
        JsonValue                          shipped         = ParseOrFail (kShipped);
        SscSwitches                        defaults        = SscSwitches::MakeDefault();
        SscSwitches                        printer         = defaults;
        int                                commMode        = SscSettingsModel::GetChoiceIndex (SscSetting::Mode, defaults);



        printer.SetOn (SscBank::Sw1, 5, false);
        printer.SetOn (SscBank::Sw1, 6, true);

        AssertSucceeded (state.LoadFromMachine ("X", shipped, shipped));
        page.SetState (&state);

        Pick (page.GetAttachDropdown(), kPrinterChoice);

        Assert::AreEqual (std::string (kpszImageWriterDevice), state.GetSerialAttachment (SerialPortId::Card, 2).device);
        Assert::AreEqual (SscSettingsModel::GetChoiceIndex (SscSetting::Mode, printer), page.GetRowDropdown (0).GetSelectedIndex(), L"the mode row follows");
        Assert::AreEqual (std::wstring (L"The ImageWriter II requires printer mode."), page.GetAttachment().GetNote());

        Pick (page.GetRowDropdown (0), commMode);

        Assert::AreEqual (std::string(), state.GetSerialAttachment (SerialPortId::Card, 2).device, L"the connector is emptied");
        Assert::AreEqual (0, page.GetAttachDropdown().GetSelectedIndex(), L"the connector drop-down is at None");
        Assert::AreEqual (std::wstring (L"The ImageWriter II was disconnected because it requires printer mode."), page.GetAttachment().GetNote());

        Pick (page.GetAttachDropdown(), kLoopbackChoice);
        Pick (page.GetAttachDropdown(), 0);

        Assert::IsTrue (page.GetAttachment().GetNote().empty(), L"the note is gone after another pick");
    }


    //  Another device picked in the printer's place restores the mode the
    //  card had before.
    TEST_METHOD (AnotherDeviceInThePrintersPlaceRestoresTheMode)
    {
        constexpr int                      kPrinterChoice  = 1;
        constexpr int                      kLoopbackChoice = 2;
        SettingsPanelState                 state;
        std::unique_ptr<SerialCardPage>    pPage           = std::make_unique<SerialCardPage>();
        SerialCardPage                   & page            = *pPage;
        JsonValue                          shipped         = ParseOrFail (kShipped);
        int                                before          = 0;



        AssertSucceeded (state.LoadFromMachine ("X", shipped, shipped));
        page.SetState (&state);
        before = page.GetRowDropdown (0).GetSelectedIndex();

        Pick (page.GetAttachDropdown(), kPrinterChoice);
        Assert::IsTrue (page.GetRowDropdown (0).GetSelectedIndex() != before);

        Pick (page.GetAttachDropdown(), kLoopbackChoice);
        Assert::AreEqual (before, page.GetRowDropdown (0).GetSelectedIndex(), L"the mode row is back");
        Assert::AreEqual (std::string (kpszSerialLoopback), state.GetSerialAttachment (SerialPortId::Card, 2).device);
    }


    //  A sync after a switch is flipped doesn't discard a connection with no
    //  host yet. Restore defaults discards it.
    TEST_METHOD (AnErrorIsKeptUntilTheDefaultsAreRestored)
    {
        constexpr int                      kTcpChoice     = 7;   // after None, the printer, Loopback, the files, the COM port, and the CassoLink port
        constexpr int                      kConnectChoice = 0;
        SettingsPanelState                 state;
        std::unique_ptr<SerialCardPage>    pPage          = std::make_unique<SerialCardPage>();
        SerialCardPage                   & page           = *pPage;
        JsonValue                          shipped        = ParseOrFail (kShipped);



        AssertSucceeded (state.LoadFromMachine ("X", shipped, shipped));
        page.SetState (&state);

        Pick (page.GetAttachDropdown(), kTcpChoice);
        Pick (page.GetAttachment().GetConnectDropdown(), kConnectChoice);
        Assert::IsTrue (page.GetAttachment().IsErrorShown());

        page.Rebuild();
        Assert::IsTrue   (page.GetAttachment().IsErrorShown(), L"after a sync");
        Assert::AreEqual (kConnectChoice, page.GetAttachment().GetConnectDropdown().GetSelectedIndex());

        page.GetRestoreButton().Click();
        Assert::IsFalse  (page.GetAttachment().IsErrorShown());
        Assert::AreEqual (0, page.GetAttachDropdown().GetSelectedIndex());
    }


    //  The Slots page sets the selected card's columns on the page, and sizes
    //  its panel for the page's tallest layout, which is one size.
    TEST_METHOD (TheNoteWidthIsTheSameForAnyColumnsAndMode)
    {
        constexpr int                      kWidePx     = 2000;
        constexpr int                      kLastMode   = 3;
        SettingsPanelState                 state;
        std::unique_ptr<SerialCardPage>    pPage       = std::make_unique<SerialCardPage>();
        SerialCardPage                   & page        = *pPage;
        JsonValue                          shipped     = ParseOrFail (kShipped);
        DxuiDpiScaler                      scaler;
        int                                widthPx     = 0;



        AssertSucceeded (state.LoadFromMachine ("X", shipped, shipped));
        page.SetState (&state);
        page.GetLargestMinWidthPx (scaler);
        widthPx = page.GetNoteWidthPx (scaler, kWidePx);
        Assert::IsTrue (widthPx > 0 && widthPx < kWidePx);

        page.SetColumnsPx (40, 90);
        page.GetLargestMinWidthPx (scaler);
        Assert::AreEqual (widthPx, page.GetNoteWidthPx (scaler, kWidePx), L"another card's columns");

        Pick (page.GetRowDropdown (0), kLastMode);
        page.GetLargestMinWidthPx (scaler);
        Assert::AreEqual (widthPx, page.GetNoteWidthPx (scaler, kWidePx), L"another mode");
    }


    //  With two cards, the page edits the one in its slot.
    TEST_METHOD (ThePageEditsTheCardInItsSlot)
    {
        constexpr int                      kLoopbackChoice = 2;
        SettingsPanelState                 state;
        std::unique_ptr<SerialCardPage>    pPage           = std::make_unique<SerialCardPage>();
        SerialCardPage                   & page            = *pPage;
        JsonValue                          two    = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 1,
            "name": "TestMachine",
            "internalDevices": [ { "type": "keyboard" } ],
            "slots": [ { "slot": 2, "device": "super-serial-card", "firmware": "SSC.rom", "enabled": true },
                       { "slot": 4, "device": "super-serial-card", "firmware": "SSC.rom", "enabled": true,
                         "ports": [ "modem" ] } ]
        })JSON");



        AssertSucceeded (state.LoadFromMachine ("X", two, two));
        page.SetSlot (4);
        page.SetState (&state);

        Assert::AreEqual (std::string ("modem"), page.GetAttachment().GetChoice().device, L"the second card's device");

        Pick (page.GetAttachDropdown(), kLoopbackChoice);
        page.GetRestoreButton().Click();

        Assert::AreEqual (std::string(), state.GetSerialAttachment (SerialPortId::Card, 4).device, L"the second card is the one restored");
        Assert::AreEqual (std::string(), state.GetSerialAttachment (SerialPortId::Card, 2).device);
        Assert::IsTrue   (state.GetHardware()[(size_t) state.FindSerialCard (2)].switchesSw1.empty(), L"the first card's switches are as read");
    }
};
