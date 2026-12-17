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
        constexpr int                     kCassoLinkChoice = 5;                                   // after None, Loopback, the files and the COM port
        SettingsPanelState                state;
        std::unique_ptr<SerialCardPage>   owned            = std::make_unique<SerialCardPage>();  // on the heap: the page is too big for a test's stack
        SerialCardPage                  & page             = *owned;
        JsonValue                         shipped          = ParseOrFail (kShipped);



        AssertSucceeded (state.LoadFromMachine ("X", shipped, shipped));
        AssertSucceeded (state.SetSerialCardAttachment ("tcp:6502", ""));

        page.SetState (&state);
        page.Rebuild();

        Assert::AreEqual (std::string ("tcp:6502"), page.GetAttachment().GetDevices()[kCassoLinkChoice]);
        Assert::AreEqual (std::wstring (L"TCP port 6502 on this PC"), page.GetAttachDropdown().GetItems()[kCassoLinkChoice]);
        Assert::AreEqual (kCassoLinkChoice, page.GetAttachDropdown().GetSelectedIndex(), L"the staged port is selected");
    }


    //  Another TCP port is a TCP connection, with the port in its box.
    TEST_METHOD (AnotherTcpPortIsATcpConnection)
    {
        constexpr int                     kTcpChoice = 6;
        SettingsPanelState                state;
        std::unique_ptr<SerialCardPage>   owned      = std::make_unique<SerialCardPage>();    // on the heap: the page is too big for a test's stack
        SerialCardPage                  & page       = *owned;
        JsonValue                         shipped    = ParseOrFail (kShipped);



        AssertSucceeded (state.LoadFromMachine ("X", shipped, shipped));
        AssertSucceeded (state.SetSerialCardAttachment ("tcp:6600", ""));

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
        AssertSucceeded (state.SetSerialCardSwitches ("on on on on off off on", "off off off off on on off"));
        AssertSucceeded (state.SetSerialCardAttachment ("serial-loopback", ""));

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
};
