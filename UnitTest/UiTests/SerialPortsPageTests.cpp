#include "Pch.h"

#include "Ui/Settings/SerialPortsPage.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "Core/JsonParser.h"
#include "Core/TextEncoding.h"
#include "../SerialTests/FakeHostSerialPorts.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace SerialPortsPageTestNs
{
    //  None, Loopback, Output file, Input file, COM port, the CassoLink port,
    //  TCP, Modem.
    static constexpr int  kComPortChoice = 4;
    static constexpr int  kTcpChoice     = 6;
    static constexpr int  kModemChoice   = 7;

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
    //  SerialPortsPageTests
    //
    //  Settings > Serial ports on a //c: each built-in port's attachment,
    //  staged as the user picks it.
    //
    ////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (SerialPortsPageTests)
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


        TEST_METHOD (EachPortShowsItsStagedAttachment)
        {
            SettingsPanelState                  state;
            std::unique_ptr<SerialPortsPage>    pageOwner = std::make_unique<SerialPortsPage>();   // heap: the page overflows the frame (C6262)
            SerialPortsPage                   & page      = *pageOwner;



            Load (state);
            page.SetState (&state);

            Assert::AreEqual (0, page.GetPort (SerialPortId::Port1).GetAttachDropdown().GetSelectedIndex(), L"port 1 has nothing on it");
            Assert::AreEqual (kTcpChoice, page.GetPort (SerialPortId::Port2).GetAttachDropdown().GetSelectedIndex(), L"port 2 has a TCP connection");
            Assert::AreEqual (std::string ("tcp:peer.example.org:1977"), page.GetPort (SerialPortId::Port2).GetChoice().device, L"the legacy keys are read as a device");
        }


        TEST_METHOD (APickIsStagedForItsPort)
        {
            SettingsPanelState                  state;
            std::unique_ptr<SerialPortsPage>    pageOwner = std::make_unique<SerialPortsPage>();   // heap: the page overflows the frame (C6262)
            SerialPortsPage                   & page      = *pageOwner;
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


        //  Every attachment on either port lays out with its visible controls
        //  inside the page and none over another, port 2 below port 1.
        TEST_METHOD (EveryAttachmentLaysOutWithoutOverlap)
        {
            constexpr int                       kWidth    = 720;
            constexpr int                       kHeight   = 600;
            SettingsPanelState                  state;
            std::unique_ptr<SerialPortsPage>    pageOwner = std::make_unique<SerialPortsPage>();   // heap: the page overflows the frame (C6262)
            SerialPortsPage                   & page      = *pageOwner;
            DxuiDpiScaler                       scaler;
            RECT                                rect      = { 0, 0, kWidth, kHeight };
            size_t                              choice    = 0;



            Load (state);
            page.SetState (&state);

            for (choice = 0; choice < page.GetPort (SerialPortId::Port1).GetDevices().size(); choice++)
            {
                std::string                  device      = page.GetPort (SerialPortId::Port1).GetDevices()[choice];
                std::vector<IDxuiControl *>  shown;
                LONG                         port1Bottom = 0;

                state.SetSerialAttachment (SerialPortId::Port1, { device, "C:\\file.txt" });
                state.SetSerialAttachment (SerialPortId::Port2, { device, "C:\\file.txt" });
                page.Rebuild();
                page.Layout (rect, scaler);

                for (SerialPortId port : { SerialPortId::Port1, SerialPortId::Port2 })
                {
                    SerialAttachmentView &  view = page.GetPort (port);

                    for (IDxuiControl * control : std::initializer_list<IDxuiControl *> { &view.GetAttachDropdown(), &view.GetComPortDropdown(), &view.GetBaudDropdown(), &view.GetConnectDropdown(),
                                                                                         &view.GetHostInput(), &view.GetPortInput(), &view.GetAnswerToggle(), &view.GetAddressDropdown(), &view.GetListenPortInput(),
                                                                                         &view.GetTelnetCheckbox(), &view.GetBrowseButton() })
                    {
                        if (control->IsVisible())
                        {
                            shown.push_back (control);
                            port1Bottom = (port == SerialPortId::Port1) ? std::max (port1Bottom, control->GetBounds().bottom) : port1Bottom;
                        }
                    }
                }

                for (size_t i = 0; i < shown.size(); i++)
                {
                    RECT  a = shown[i]->GetBounds();

                    Assert::IsTrue (a.left >= 0 && a.right <= kWidth && a.top >= 0 && a.bottom <= kHeight && a.right > a.left && a.bottom > a.top,
                                    TextEncoding::NarrowToWide ("inside the page for " + device).c_str());

                    for (size_t j = i + 1; j < shown.size(); j++)
                    {
                        RECT  b       = shown[j]->GetBounds();
                        bool  isApart = a.right <= b.left || b.right <= a.left || a.bottom <= b.top || b.bottom <= a.top;

                        Assert::IsTrue (isApart, TextEncoding::NarrowToWide ("no overlap for " + device).c_str());
                    }
                }

                Assert::IsTrue (page.GetPort (SerialPortId::Port2).GetAttachDropdown().GetBounds().top >= port1Bottom, L"port 2 below port 1");
            }
        }


        TEST_METHOD (TheComPortListComesFromThePc)
        {
            SettingsPanelState                  state;
            std::unique_ptr<SerialPortsPage>    pageOwner = std::make_unique<SerialPortsPage>();   // heap: the page overflows the frame (C6262)
            SerialPortsPage                   & page      = *pageOwner;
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
    };
}
