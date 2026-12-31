#include "Pch.h"

#include "Ui/Settings/PortsPage.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "Core/JsonParser.h"
#include "Core/TextEncoding.h"
#include "../SerialTests/FakeHostSerialPorts.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace PortsPageTestNs
{
    //  None, ImageWriter II, Loopback, Output file, Input file, COM port, the CassoLink port,
    //  TCP, Modem.
    static constexpr int  kComPortChoice = 5;
    static constexpr int  kTcpChoice     = 7;
    static constexpr int  kModemChoice   = 8;

    static constexpr const char *  kApple2cJson = R"JSON({
        "$cassoMachineVersion": 1,
        "name": "Apple2c",
        "internalDevices": [ { "type": "keyboard" } ],
        "ports": [
            { "name": "disk",     "device": "" },
            { "name": "serial1",  "device": "" },
            { "name": "serial2",  "device": "serial-tcp", "host": "peer.example.org" },
            { "name": "joystick", "device": "" }
        ]
    })JSON";




    ////////////////////////////////////////////////////////////////////////////
    //
    //  PortsPageTests
    //
    //  Machine configuration > Ports on a //c: a row for each built-in port with its
    //  device as text, and the selected port's device in the panel, staged
    //  as the user picks it.
    //
    ////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (PortsPageTests)
    {
    public:
        static void Load (SettingsPanelState & state)
        {
            JsonValue       json;
            JsonParseError  error;
            HRESULT         hr    = S_OK;



            hr = JsonParser::Parse (kApple2cJson, json, error);
            Assert::IsTrue (SUCCEEDED (hr));

            hr = state.LoadFromMachine ("Apple2c", json, json);
            Assert::IsTrue (SUCCEEDED (hr));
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


        TEST_METHOD (EachPortShowsItsStagedAttachment)
        {
            SettingsPanelState                  state;
            std::unique_ptr<PortsPage>          pageOwner = std::make_unique<PortsPage>();   // heap: the page overflows the frame (C6262)
            PortsPage                         & page      = *pageOwner;



            Load (state);
            page.SetState (&state);

            Assert::AreEqual (0, page.GetPort (SerialPortId::Port1).GetAttachDropdown().GetSelectedIndex(), L"port 1 has nothing on it");
            Assert::AreEqual (kTcpChoice, page.GetPort (SerialPortId::Port2).GetAttachDropdown().GetSelectedIndex(), L"port 2 has a TCP connection");
            Assert::AreEqual (std::string ("tcp:peer.example.org:1977"), page.GetPort (SerialPortId::Port2).GetChoice().device, L"the legacy keys are read as a device");
        }


        TEST_METHOD (APickIsStagedForItsPort)
        {
            SettingsPanelState                  state;
            std::unique_ptr<PortsPage>          pageOwner = std::make_unique<PortsPage>();   // heap: the page overflows the frame (C6262)
            PortsPage                         & page      = *pageOwner;
            DxuiComboBox                      * combo     = nullptr;



            Load (state);
            page.SetState (&state);

            combo = &page.GetPort (SerialPortId::Port1).GetAttachDropdown();
            combo->Open();

            while (combo->GetHighlightIndex() < kModemChoice)
            {
                combo->HandleKey (VK_DOWN);
            }

            combo->HandleKey (VK_RETURN);

            Assert::AreEqual (std::string ("modem"),                     state.GetSerialAttachment (SerialPortId::Port1).device);
            Assert::AreEqual (std::string ("tcp:peer.example.org:1977"), state.GetSerialAttachment (SerialPortId::Port2).device, L"the other port is left alone");
            Assert::IsFalse  (state.RequiresReset(), L"a serial change is made live");
        }


        //  Every device on either port lays out with its visible controls
        //  inside the panel, to the right of the rows, and none over another.
        TEST_METHOD (EveryDeviceLaysOutInThePanelWithoutOverlap)
        {
            constexpr int                       kWidth    = 900;
            constexpr int                       kHeight   = 600;
            SettingsPanelState                  state;
            std::unique_ptr<PortsPage>          pageOwner = std::make_unique<PortsPage>();   // heap: the page overflows the frame (C6262)
            PortsPage                         & page      = *pageOwner;
            DxuiDpiScaler                       scaler;
            RECT                                rect      = { 0, 0, kWidth, kHeight };
            size_t                              choice    = 0;



            Load (state);
            page.SetState (&state);

            for (choice = 0; choice < page.GetPort (SerialPortId::Port1).GetDevices().size(); choice++)
            {
                std::string  device = page.GetPort (SerialPortId::Port1).GetDevices()[choice];

                state.SetSerialAttachment (SerialPortId::Port1, { device, "C:\\file.txt" });
                state.SetSerialAttachment (SerialPortId::Port2, { device, "C:\\file.txt" });
                page.Rebuild();

                for (int row = 0; row < PortsPage::kSerialRowCount; row++)
                {
                    SerialAttachmentView        & view  = page.GetPort ((row == PortsPage::kPort1Row) ? SerialPortId::Port1 : SerialPortId::Port2);
                    std::vector<IDxuiControl *>   shown;
                    RECT                          panel = {};

                    page.SelectRow (row);
                    page.Layout (rect, scaler);
                    panel = page.GetPanelRect();

                    Assert::IsTrue (page.IsRowDetailVisible (row) && !page.IsRowDetailVisible (1 - row), L"only the selected row's options are in the panel");
                    Assert::IsTrue (panel.left >= page.GetRowValue (row).GetBounds().right && panel.right <= kWidth && panel.bottom <= kHeight, L"the panel is right of the rows and inside the page");

                    for (IDxuiControl * control : std::initializer_list<IDxuiControl *> { &view.GetAttachDropdown(), &view.GetComPortDropdown(), &view.GetBaudDropdown(), &view.GetConnectDropdown(),
                                                                                         &view.GetHostInput(), &view.GetPortInput(), &view.GetAnswerToggle(), &view.GetAddressDropdown(), &view.GetListenPortInput(),
                                                                                         &view.GetTelnetCheckbox(), &view.GetBrowseButton() })
                    {
                        if (control->IsVisible())
                        {
                            shown.push_back (control);
                        }
                    }

                    for (size_t i = 0; i < shown.size(); i++)
                    {
                        RECT  a = shown[i]->GetBounds();

                        Assert::IsTrue (a.left >= panel.left && a.right <= panel.right && a.top >= panel.top && a.bottom <= panel.bottom && a.right > a.left && a.bottom > a.top,
                                        TextEncoding::NarrowToWide ("inside the panel for " + device).c_str());

                        for (size_t j = i + 1; j < shown.size(); j++)
                        {
                            RECT  b       = shown[j]->GetBounds();
                            bool  isApart = a.right <= b.left || b.right <= a.left || a.bottom <= b.top || b.bottom <= a.top;

                            Assert::IsTrue (isApart, TextEncoding::NarrowToWide ("no overlap for " + device).c_str());
                        }
                    }
                }
            }
        }


        //  Each row has its port's label and its device as text.
        TEST_METHOD (EachRowHasItsLabelAndItsDeviceAsText)
        {
            SettingsPanelState                  state;
            std::unique_ptr<PortsPage>          pageOwner = std::make_unique<PortsPage>();   // heap: the page overflows the frame (C6262)
            PortsPage                         & page      = *pageOwner;



            Load (state);
            page.SetState (&state);

            Assert::AreEqual (std::wstring (L"Port 1 (Printer):"), page.GetRowLabel (PortsPage::kPort1Row));
            Assert::AreEqual (std::wstring (L"Port 2 (Modem):"),   page.GetRowLabel (PortsPage::kPort2Row));
            Assert::AreEqual (std::wstring (L"None"),              page.GetRowValue (PortsPage::kPort1Row).GetText(), L"an empty port");
            Assert::AreEqual (std::wstring (L"TCP connection peer.example.org:1977"), page.GetRowValue (PortsPage::kPort2Row).GetText());

            state.SetSerialAttachment (SerialPortId::Port1, { "serial-loopback", "" });
            state.SetSerialAttachment (SerialPortId::Port2, { "modem", "" });
            page.Rebuild();

            Assert::AreEqual (std::wstring (L"Loopback plug"), page.GetRowValue (PortsPage::kPort1Row).GetText());
            Assert::AreEqual (std::wstring (L"Modem"),         page.GetRowValue (PortsPage::kPort2Row).GetText());
        }


        //  A device picked in the panel changes its row's text and no other.
        TEST_METHOD (APickChangesItsRowsText)
        {
            SettingsPanelState                  state;
            std::unique_ptr<PortsPage>          pageOwner = std::make_unique<PortsPage>();   // heap: the page overflows the frame (C6262)
            PortsPage                         & page      = *pageOwner;
            DxuiComboBox                      * combo     = nullptr;



            Load (state);
            page.SetState (&state);
            page.SelectRow (PortsPage::kPort2Row);

            combo = &page.GetPort (SerialPortId::Port2).GetAttachDropdown();
            combo->Open();

            while (combo->GetHighlightIndex() > 0)
            {
                combo->HandleKey (VK_UP);
            }

            combo->HandleKey (VK_RETURN);

            Assert::AreEqual (std::wstring (L"None"), page.GetRowValue (PortsPage::kPort2Row).GetText());
            Assert::AreEqual (std::wstring (L"None"), page.GetRowValue (PortsPage::kPort1Row).GetText(), L"port 1 is as it was");
            Assert::AreEqual (std::string (""),       state.GetSerialAttachment (SerialPortId::Port2).device);
        }


        //  A port's TCP options stay set while the other port is selected.
        TEST_METHOD (APortsOptionsStaySetWhileTheOtherIsSelected)
        {
            SettingsPanelState                  state;
            std::unique_ptr<PortsPage>          pageOwner = std::make_unique<PortsPage>();   // heap: the page overflows the frame (C6262)
            PortsPage                         & page      = *pageOwner;



            Load (state);
            page.SetState (&state);
            page.SelectRow (PortsPage::kPort2Row);
            page.SelectRow (PortsPage::kPort1Row);
            page.SelectRow (PortsPage::kPort2Row);

            Assert::AreEqual (std::wstring (L"peer.example.org"), page.GetPort (SerialPortId::Port2).GetHostInput().GetText());
            Assert::AreEqual (std::string ("tcp:peer.example.org:1977"), state.GetSerialAttachment (SerialPortId::Port2).device);
        }


        //  Both ports list the same devices in the same order, except for the
        //  TCP port each offers for CassoLink.
        TEST_METHOD (BothPortsListTheSameDevices)
        {
            SettingsPanelState                  state;
            std::unique_ptr<PortsPage>          pageOwner = std::make_unique<PortsPage>();   // heap: the page overflows the frame (C6262)
            PortsPage                         & page      = *pageOwner;
            std::vector<std::wstring>           port1;
            std::vector<std::wstring>           port2;
            size_t                              i         = 0;



            Load (state);
            state.SetSerialAttachment (SerialPortId::Port2, { "", "" });
            page.SetState (&state);

            port1 = page.GetPort (SerialPortId::Port1).GetAttachDropdown().GetItems();
            port2 = page.GetPort (SerialPortId::Port2).GetAttachDropdown().GetItems();

            Assert::AreEqual (port1.size(), port2.size());

            for (i = 0; i < port1.size(); i++)
            {
                bool  isCassoLink = port1[i] == L"TCP port 6501 on this PC";

                Assert::AreEqual (isCassoLink ? std::wstring (L"TCP port 6502 on this PC") : port1[i], port2[i]);
            }
        }


        //  Up and Down on a row's text select the row above or below and move
        //  the focus to it; taking the focus selects a row.
        TEST_METHOD (UpAndDownMoveBetweenTheRows)
        {
            SettingsPanelState                  state;
            std::unique_ptr<PortsPage>          pageOwner = std::make_unique<PortsPage>();   // heap: the page overflows the frame (C6262)
            PortsPage                         & page      = *pageOwner;
            IDxuiControl                      * focused   = nullptr;
            int                                 refreshes = 0;
            DxuiKeyEvent                        down;
            DxuiKeyEvent                        up;



            down.vk = VK_DOWN;
            up.vk   = VK_UP;

            Load (state);
            page.SetState (&state);
            page.SetOnFocusRequest  ([&focused] (IDxuiControl * control) { focused = control; });
            page.SetOnLayoutChanged ([&refreshes] () { refreshes++; });

            Assert::IsTrue (page.GetRowValue (PortsPage::kPort1Row).IsFocusable());
            Assert::IsTrue (static_cast<IDxuiControl &> (page.GetRowValue (PortsPage::kPort1Row)).OnKey (down));
            Assert::AreEqual ((int) PortsPage::kPort2Row, page.GetSelectedRow());
            Assert::IsTrue (focused == &page.GetRowValue (PortsPage::kPort2Row));
            Assert::AreEqual (1, refreshes, L"the tab order is refreshed for the new selection");

            Assert::IsTrue (static_cast<IDxuiControl &> (page.GetRowValue (PortsPage::kPort2Row)).OnKey (down));
            Assert::AreEqual ((int) PortsPage::kDiskRow, page.GetSelectedRow());

            Assert::IsTrue (static_cast<IDxuiControl &> (page.GetRowValue (PortsPage::kDiskRow)).OnKey (down), L"Down on the last row is taken");
            Assert::AreEqual ((int) PortsPage::kDiskRow, page.GetSelectedRow());

            Assert::IsTrue (static_cast<IDxuiControl &> (page.GetRowValue (PortsPage::kDiskRow)).OnKey (up));
            Assert::AreEqual ((int) PortsPage::kPort2Row, page.GetSelectedRow());

            Assert::IsTrue (static_cast<IDxuiControl &> (page.GetRowValue (PortsPage::kPort2Row)).OnKey (up));
            Assert::AreEqual ((int) PortsPage::kPort1Row, page.GetSelectedRow());

            page.GetRowValue (PortsPage::kPort2Row).OnFocusChanged (true);
            Assert::AreEqual ((int) PortsPage::kPort2Row, page.GetSelectedRow(), L"Tab onto a row selects it");
        }

        //  Tab goes from a row to the controls in its panel, then to the next
        //  row. The controls of a row that isn't selected are not tab stops.
        TEST_METHOD (TabGoesThroughTheSelectedRowsPanelRightAfterTheRow)
        {
            constexpr int                       kWidth    = 900;
            constexpr int                       kHeight   = 600;
            SettingsPanelState                  state;
            std::unique_ptr<PortsPage>          pageOwner = std::make_unique<PortsPage>();   // heap: the page overflows the frame (C6262)
            PortsPage                         & page      = *pageOwner;
            DxuiFocusManager                    focus;
            DxuiDpiScaler                       scaler;
            RECT                                rect      = { 0, 0, kWidth, kHeight };
            SerialAttachmentView              * port1     = nullptr;
            SerialAttachmentView              * port2     = nullptr;
            size_t                              last      = 0;



            Load (state);
            page.SetState (&state);
            page.Layout (rect, scaler);

            port1 = &page.GetPort (SerialPortId::Port1);
            port2 = &page.GetPort (SerialPortId::Port2);

            focus.Attach (&page);
            focus.Rebuild();

            Assert::AreEqual ((size_t) 4, focus.GetTabOrderCount(), L"port 1's row, its device, port 2's row, and the disk port's row");
            Assert::IsTrue (focus.GetTabOrderAt (0) == &page.GetRowValue (PortsPage::kPort1Row));
            Assert::IsTrue (focus.GetTabOrderAt (1) == &port1->GetAttachDropdown());
            Assert::IsTrue (focus.GetTabOrderAt (2) == &page.GetRowValue (PortsPage::kPort2Row));
            Assert::IsTrue (focus.GetTabOrderAt (3) == &page.GetRowValue (PortsPage::kDiskRow));

            page.SelectRow (PortsPage::kPort2Row);
            focus.Rebuild();
            last = focus.GetTabOrderCount() - 1;

            Assert::IsTrue (focus.GetTabOrderAt (0) == &page.GetRowValue (PortsPage::kPort1Row));
            Assert::IsTrue (focus.GetTabOrderAt (1) == &page.GetRowValue (PortsPage::kPort2Row));
            Assert::IsTrue (focus.GetTabOrderAt (2) == &port2->GetAttachDropdown(), L"port 2's device follows its row");
            Assert::IsTrue (focus.GetTabOrderAt (last) == &page.GetRowValue (PortsPage::kDiskRow), L"the disk port's row is the last stop");
            Assert::IsTrue (focus.GetTabOrderAt (last - 1) == &port2->GetTelnetInfoTip() || focus.GetTabOrderAt (last - 1) == &port2->GetTelnetCheckbox(), L"port 2's TCP options are before it");

            for (size_t i = 0; i <= last; i++)
            {
                Assert::IsTrue (focus.GetTabOrderAt (i) != &port1->GetAttachDropdown(), L"port 1's device is not a stop while port 2 is selected");
            }
        }

        //  For every device on either port, Tab goes from the row through
        //  each visible option and on to the next row (or off the page), and
        //  Shift+Tab goes back the same way.
        TEST_METHOD (TabAndShiftTabGoThroughEveryDevicesOptions)
        {
            constexpr int                       kWidth    = 900;
            constexpr int                       kHeight   = 700;
            SettingsPanelState                  state;
            std::unique_ptr<PortsPage>          pageOwner = std::make_unique<PortsPage>();   // heap: the page overflows the frame (C6262)
            PortsPage                         & page      = *pageOwner;
            DxuiFocusManager                    focus;
            DxuiDpiScaler                       scaler;
            RECT                                rect      = { 0, 0, kWidth, kHeight };
            HRESULT                             hr        = S_OK;



            Load (state);
            page.SetState (&state);
            page.Layout (rect, scaler);
            focus.Attach (&page);

            for (int row = 0; row < PortsPage::kSerialRowCount; row++)
            {
                SerialPortId            port    = (row == PortsPage::kPort1Row) ? SerialPortId::Port1 : SerialPortId::Port2;
                SerialAttachmentView  & view    = page.GetPort (port);
                size_t                  devices = view.GetDevices().size();

                for (size_t device = 0; device < devices; device++)
                {
                    std::vector<IDxuiControl *>  forward;
                    std::vector<IDxuiControl *>  back;
                    std::wstring                 where = std::format (L"row {}, device {}", row, device);

                    hr = state.SetSerialAttachment (port, { view.GetDevices()[device], "" });
                    Assert::IsTrue (SUCCEEDED (hr), where.c_str());

                    page.Rebuild();
                    page.FocusRow (row);
                    focus.Rebuild();
                    focus.SetFocused (&page.GetRowValue (row));

                    forward.push_back (focus.GetFocusedControl());

                    while (focus.HandleKey (DxuiFocusKey::Tab) && forward.size() < focus.GetTabOrderCount() &&
                           focus.GetFocusedControl() != &page.GetRowValue (row + 1) && focus.GetFocusedControl() != forward.front())
                    {
                        forward.push_back (focus.GetFocusedControl());
                    }

                    Assert::IsTrue (forward.size() >= 2, where.c_str());
                    Assert::IsTrue (forward[1] == &view.GetAttachDropdown(), (where + L": the device follows its row").c_str());

                    for (IDxuiControl * stop : forward)
                    {
                        Assert::IsTrue (stop->IsVisible(), (where + L": every stop is visible").c_str());
                    }

                    focus.SetFocused (forward.back());
                    back.push_back (forward.back());

                    while (back.size() < forward.size() && focus.HandleKey (DxuiFocusKey::ShiftTab))
                    {
                        back.push_back (focus.GetFocusedControl());
                    }

                    std::reverse (back.begin(), back.end());
                    Assert::IsTrue (back == forward, (where + L": Shift+Tab goes back the same way").c_str());
                }

                hr = state.SetSerialAttachment (port, {});
                Assert::IsTrue (SUCCEEDED (hr));
            }
        }


        //  After a device is picked from the keyboard, the focus is on the
        //  device dropdown, with the new options laid out after it.
        TEST_METHOD (TheFocusStaysOnTheDeviceAfterAPick)
        {
            constexpr int                       kWidth    = 900;
            constexpr int                       kHeight   = 700;
            SettingsPanelState                  state;
            std::unique_ptr<PortsPage>          pageOwner = std::make_unique<PortsPage>();   // heap: the page overflows the frame (C6262)
            PortsPage                         & page      = *pageOwner;
            DxuiFocusManager                    focus;
            DxuiDpiScaler                       scaler;
            RECT                                rect      = { 0, 0, kWidth, kHeight };
            DxuiComboBox                      * combo     = nullptr;



            Load (state);
            page.SetState (&state);
            page.Layout (rect, scaler);
            focus.Attach (&page);
            page.SetOnLayoutChanged ([&focus] () { focus.Rebuild(); });
            focus.Rebuild();

            combo = &page.GetPort (SerialPortId::Port1).GetAttachDropdown();
            focus.SetFocused (combo);

            combo->Open();

            while (combo->GetHighlightIndex() < kTcpChoice)
            {
                combo->HandleKey (VK_DOWN);
            }

            combo->HandleKey (VK_RETURN);

            Assert::IsTrue (focus.GetFocusedControl() == combo);
            Assert::IsTrue (focus.HandleKey (DxuiFocusKey::Tab));
            Assert::IsTrue (focus.GetFocusedControl() != &page.GetRowValue (PortsPage::kPort2Row), L"Tab goes to the TCP options first");
        }

        //  "Connect to a host" with no host stages nothing, and the page is
        //  laid out with the Host box. Moving to the error selects the port's
        //  row and focuses the box.
        TEST_METHOD (AnErrorIsLaidOutAndFocused)
        {
            constexpr int                       kWidth         = 900;
            constexpr int                       kHeight        = 700;
            constexpr int                       kConnectChoice = 0;
            SettingsPanelState                  state;
            std::unique_ptr<PortsPage>          pageOwner      = std::make_unique<PortsPage>();   // heap: the page overflows the frame (C6262)
            PortsPage                         & page           = *pageOwner;
            SerialAttachmentView              & view           = page.GetPort (SerialPortId::Port1);
            IDxuiControl                      * focused        = nullptr;
            DxuiDpiScaler                       scaler;
            RECT                                rect           = { 0, 0, kWidth, kHeight };
            int                                 layouts        = 0;



            Load (state);
            page.SetState (&state);
            page.Layout (rect, scaler);
            page.SetOnFocusRequest ([&focused] (IDxuiControl * control) { focused = control; });

            Pick (view.GetAttachDropdown(), kTcpChoice);
            Assert::IsFalse (page.HasError());

            page.SetOnLayoutChanged ([&layouts] () { layouts++; });
            Pick (view.GetConnectDropdown(), kConnectChoice);

            Assert::IsTrue (page.HasError());
            Assert::IsTrue (layouts > 0, L"the tab order is rebuilt");
            Assert::IsTrue (view.GetHostInput().IsVisible());
            Assert::AreEqual (std::string ("tcp:1977"), state.GetSerialAttachment (SerialPortId::Port1).device);

            page.SelectRow (PortsPage::kDiskRow);
            page.FocusError();

            Assert::AreEqual (PortsPage::kPort1Row, page.GetSelectedRow());
            Assert::IsTrue (focused == &view.GetHostInput());
        }

        //  The disk port's row is the drives on the port in chain order, or
        //  "Empty", and changes with the chain editor in its panel.
        TEST_METHOD (TheDiskPortRowIsTheDrivesOnThePort)
        {
            SettingsPanelState                  state;
            std::unique_ptr<PortsPage>          pageOwner = std::make_unique<PortsPage>();   // heap: the page overflows the frame (C6262)
            PortsPage                         & page      = *pageOwner;
            DxuiDpiScaler                       scaler;
            int                                 changes   = 0;



            Load (state);
            page.SetState (&state);
            page.SetOnLayoutChanged ([&changes] () { changes++; });
            page.Layout ({ 0, 0, 900, 700 }, scaler);

            Assert::AreEqual (std::wstring (L"Disk port:"), page.GetRowLabel (PortsPage::kDiskRow));
            Assert::AreEqual (std::wstring (L"Empty"), page.GetRowValue (PortsPage::kDiskRow).GetText());
            Assert::IsFalse  (page.IsRowDetailVisible (PortsPage::kDiskRow));

            page.SelectRow (PortsPage::kDiskRow);
            Assert::IsTrue  (page.IsRowDetailVisible (PortsPage::kDiskRow));
            Assert::IsFalse (page.IsRowDetailVisible (PortsPage::kPort1Row));

            page.GetDiskPort().AddDrive (1);   // UniDisk 3.5
            Assert::AreEqual (std::wstring (L"UniDisk 3.5"), page.GetRowValue (PortsPage::kDiskRow).GetText());

            page.GetDiskPort().AddDrive (1);   // UniDisk 3.5
            page.GetDiskPort().AddDrive (2);   // 5.25-inch drive
            Assert::AreEqual (std::wstring (L"UniDisk 3.5, UniDisk 3.5, 5.25-inch drive"), page.GetRowValue (PortsPage::kDiskRow).GetText(), L"a full chain");
            Assert::IsTrue   (changes > 0, L"the tab order is refreshed for each change");
        }


        //  Tab goes from the disk port's row through each drive's dropdown
        //  and Remove button, then the add row.
        TEST_METHOD (TabGoesThroughEachDrivesControls)
        {
            SettingsPanelState                  state;
            std::unique_ptr<PortsPage>          pageOwner = std::make_unique<PortsPage>();   // heap: the page overflows the frame (C6262)
            PortsPage                         & page      = *pageOwner;
            DxuiFocusManager                    focus;
            DxuiDpiScaler                       scaler;
            size_t                              first     = 0;



            Load (state);
            page.SetState (&state);
            page.Layout ({ 0, 0, 900, 700 }, scaler);
            page.SelectRow (PortsPage::kDiskRow);
            page.GetDiskPort().AddDrive (1);   // UniDisk 3.5
            page.GetDiskPort().AddDrive (1);   // UniDisk 3.5

            focus.Attach (&page);
            focus.Rebuild();

            for (first = 0; first < focus.GetTabOrderCount() && focus.GetTabOrderAt (first) != &page.GetRowValue (PortsPage::kDiskRow); first++)
            {
            }

            Assert::AreEqual (first + 6, focus.GetTabOrderCount(), L"the row, two drives' dropdowns and Remove buttons, and the add row");
            Assert::IsTrue (focus.GetTabOrderAt (first + 1) == &page.GetDiskPort().GetRowDropdown (0));
            Assert::IsTrue (focus.GetTabOrderAt (first + 2) == &page.GetDiskPort().GetRemoveButton (0));
            Assert::IsTrue (focus.GetTabOrderAt (first + 3) == &page.GetDiskPort().GetRowDropdown (1));
            Assert::IsTrue (focus.GetTabOrderAt (first + 4) == &page.GetDiskPort().GetRemoveButton (1));
            Assert::IsTrue (focus.GetTabOrderAt (first + 5) == &page.GetDiskPort().GetAddDropdown());
        }

        TEST_METHOD (TheComPortListComesFromThePc)
        {
            SettingsPanelState                  state;
            std::unique_ptr<PortsPage>          pageOwner = std::make_unique<PortsPage>();   // heap: the page overflows the frame (C6262)
            PortsPage                         & page      = *pageOwner;
            FakeHostSerialPorts                 ports;
            DxuiComboBox                      * combo     = nullptr;



            ports.AddPort ("COM4");
            Load (state);
            page.SetSerialPorts (&ports);
            page.SetState (&state);

            combo = &page.GetPort (SerialPortId::Port2).GetAttachDropdown();
            combo->Open();

            while (combo->GetHighlightIndex() > kComPortChoice)
            {
                combo->HandleKey (VK_UP);
            }

            combo->HandleKey (VK_RETURN);

            Assert::AreEqual (std::string ("com:COM4"), state.GetSerialAttachment (SerialPortId::Port2).device, L"the PC's only port is chosen");
        }

        //  Built on a //e and rebuilt after the state takes a //c's stage, the
        //  page has the //c's ports, and Tab goes through them as it does on
        //  a page built on the //c.
        TEST_METHOD (RebuiltAfterAPickShowsThePickedMachinesPorts)
        {
            constexpr int                       kWidth    = 900;
            constexpr int                       kHeight   = 600;
            SettingsPanelState                  state;
            SettingsPanelState                  iic;
            std::unique_ptr<PortsPage>          pageOwner = std::make_unique<PortsPage>();   // heap: the page overflows the frame (C6262)
            PortsPage                         & page      = *pageOwner;
            std::unique_ptr<PortsPage>          iicOwner  = std::make_unique<PortsPage>();
            PortsPage                         & iicPage   = *iicOwner;
            DxuiDpiScaler                       scaler;
            RECT                                rect      = { 0, 0, kWidth, kHeight };
            JsonValue                           json;
            JsonParseError                      error;
            HRESULT                             hr        = S_OK;



            hr = JsonParser::Parse (kApple2eJson, json, error);
            Assert::IsTrue (SUCCEEDED (hr));
            hr = state.LoadFromMachine ("Apple2e", json, json);
            Assert::IsTrue (SUCCEEDED (hr));
            Load (iic);

            page.SetState (&state);
            page.Layout   (rect, scaler);

            state.ImportStage (iic.ExportStage());
            page.Rebuild();
            page.Layout (rect, scaler);

            iicPage.SetState (&iic);
            iicPage.Layout   (rect, scaler);

            Assert::AreEqual (std::wstring (L"None"),                                 page.GetRowValue (PortsPage::kPort1Row).GetText());
            Assert::AreEqual (std::wstring (L"TCP connection peer.example.org:1977"), page.GetRowValue (PortsPage::kPort2Row).GetText());
            AssertSameTabOrder (page, iicPage);
        }

    private:

        static constexpr const char *  kApple2eJson = R"JSON({
            "$cassoMachineVersion": 1,
            "name": "Apple2e",
            "internalDevices": [ { "type": "keyboard" } ],
            "slots": [ { "slot": 6, "device": "disk-ii" } ]
        })JSON";


        //  The same stops, in the same places, so in the same reading order.
        static void AssertSameTabOrder (PortsPage & page, PortsPage & expected)
        {
            DxuiFocusManager  focus;
            DxuiFocusManager  expectedFocus;
            RECT              actual = {};
            RECT              want   = {};



            focus.Attach (&page);
            focus.Rebuild();
            expectedFocus.Attach (&expected);
            expectedFocus.Rebuild();

            Assert::IsTrue   (expectedFocus.GetTabOrderCount() > 0);
            Assert::AreEqual (expectedFocus.GetTabOrderCount(), focus.GetTabOrderCount());

            for (size_t i = 0; i < focus.GetTabOrderCount(); i++)
            {
                actual = focus.GetTabOrderAt (i)->GetBounds();
                want   = expectedFocus.GetTabOrderAt (i)->GetBounds();
                Assert::IsTrue (EqualRect (&actual, &want) != FALSE);
            }
        }
    };
}
