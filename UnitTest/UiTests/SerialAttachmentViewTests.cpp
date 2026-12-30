#include "Pch.h"

#include "Ui/Settings/SerialAttachmentView.h"
#include "../Dxui/MockDxuiPainter.h"
#include "../Dxui/MockDxuiTextRenderer.h"
#include "../Dxui/MockDxuiTheme.h"
#include "../SerialTests/FakeHostSerialPorts.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace SerialAttachmentViewTestNs
{
    //  With no CassoLink port: None, ImageWriter II, Loopback, Output file,
    //  Input file, COM
    //  port, TCP, Modem. The CassoLink port, when offered, is before TCP.
    static constexpr int  kFileOutChoice     = 3;
    static constexpr int  kComPortChoice     = 5;
    static constexpr int  kTcpChoice         = 6;
    static constexpr int  kModemChoice       = 7;
    static constexpr int  kCassoLinkChoice   = 6;
    static constexpr int  kTcpAfterCassoLink = 7;
    static constexpr int  kConnectChoice     = 0;
    static constexpr int  kListenChoice      = 1;
    static constexpr int  k9600BaudChoice    = 6;




    ////////////////////////////////////////////////////////////////////////////
    //
    //  ViewRig
    //
    //  A view on a panel, laid out as a page lays it out, only when the view
    //  reports a change, and a list of every change it reports.
    //
    ////////////////////////////////////////////////////////////////////////////

    class ViewRig
    {
    public:
        explicit ViewRig (SerialAttachmentView::Kind kind = SerialAttachmentView::Kind::Card)
            : view (kind, L"Serial connector:")
        {
            view.AdoptInto (panel);
            view.SetSerialPorts (&ports);
            view.SetOnChange        ([this] (const SerialAttachmentChoice & choice) { reported.push_back (choice); Lay(); });
            view.SetOnLayoutChanged ([this] () { Lay(); });
            Lay();
        }

        void  Lay()
        {
            constexpr int  kLabelWidth    = 200;
            constexpr int  kControlsWidth = 260;
            DxuiDpiScaler  scaler;



            view.Layout (0, 0, kLabelWidth, kControlsWidth, { 28, 8, 14, 36 }, scaler);
        }

        static void  Pick (DxuiComboBox & combo, int index)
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

        static void  Flip (DxuiToggle & toggle)
        {
            toggle.SetFocused (true);
            toggle.OnKey      ((WPARAM) VK_SPACE);
        }

        static void  Type (DxuiTextInput & input, const std::wstring & text)
        {
            input.SetFocused (true);
            input.SetText    (L"");

            for (wchar_t ch : text)
            {
                input.OnChar (ch);
            }
        }

        DxuiPanel                            panel;
        FakeHostSerialPorts                  ports;
        SerialAttachmentView                 view;
        std::vector<SerialAttachmentChoice>  reported;
    };




    ////////////////////////////////////////////////////////////////////////////
    //
    //  SerialAttachmentViewTests
    //
    ////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (SerialAttachmentViewTests)
    {
    public:
        TEST_METHOD (ACardListsNoneFirstThenEveryAttachment)
        {
            ViewRig  rig;



            Assert::IsTrue (std::vector<std::string> { "", kpszImageWriterDevice, kpszSerialLoopback, kpszSerialFileOut, kpszSerialFileIn, "com:", "tcp:1977", "modem" }
                            == rig.view.GetDevices());

            rig.view.SetChoice ({ kpszSerialLoopback, "" });
            rig.Lay();
            Assert::AreEqual (2, rig.view.GetAttachDropdown().GetSelectedIndex(), L"the loopback plug");
            Assert::IsFalse (rig.view.GetNoteText().empty(), L"with its note");
        }


        //  The CassoLink port is offered before TCP, and a device of that
        //  port selects it.
        TEST_METHOD (TheCassoLinkPortIsOfferedOnItsOwn)
        {
            ViewRig  rig (SerialAttachmentView::Kind::BuiltInPort);



            rig.view.SetCassoLinkPort (6502);
            Assert::AreEqual (std::string ("tcp:6502"), rig.view.GetDevices()[kCassoLinkChoice]);
            Assert::AreEqual (std::wstring (L"TCP port 6502 on this PC"), rig.view.GetAttachDropdown().GetItems()[kCassoLinkChoice]);

            rig.view.SetChoice ({ "tcp:6502", "" });
            rig.Lay();
            Assert::AreEqual (kCassoLinkChoice, rig.view.GetAttachDropdown().GetSelectedIndex());
            Assert::IsTrue  (rig.view.GetNoteText().find (L"CassoLink") != std::wstring::npos, rig.view.GetNoteText().c_str());
            Assert::IsFalse (rig.view.GetPortInput().IsVisible(), L"the port is fixed");
        }


        //  TCP set to the CassoLink port stays TCP, and its options are visible.
        TEST_METHOD (TcpSetToTheCassoLinkPortStaysTcp)
        {
            ViewRig  rig;



            rig.view.SetCassoLinkPort (6502);
            ViewRig::Pick (rig.view.GetAttachDropdown(), kTcpAfterCassoLink);
            ViewRig::Type (rig.view.GetPortInput(), L"6502");

            Assert::AreEqual (std::string ("tcp:6502"), rig.reported.back().device);
            Assert::AreEqual (kTcpAfterCassoLink, rig.view.GetAttachDropdown().GetSelectedIndex());

            rig.view.SetChoice (rig.reported.back());
            Assert::AreEqual (kTcpAfterCassoLink, rig.view.GetAttachDropdown().GetSelectedIndex(), L"and when the page sets the choice it staged");
        }


        TEST_METHOD (PickingTcpListensOnAPortByDefault)
        {
            ViewRig  rig;



            ViewRig::Pick (rig.view.GetAttachDropdown(), kTcpChoice);
            rig.Lay();

            Assert::AreEqual<size_t> (1, rig.reported.size());
            Assert::AreEqual (std::string ("tcp:1977"), rig.reported.back().device);
            Assert::AreEqual (kListenChoice, rig.view.GetConnectDropdown().GetSelectedIndex());
            Assert::IsFalse (rig.view.GetHostInput().IsVisible());
            Assert::IsTrue  (rig.view.GetPortInput().IsVisible());
            Assert::IsTrue  (rig.view.GetTelnetCheckbox().IsVisible());
            Assert::IsFalse (rig.view.GetComPortDropdown().IsVisible());
            Assert::IsFalse (rig.view.GetListenPortInput().IsVisible());
            Assert::IsFalse (rig.view.GetTelnetCheckbox().IsChecked(), L"TCP passes bytes as they are by default");
        }


        //  A connection with no host isn't staged, since the device would
        //  listen instead.
        TEST_METHOD (AConnectionNeedsAHost)
        {
            ViewRig  rig;



            ViewRig::Pick (rig.view.GetAttachDropdown(), kTcpChoice);
            ViewRig::Pick (rig.view.GetConnectDropdown(), kConnectChoice);

            Assert::AreEqual<size_t> (1, rig.reported.size(), L"no host, not staged");
            Assert::IsTrue (rig.view.GetHostInput().IsVisible(), L"the Host box appears with the pick");
            Assert::IsTrue (rig.view.IsErrorShown());
            Assert::IsTrue (rig.view.GetErrorBounds().bottom > rig.view.GetErrorBounds().top, L"the error is laid out");
            Assert::IsTrue (rig.view.GetErrorControl() == &rig.view.GetHostInput());

            ViewRig::Type (rig.view.GetHostInput(), L"peer.example.org");
            Assert::AreEqual (std::string ("tcp:peer.example.org:1977"), rig.reported.back().device);
            Assert::IsFalse (rig.view.IsErrorShown());

            ViewRig::Type (rig.view.GetPortInput(), L"2323");
            Assert::AreEqual (std::string ("tcp:peer.example.org:2323"), rig.reported.back().device);
        }


        TEST_METHOD (AnInvalidPortIsNotTakenAndShowsTheRule)
        {
            ViewRig  rig;



            ViewRig::Pick (rig.view.GetAttachDropdown(), kTcpChoice);
            ViewRig::Type (rig.view.GetPortInput(), L"70000");

            Assert::AreEqual (std::string ("tcp:7000"), rig.reported.back().device, L"the last port that parsed, typed a character before");
            Assert::IsTrue (rig.view.IsErrorShown());
            Assert::AreEqual (std::wstring (L"Invalid port number\nA port number is from 1 to 65535."), rig.view.GetErrorText());

            ViewRig::Type (rig.view.GetPortInput(), L"23");
            Assert::AreEqual (std::string ("tcp:23"), rig.reported.back().device);
            Assert::IsFalse (rig.view.IsErrorShown());
        }


        //  An edit to another option stages nothing while the port is invalid,
        //  and both are staged once it is corrected.
        TEST_METHOD (AnErrorStaysUntilItsTextIsCorrected)
        {
            ViewRig  rig;
            size_t   staged = 0;



            ViewRig::Pick (rig.view.GetAttachDropdown(), kTcpChoice);
            ViewRig::Type (rig.view.GetPortInput(), L"99999");
            staged = rig.reported.size();

            rig.view.GetTelnetCheckbox().SetFocused (true);
            rig.view.GetTelnetCheckbox().OnKey      ((WPARAM) VK_SPACE);

            Assert::IsTrue (rig.view.GetTelnetCheckbox().IsChecked());
            Assert::IsTrue (rig.view.IsErrorShown(), L"the port is not corrected");
            Assert::AreEqual (staged, rig.reported.size(), L"nothing is staged");
            Assert::IsTrue (rig.view.GetErrorControl() == &rig.view.GetPortInput());

            ViewRig::Type (rig.view.GetPortInput(), L"2323");
            Assert::IsFalse (rig.view.IsErrorShown());
            Assert::IsNull  (rig.view.GetErrorControl());
            Assert::AreEqual (std::string ("tcp:2323?telnet"), rig.reported.back().device);
        }


        //  A sync to the choice already staged doesn't change the text being
        //  corrected, and a sync to another choice replaces it.
        TEST_METHOD (ASyncKeepsTheTextBeingCorrected)
        {
            ViewRig  rig;



            ViewRig::Pick (rig.view.GetAttachDropdown(), kTcpChoice);
            ViewRig::Type (rig.view.GetPortInput(), L"99999");

            rig.view.SyncChoice (rig.view.GetChoice());
            Assert::IsTrue   (rig.view.IsErrorShown());
            Assert::AreEqual (std::wstring (L"99999"), rig.view.GetPortInput().GetText());

            rig.view.SyncChoice ({ "tcp:23", "" });
            Assert::IsFalse  (rig.view.IsErrorShown());
            Assert::AreEqual (std::wstring (L"23"), rig.view.GetPortInput().GetText());
        }


        //  Incoming calls are off until they are allowed. Allowing them uses
        //  port 6400 at every address.
        TEST_METHOD (IncomingCallsAreOffUntilAllowed)
        {
            ViewRig  rig;



            ViewRig::Pick (rig.view.GetAttachDropdown(), kModemChoice);
            rig.Lay();
            Assert::AreEqual (std::string ("modem"), rig.reported.back().device);
            Assert::IsTrue  (rig.view.GetAnswerToggle().IsVisible());
            Assert::IsFalse (rig.view.GetAnswerToggle().IsChecked());
            Assert::IsFalse (rig.view.GetAddressDropdown().IsEnabled(), L"the address is unused until calls are allowed");
            Assert::IsFalse (rig.view.GetListenPortInput().IsEnabled(), L"the port is unused until calls are allowed");
            Assert::IsTrue  (rig.view.GetTelnetCheckbox().IsChecked(), L"the modem uses Telnet by default");

            ViewRig::Flip (rig.view.GetAnswerToggle());
            rig.Lay();
            Assert::AreEqual (std::string ("modem:6400"), rig.reported.back().device);
            Assert::IsTrue (rig.view.GetAddressDropdown().IsEnabled());
            Assert::IsTrue (rig.view.GetListenPortInput().IsEnabled());

            ViewRig::Type (rig.view.GetListenPortInput(), L"6401");
            Assert::AreEqual (std::string ("modem:6401"), rig.reported.back().device);

            rig.view.GetListenPortInput().OnKey (VK_END);

            for (int i = 0; i < 4; i++)
            {
                rig.view.GetListenPortInput().OnKey (VK_BACK);
            }

            Assert::IsTrue (rig.view.IsErrorShown(), L"a port is required while calls are allowed");
            Assert::AreEqual (std::string ("modem:6"), rig.reported.back().device, L"the last port that parsed, one digit before");

            ViewRig::Type (rig.view.GetListenPortInput(), L"6402");
            ViewRig::Flip (rig.view.GetAnswerToggle());
            Assert::AreEqual (std::string ("modem"), rig.reported.back().device);

            ViewRig::Flip (rig.view.GetAnswerToggle());
            Assert::AreEqual (std::string ("modem:6402"), rig.reported.back().device, L"the port typed before is used again");
        }


        //  Every address, this PC only, then each adapter's address. An
        //  address missing from every adapter is listed as not present.
        TEST_METHOD (IncomingCallsArriveAtTheAddressPicked)
        {
            ViewRig  rig;



            rig.view.SetAdapters ([] (std::vector<NetworkAdapter> & outAdapters)
            {
                NetworkAdapter  wifi;
                NetworkAdapter  wired;

                wifi.address  = { 192, 168, 1, 20 };
                wired.address = { 10, 0, 0, 7 };
                outAdapters   = { wifi, wired };
                return S_OK;
            });

            rig.view.SetChoice ({ "modem:6400", "" });
            rig.Lay();
            Assert::IsTrue (std::vector<std::wstring> { L"All addresses (0.0.0.0)", L"Only programs on this PC (127.0.0.1)", L"192.168.1.20", L"10.0.0.7" }
                            == rig.view.GetAddressDropdown().GetItems());
            Assert::AreEqual (0, rig.view.GetAddressDropdown().GetSelectedIndex());

            ViewRig::Pick (rig.view.GetAddressDropdown(), 1);
            Assert::AreEqual (std::string ("modem:127.0.0.1:6400"), rig.reported.back().device);

            ViewRig::Pick (rig.view.GetAddressDropdown(), 2);
            Assert::AreEqual (std::string ("modem:192.168.1.20:6400"), rig.reported.back().device);

            rig.view.SetChoice ({ "modem:172.16.0.9:6400", "" });
            Assert::AreEqual (std::wstring (L"172.16.0.9 (not present)"), rig.view.GetAddressDropdown().GetItems().back());
            Assert::AreEqual (4, rig.view.GetAddressDropdown().GetSelectedIndex());
        }


        TEST_METHOD (TcpListensAtTheAddressPicked)
        {
            ViewRig  rig;



            rig.view.SetChoice ({ "tcp:1977", "" });
            rig.Lay();
            Assert::IsTrue (rig.view.GetAddressDropdown().IsVisible(), L"listening has an IP address row");
            Assert::IsTrue (rig.view.GetAddressDropdown().IsEnabled());
            Assert::AreEqual (0, rig.view.GetAddressDropdown().GetSelectedIndex());

            ViewRig::Pick (rig.view.GetAddressDropdown(), 1);
            Assert::AreEqual (std::string ("tcp:listen:127.0.0.1:1977"), rig.reported.back().device);

            rig.view.SetChoice ({ "tcp:listen:127.0.0.1:1977", "" });
            rig.Lay();
            Assert::AreEqual (1, rig.view.GetAddressDropdown().GetSelectedIndex());

            rig.view.SetChoice ({ "tcp:example.com:23", "" });
            rig.Lay();
            Assert::IsFalse (rig.view.GetAddressDropdown().IsVisible(), L"connecting has no IP address row");
        }


        TEST_METHOD (TheModemNoteHasTheMachinesName)
        {
            ViewRig  rig;



            rig.view.SetMachineName (L"Apple //c");
            ViewRig::Pick (rig.view.GetAttachDropdown(), kModemChoice);
            Assert::IsTrue (rig.view.GetNote().find (L"Programs on the Apple //c can dial out") == 0, rig.view.GetNote().c_str());

            rig.Lay();
            Assert::AreEqual (std::wstring (L"Allow incoming calls"), rig.view.GetAnswerToggle().GetLabel());
        }


        TEST_METHOD (TheComPortListIsReadEachTimeItOpens)
        {
            ViewRig  rig;



            rig.ports.AddPort ("COM3");
            ViewRig::Pick (rig.view.GetAttachDropdown(), kComPortChoice);
            Assert::AreEqual (std::string ("com:COM3"), rig.reported.back().device, L"the first port present is chosen");

            rig.ports.AddPort ("COM5");
            ViewRig::Pick (rig.view.GetComPortDropdown(), 1);

            Assert::AreEqual (std::string ("com:COM5"), rig.reported.back().device, L"a port added after the page opened is listed");
        }


        TEST_METHOD (AComPortWithNoneOnThePcIsNotTaken)
        {
            ViewRig  rig;



            ViewRig::Pick (rig.view.GetAttachDropdown(), kComPortChoice);

            Assert::IsTrue (rig.reported.empty());
            Assert::IsTrue (rig.view.IsErrorShown());
        }


        TEST_METHOD (TheBaudRateIsFixedOrFollowsTheProgram)
        {
            ViewRig  rig;



            rig.ports.AddPort ("COM3");
            ViewRig::Pick (rig.view.GetAttachDropdown(), kComPortChoice);
            rig.Lay();
            Assert::IsTrue (rig.view.GetBaudDropdown().IsVisible());
            Assert::AreEqual (0, rig.view.GetBaudDropdown().GetSelectedIndex(), L"the program sets the rate");

            ViewRig::Pick (rig.view.GetBaudDropdown(), k9600BaudChoice);
            Assert::AreEqual (std::string ("com:COM3@9600"), rig.reported.back().device);

            ViewRig::Pick (rig.view.GetBaudDropdown(), 0);
            Assert::AreEqual (std::string ("com:COM3"), rig.reported.back().device);
        }


        //  A port that isn't present, at a fixed rate, set in the machine's
        //  file, is listed and selected as it is.
        TEST_METHOD (ADeviceTypedIntoTheConfigurationIsKept)
        {
            ViewRig  rig;



            rig.ports.AddPort ("COM3");
            rig.view.SetChoice ({ "com:COM9@9600", "" });

            Assert::AreEqual (kComPortChoice, rig.view.GetAttachDropdown().GetSelectedIndex());
            Assert::AreEqual (1, rig.view.GetComPortDropdown().GetSelectedIndex(), L"COM9 after the ports present");
            Assert::AreEqual (std::wstring (L"COM9 (not present)"), rig.view.GetComPortDropdown().GetItems()[1]);
            Assert::AreEqual (k9600BaudChoice, rig.view.GetBaudDropdown().GetSelectedIndex());
        }


        //  The ImageWriter II is second in the list, after None, on a card
        //  and on a built-in port, and a card's note is its mode.
        TEST_METHOD (ThePrinterIsSecondInTheList)
        {
            constexpr int             kPrinterChoice = 1;
            std::unique_ptr<ViewRig>  rigOwner       = std::make_unique<ViewRig>();   // heap: two rigs overflow the frame (C6262)
            std::unique_ptr<ViewRig>  portOwner      = std::make_unique<ViewRig> (SerialAttachmentView::Kind::BuiltInPort);
            ViewRig                 & rig            = *rigOwner;
            ViewRig                 & port           = *portOwner;
            size_t                    count          = rig.view.GetDevices().size();



            Assert::AreEqual (std::wstring (L"ImageWriter II"), rig.view.GetAttachDropdown().GetItems()[kPrinterChoice]);
            Assert::AreEqual (std::wstring (L"ImageWriter II"), port.view.GetAttachDropdown().GetItems()[kPrinterChoice]);

            ViewRig::Pick (rig.view.GetAttachDropdown(), kPrinterChoice);
            rig.Lay();

            Assert::AreEqual (std::string (kpszImageWriterDevice), rig.reported.back().device);
            Assert::AreEqual (count, rig.view.GetDevices().size(), L"it isn't added a second time");
            Assert::AreEqual (std::wstring (L"The ImageWriter II requires printer mode."), rig.view.GetNoteText());

            port.view.SetChoice ({ kpszImageWriterDevice, "" });
            port.Lay();
            Assert::AreEqual (kPrinterChoice, port.view.GetAttachDropdown().GetSelectedIndex());
            Assert::IsTrue   (port.view.GetNoteText().find (L"printer mode") == std::wstring::npos, L"a built-in port has no mode");
        }


        //  A sentence the page sets for the printer on a built-in port
        //  follows the printer's note, and a card's note doesn't have it.
        TEST_METHOD (APortsPrinterSentenceFollowsThePrintersNote)
        {
            std::unique_ptr<ViewRig>  cardOwner = std::make_unique<ViewRig>();   // heap: two rigs overflow the frame (C6262)
            std::unique_ptr<ViewRig>  portOwner = std::make_unique<ViewRig> (SerialAttachmentView::Kind::BuiltInPort);
            ViewRig                 & card      = *cardOwner;
            ViewRig                 & port      = *portOwner;



            card.view.SetPrinterNote (L"Lines print over each other.");
            port.view.SetPrinterNote (L"Lines print over each other.");

            card.view.SetChoice ({ kpszImageWriterDevice, "" });
            card.Lay();
            port.view.SetChoice ({ kpszImageWriterDevice, "" });
            port.Lay();

            Assert::AreEqual (std::wstring (L"The ImageWriter II requires printer mode."), card.view.GetNoteText());
            Assert::AreEqual (std::wstring (L"What the port sends is printed on the emulated ImageWriter II. Lines print over each other."), port.view.GetNoteText());

            port.view.SetChoice ({ kpszSerialLoopback, "" });
            port.Lay();
            Assert::IsTrue (port.view.GetNoteText().find (L"over each other") == std::wstring::npos, L"another device has its note alone");
        }


        //  A note the page sets for an empty connector is under None while
        //  None is selected.
        TEST_METHOD (AnEmptyConnectorsNoteIsUnderNone)
        {
            ViewRig  rig;



            rig.view.SetEmptyNote (L"The ImageWriter II was disconnected because it requires printer mode.");
            rig.Lay();
            Assert::AreEqual (std::wstring (L"The ImageWriter II was disconnected because it requires printer mode."), rig.view.GetNoteText());

            rig.view.SetChoice ({ kpszSerialLoopback, "" });
            rig.Lay();
            Assert::IsTrue (rig.view.GetNoteText().find (L"disconnected") == std::wstring::npos);

            rig.view.SetChoice ({ "", "" });
            rig.view.SetEmptyNote ({});
            rig.Lay();
            Assert::IsTrue (rig.view.GetNoteText().empty());
        }

        TEST_METHOD (TelnetIsInTheDevice)
        {
            ViewRig  rig;



            ViewRig::Pick (rig.view.GetAttachDropdown(), kModemChoice);
            rig.Lay();
            rig.view.GetTelnetCheckbox().SetFocused (true);
            rig.view.GetTelnetCheckbox().OnKey (VK_SPACE);
            Assert::AreEqual (std::string ("modem?telnet=0"), rig.reported.back().device);

            ViewRig::Pick (rig.view.GetAttachDropdown(), kTcpChoice);
            rig.Lay();
            rig.view.GetTelnetCheckbox().OnKey (VK_SPACE);
            Assert::AreEqual (std::string ("tcp:1977?telnet"), rig.reported.back().device);
        }


        TEST_METHOD (TheTelnetFocusRingIsClearOfTheInfoIcon)
        {
            ViewRig               rig;
            MockDxuiPainter       painter;
            MockDxuiTextRenderer  text;
            MockDxuiTheme         theme;
            RECT                  tip       = {};
            float                 iconLeft  = 0.0f;
            float                 ringRight = 0.0f;



            ViewRig::Pick (rig.view.GetAttachDropdown(), kModemChoice);
            rig.Lay();

            rig.view.GetTelnetCheckbox().SetFocused (true);
            rig.view.GetTelnetCheckbox().Paint (painter, text, theme);

            for (const RecordedPaintCall & call : painter.Calls())
            {
                if (call.kind == RecordedPaintKind::OutlineRoundedRect && call.argb == theme.FocusRing())
                {
                    ringRight = call.x + call.width;
                }
            }

            tip      = rig.view.GetTelnetInfoTip().GetBounds();
            iconLeft = ((float) (tip.left + tip.right) - DxuiInfoTip::kGlyphDip) * 0.5f;

            Assert::IsTrue (ringRight > 0.0f, L"the checkbox has a ring");
            Assert::IsTrue (ringRight < iconLeft, std::format (L"ring ends at {}, icon starts at {}", ringRight, iconLeft).c_str());
        }


        TEST_METHOD (TheOptionsAreKeptWhileAnotherAttachmentIsPicked)
        {
            ViewRig  rig;



            rig.view.SetChoice ({ "tcp:peer.example.org:2323?telnet", "" });
            Assert::AreEqual (kTcpChoice, rig.view.GetAttachDropdown().GetSelectedIndex());

            ViewRig::Pick (rig.view.GetAttachDropdown(), 0);
            Assert::AreEqual (std::string(), rig.reported.back().device);

            ViewRig::Pick (rig.view.GetAttachDropdown(), kTcpChoice);
            Assert::AreEqual (std::string ("tcp:peer.example.org:2323?telnet"), rig.reported.back().device);
        }


        TEST_METHOD (BrowseSetsTheFile)
        {
            ViewRig  rig;
            bool     wasOutput = false;



            rig.view.SetOnBrowse ([&wasOutput] (bool forOutput, std::string & inOutPath)
            {
                wasOutput = forOutput;
                inOutPath = "C:\\log.txt";
                return true;
            });

            ViewRig::Pick (rig.view.GetAttachDropdown(), kFileOutChoice);
            rig.Lay();
            Assert::IsTrue (rig.view.GetBrowseButton().IsVisible());

            rig.view.GetBrowseButton().Click();

            Assert::IsTrue (wasOutput, L"the output file");
            Assert::AreEqual (std::string ("C:\\log.txt"), rig.reported.back().path);
        }


        TEST_METHOD (LeavingAFileAttachmentDropsThePath)
        {
            ViewRig  rig;



            rig.view.SetChoice ({ kpszSerialFileOut, "C:\\log.txt" });
            ViewRig::Pick (rig.view.GetAttachDropdown(), kTcpChoice);

            Assert::AreEqual (std::string(), rig.reported.back().path);
        }


        //  The one-line description: the item's label, and the option that
        //  differs between two such devices.
        TEST_METHOD (TheSummaryIsTheItemAndItsMainOption)
        {
            ViewRig  rig;



            Assert::AreEqual (std::wstring (L"None"), rig.view.GetSummary());

            rig.view.SetChoice ({ kpszSerialLoopback, "" });
            Assert::AreEqual (std::wstring (L"Loopback plug"), rig.view.GetSummary());

            rig.view.SetChoice ({ kpszSerialFileOut, "C:\\Logs\\out.txt" });
            Assert::AreEqual (std::wstring (L"Write output to file out.txt"), rig.view.GetSummary(), L"the file's name without its folder");

            rig.view.SetChoice ({ "com:COM3", "" });
            Assert::AreEqual (std::wstring (L"COM port COM3"), rig.view.GetSummary());

            rig.view.SetChoice ({ "tcp:bbs.example.org:23", "" });
            Assert::AreEqual (std::wstring (L"TCP connection bbs.example.org:23"), rig.view.GetSummary());

            rig.view.SetChoice ({ "tcp:1977", "" });
            Assert::AreEqual (std::wstring (L"TCP connection port 1977"), rig.view.GetSummary());

            rig.view.SetChoice ({ "modem", "" });
            Assert::AreEqual (std::wstring (L"Modem"), rig.view.GetSummary());

            rig.view.SetChoice ({ kpszImageWriterDevice, "" });
            Assert::AreEqual (std::wstring (L"ImageWriter II"), rig.view.GetSummary());
        }

        TEST_METHOD (PortsParse)
        {
            int  port = -1;



            Assert::IsTrue  (SerialAttachmentView::TryParsePort (L"1", false, port));
            Assert::IsTrue  (SerialAttachmentView::TryParsePort (L"65535", false, port));
            Assert::IsFalse (SerialAttachmentView::TryParsePort (L"0", false, port));
            Assert::IsFalse (SerialAttachmentView::TryParsePort (L"65536", false, port));
            Assert::IsFalse (SerialAttachmentView::TryParsePort (L"12a", false, port));
            Assert::IsFalse (SerialAttachmentView::TryParsePort (L"", false, port));
            Assert::IsTrue  (SerialAttachmentView::TryParsePort (L"", true, port));
            Assert::AreEqual (0, port);
        }
    };
}
