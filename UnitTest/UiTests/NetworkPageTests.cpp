#include "Pch.h"

#include "Ui/Settings/NetworkPage.h"
#include "Ui/Settings/SettingsPanelState.h"

#include "Core/JsonParser.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPageTests
//
//  The Network page against a real SettingsPanelState: layout inside the
//  sheet width with no overlapping controls, the staged card's settings, and
//  edits applied to the staged state.
//
////////////////////////////////////////////////////////////////////////////////

namespace NetworkPageTests
{
    static constexpr const char *  s_kpszMachine = R"JSON({
        "name": "Apple //e",
        "slots": [
            { "slot": 1, "device": "parallel-printer", "capabilityFlag": "optional" },
            { "slot": 3, "device": "uthernet2", "capabilityFlag": "optional", "enabled": true },
            { "slot": 6, "device": "disk-ii", "rom": "Disk2.rom" }
        ]
    })JSON";

    static constexpr const char *  s_kpszCardOff = R"JSON({
        "name": "Apple //e",
        "slots": [
            { "slot": 3, "device": "uthernet2", "capabilityFlag": "optional", "enabled": false }
        ]
    })JSON";

    static constexpr const char *  s_kpszNoCard = R"JSON({
        "name": "Apple //e",
        "slots": [
            { "slot": 6, "device": "disk-ii", "rom": "Disk2.rom" }
        ]
    })JSON";

    static constexpr RECT  s_kPageRect = { 0, 0, 760, 900 };


    static void Load (SettingsPanelState & state, const char * text)
    {
        JsonValue        json;
        JsonParseError   error;

        AssertSucceeded (JsonParser::Parse (text, json, error));
        AssertSucceeded (state.LoadFromMachine ("Custom", json, json));
    }


    static void LayOut (NetworkPage & page)
    {
        DxuiDpiScaler  scaler;

        scaler.SetDpi (96);
        page.Layout (s_kPageRect, scaler);
    }


    static bool Overlaps (const RECT & a, const RECT & b)
    {
        return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
    }






    TEST_CLASS (NetworkPageTests)
    {
    public:

        TEST_METHOD (ControlsFitTheSheetWithoutOverlapping)
        {
            SettingsPanelState            state;
            std::unique_ptr<NetworkPage>  pageOwner = std::make_unique<NetworkPage>();   // heap: the page overflows the frame (C6262)
            NetworkPage                 & page      = *pageOwner;

            Load (state, s_kpszMachine);
            page.SetState (&state);
            LayOut (page);

            std::vector<RECT>  rects = { page.GetMacInput().GetBounds(),      page.GetLanToggle().GetBounds(),
                                         page.GetForwardList().GetBounds(),   page.GetProtocolCombo().GetBounds(),
                                         page.GetHostPortInput().GetBounds(), page.GetGuestPortInput().GetBounds(),
                                         page.GetAddButton().GetBounds() };
            size_t             i     = 0;
            size_t             j     = 0;

            for (i = 0; i < rects.size(); i++)
            {
                Assert::IsTrue (rects[i].right <= s_kPageRect.right && rects[i].left >= s_kPageRect.left, std::format (L"control {} inside the page", i).c_str());
                Assert::IsTrue (rects[i].right > rects[i].left && rects[i].bottom > rects[i].top, std::format (L"control {} has an area", i).c_str());

                for (j = i + 1; j < rects.size(); j++)
                {
                    Assert::IsFalse (Overlaps (rects[i], rects[j]), std::format (L"controls {} and {} overlap", i, j).c_str());
                }
            }

            Assert::IsTrue (page.GetContentHeightPx() > 0);
        }


        TEST_METHOD (LabelsAreSentenceCase)
        {
            NetworkPage  page;

            LayOut (page);

            Assert::AreEqual (L"Don't allow", page.GetLanToggle().GetLabel().c_str());
            Assert::AreEqual (L"Add",         page.GetAddButton().GetAccessibleName().c_str());
        }


        TEST_METHOD (ACardTurnedOnInTheMachineTabShowsItsMac)
        {
            SettingsPanelState            state;
            std::unique_ptr<NetworkPage>  pageOwner = std::make_unique<NetworkPage>();   // heap: the page overflows the frame (C6262)
            NetworkPage                 & page      = *pageOwner;

            Load (state, s_kpszCardOff);
            page.SetState (&state);
            LayOut (page);

            Assert::IsTrue (page.GetMacInput().GetText().empty());

            AssertSucceeded (state.SetHardwareEnabled ((size_t) (state.GetNetworkCard() - state.GetHardware().data()), true));
            page.Sync();

            Assert::AreEqual ((size_t) 17, page.GetMacInput().GetText().size(), L"the generated MAC is shown");
        }


        TEST_METHOD (ACardPickedForASlotGetsAMac)
        {
            SettingsPanelState  state;
            std::wstring        error;
            JsonValue           machine;
            JsonValue           stock;
            JsonParseError      parseError;

            //  The stock machine has the card, turned off and with no MAC.
            AssertSucceeded (JsonParser::Parse (s_kpszNoCard,  machine, parseError));
            AssertSucceeded (JsonParser::Parse (s_kpszCardOff, stock,   parseError));
            AssertSucceeded (state.LoadFromMachine ("Custom", stock, machine));
            AssertSucceeded (state.SetSlotCard (3, "uthernet2", error));

            Assert::IsNotNull (state.GetNetworkCard());
            Assert::IsTrue    (state.GetNetworkCard()->network.mac.IsSet());
        }


        TEST_METHOD (BadMacShowsTheErrorAndGoodMacClearsIt)
        {
            SettingsPanelState            state;
            std::unique_ptr<NetworkPage>  pageOwner = std::make_unique<NetworkPage>();   // heap: the page overflows the frame (C6262)
            NetworkPage                 & page      = *pageOwner;
            MacAddress                    before;

            Load (state, s_kpszMachine);
            page.SetState (&state);
            LayOut (page);
            before = state.GetNetworkCard()->network.mac;

            page.GetMacInput().SetFocused (true);
            page.GetMacInput().SetText (L"01:00:5E:00:00:0");
            page.GetMacInput().OnKey ((WPARAM) VK_END);
            page.GetMacInput().OnChar (L'1');

            Assert::IsTrue (page.GetErrorText().starts_with (L"Multicast MAC address"));
            Assert::IsTrue (state.GetNetworkCard()->network.mac == before);

            page.GetMacInput().SetText (L"02:CA:55:00:00:4");
            page.GetMacInput().OnKey ((WPARAM) VK_END);
            page.GetMacInput().OnChar (L'2');

            Assert::IsTrue (page.GetErrorText().empty());
            Assert::AreEqual (std::string ("02:CA:55:00:00:42"), state.GetNetworkCard()->network.mac.Format());
        }


        TEST_METHOD (AddAndRemoveAForward)
        {
            SettingsPanelState            state;
            std::unique_ptr<NetworkPage>  pageOwner = std::make_unique<NetworkPage>();   // heap: the page overflows the frame (C6262)
            NetworkPage                 & page      = *pageOwner;
            DxuiKeyEvent                  enter     = {};
            DxuiKeyEvent                  del       = {};
            IDxuiControl                * focus     = nullptr;

            Load (state, s_kpszMachine);
            page.SetState (&state);
            page.SetOnFocusRequest ([&focus] (IDxuiControl * control) { focus = control; });
            LayOut (page);

            Assert::IsFalse (page.GetForwardList().IsFocusable(), L"Tab skips an empty list");

            page.GetProtocolCombo().SetSelected (0);
            page.GetHostPortInput().SetText     (L"8080");
            page.GetGuestPortInput().SetText    (L"80");
            page.OnPortChanged();

            enter.vk = VK_RETURN;
            page.GetAddButton().SetFocused (true);
            page.GetAddButton().OnKey (enter);

            Assert::AreEqual ((size_t) 1, state.GetNetworkCard()->network.portForwards.size());
            Assert::AreEqual (1, page.GetForwardList().GetRowCount());
            Assert::AreEqual (-1, page.GetProtocolCombo().GetSelectedIndex());
            Assert::IsTrue   (focus == &page.GetProtocolCombo(), L"focus returns to Protocol for the next forward");
            Assert::IsTrue   (page.GetForwardList().IsFocusable());
            Assert::AreEqual (0, page.GetForwardList().GetSelectedRow(), L"a row is selected, so focus on the list shows");

            //  Delete on the selected forward removes it, as its row's
            //  remove button does.
            del.vk = VK_DELETE;
            page.GetForwardList().SetListFocused (true);
            Assert::IsTrue (page.OnDescendantKey (del));

            Assert::AreEqual ((size_t) 0, state.GetNetworkCard()->network.portForwards.size());
            Assert::AreEqual (0, page.GetForwardList().GetRowCount());
            Assert::IsFalse  (page.GetForwardList().IsListFocused(), L"the empty list loses focus");

            //  Tab after the last forward is removed moves on at once.
            del.vk = VK_TAB;
            Assert::IsFalse (page.OnDescendantKey (del), L"Tab isn't taken by the empty list");
        }


        TEST_METHOD (NewMacReplacesTheAddress)
        {
            SettingsPanelState            state;
            std::unique_ptr<NetworkPage>  pageOwner = std::make_unique<NetworkPage>();   // heap: the page overflows the frame (C6262)
            NetworkPage                 & page      = *pageOwner;
            MacAddress                    before;
            DxuiKeyEvent                  enter     = {};

            Load (state, s_kpszMachine);
            page.SetState (&state);
            LayOut (page);
            before = state.GetNetworkCard()->network.mac;

            enter.vk = VK_RETURN;
            page.GetNewMacButton().SetFocused (true);
            page.GetNewMacButton().OnKey (enter);

            Assert::IsFalse  (state.GetNetworkCard()->network.mac == before);
            Assert::IsTrue   (state.GetNetworkCard()->network.mac.IsUnicast());
            Assert::AreEqual (TextEncoding::NarrowToWide (state.GetNetworkCard()->network.mac.Format()), page.GetMacInput().GetText());
        }


        TEST_METHOD (TabMovesToTheRemoveButtonAndSpaceRemoves)
        {
            SettingsPanelState            state;
            std::unique_ptr<NetworkPage>  pageOwner = std::make_unique<NetworkPage>();   // heap: the page overflows the frame (C6262)
            NetworkPage                 & page      = *pageOwner;
            std::string                   error;
            DxuiKeyEvent                  key       = {};

            Load (state, s_kpszMachine);
            AssertSucceeded (state.AddPortForward (PortForward { PortForwardProtocol::Tcp, 8080, 80 }, error));
            page.SetState (&state);
            LayOut (page);
            page.GetForwardList().SetListFocused (true);

            key.vk = VK_TAB;
            Assert::IsTrue (page.OnDescendantKey (key), L"Tab stops on the remove button");

            key.vk = VK_SPACE;
            Assert::IsTrue (page.OnDescendantKey (key));
            Assert::AreEqual ((size_t) 0, state.GetNetworkCard()->network.portForwards.size());
        }


        TEST_METHOD (ClickOnTheRemoveButtonRemovesTheForward)
        {
            SettingsPanelState            state;
            std::unique_ptr<NetworkPage>  pageOwner = std::make_unique<NetworkPage>();   // heap: the page overflows the frame (C6262)
            NetworkPage                 & page      = *pageOwner;
            std::string                   error;
            RECT                          list      = {};
            RECT                          cell      = {};
            DxuiMouseEvent                ev        = {};

            Load (state, s_kpszMachine);
            AssertSucceeded (state.AddPortForward (PortForward { PortForwardProtocol::Tcp, 8080, 80 }, error));
            page.SetState (&state);
            LayOut (page);

            list = page.GetForwardList().GetBounds();
            Assert::IsTrue (page.GetForwardList().GetCellRectPx (0, 4, cell));

            ev.kind        = DxuiMouseEventKind::Down;
            ev.button      = DxuiMouseButton::Left;
            ev.positionDip = POINT { list.left + (cell.left + cell.right) / 2, list.top + (cell.top + cell.bottom) / 2 };
            Assert::IsTrue (page.OnMouse (ev));

            Assert::AreEqual ((size_t) 0, state.GetNetworkCard()->network.portForwards.size());
        }


        TEST_METHOD (ArrowKeysMoveBetweenForwards)
        {
            SettingsPanelState            state;
            std::unique_ptr<NetworkPage>  pageOwner = std::make_unique<NetworkPage>();   // heap: the page overflows the frame (C6262)
            NetworkPage                 & page      = *pageOwner;
            std::string                   error;
            DxuiKeyEvent                  key       = {};

            Load (state, s_kpszMachine);
            AssertSucceeded (state.AddPortForward (PortForward { PortForwardProtocol::Tcp, 8080, 80 }, error));
            AssertSucceeded (state.AddPortForward (PortForward { PortForwardProtocol::Tcp, 8081, 81 }, error));
            AssertSucceeded (state.AddPortForward (PortForward { PortForwardProtocol::Udp, 8082, 82 }, error));
            page.SetState (&state);
            LayOut (page);
            page.GetForwardList().SetListFocused (true);
            Assert::AreEqual (0, page.GetForwardList().GetSelectedRow());

            key.vk = VK_DOWN;
            Assert::IsTrue   (page.OnDescendantKey (key));
            Assert::AreEqual (1, page.GetForwardList().GetSelectedRow());

            key.vk = VK_END;
            Assert::IsTrue   (page.OnDescendantKey (key));
            Assert::AreEqual (2, page.GetForwardList().GetSelectedRow());

            key.vk = VK_DOWN;
            Assert::IsTrue   (page.OnDescendantKey (key));
            Assert::AreEqual (2, page.GetForwardList().GetSelectedRow(), L"Down stops at the last row");

            key.vk = VK_UP;
            Assert::IsTrue   (page.OnDescendantKey (key));
            Assert::AreEqual (1, page.GetForwardList().GetSelectedRow());

            //  Delete removes the selected row's forward.
            key.vk = VK_DELETE;
            Assert::IsTrue   (page.OnDescendantKey (key));
            Assert::AreEqual ((size_t) 2, state.GetNetworkCard()->network.portForwards.size());
            Assert::AreEqual ((uint16_t) 8082, state.GetNetworkCard()->network.portForwards[1].hostPort);
        }


        TEST_METHOD (BadPortShowsTheError)
        {
            SettingsPanelState            state;
            std::unique_ptr<NetworkPage>  pageOwner = std::make_unique<NetworkPage>();   // heap: the page overflows the frame (C6262)
            NetworkPage                 & page      = *pageOwner;

            Load (state, s_kpszMachine);
            page.SetState (&state);
            LayOut (page);

            page.GetProtocolCombo().SetSelected (0);
            page.GetHostPortInput().SetText     (L"70000");
            page.GetGuestPortInput().SetText    (L"80");
            page.OnPortChanged();

            Assert::AreEqual (std::wstring (L"Invalid port, must be 1-65535"), page.GetErrorText());
            Assert::IsFalse  (page.GetAddButton().IsEnabled());

            page.GetHostPortInput().SetText (L"7000");
            page.OnPortChanged();

            Assert::IsTrue (page.GetErrorText().empty(), L"a fixed port clears the error");
            Assert::IsTrue (page.GetAddButton().IsEnabled());
        }


        TEST_METHOD (AddIsDisabledUntilTheForwardIsValid)
        {
            SettingsPanelState            state;
            std::unique_ptr<NetworkPage>  pageOwner = std::make_unique<NetworkPage>();   // heap: the page overflows the frame (C6262)
            NetworkPage                 & page      = *pageOwner;

            Load (state, s_kpszMachine);
            page.SetState (&state);
            LayOut (page);

            Assert::IsFalse (page.GetAddButton().IsEnabled(), L"empty fields");

            page.GetHostPortInput().SetText  (L"8080");
            page.GetGuestPortInput().SetText (L"80");
            page.OnPortChanged();

            Assert::IsFalse (page.GetAddButton().IsEnabled(), L"no protocol");

            page.GetProtocolCombo().SetSelected (1);
            page.UpdateAddEnabled();

            Assert::IsTrue (page.GetAddButton().IsEnabled());
        }


        //  Tab skips a disabled Add, so the order built while it was disabled
        //  leaves it out. Enabling it asks the host to rebuild the order.
        TEST_METHOD (TabFromTheGuestPortReachesAddOnceItIsEnabled)
        {
            SettingsPanelState            state;
            std::unique_ptr<NetworkPage>  pageOwner = std::make_unique<NetworkPage>();   // heap: the page overflows the frame (C6262)
            NetworkPage                 & page      = *pageOwner;
            DxuiFocusManager              focus;



            Load (state, s_kpszMachine);
            page.SetState (&state);
            LayOut (page);
            page.SetOnLayoutChanged ([&focus] () { focus.Rebuild(); });

            focus.Attach (&page);
            page.GetProtocolCombo().SetSelected (1);
            page.GetHostPortInput().SetText     (L"8080");
            focus.SetFocused (&page.GetGuestPortInput());

            page.GetGuestPortInput().SetText (L"80");
            page.OnPortChanged();

            Assert::IsTrue (page.GetAddButton().IsEnabled());
            Assert::IsTrue (focus.HandleKey (DxuiFocusKey::Tab));
            Assert::IsTrue (focus.GetFocusedControl() == &page.GetAddButton(), L"Tab lands on Add");
        }


        TEST_METHOD (PortFieldsTakeOnlyAPortNumber)
        {
            NetworkPage  page;



            page.GetHostPortInput().SetFocused (true);

            for (wchar_t ch : std::wstring (L"0a999999"))
            {
                page.GetHostPortInput().OnChar (ch);
            }

            Assert::AreEqual (std::wstring (L"99999"), page.GetHostPortInput().GetText(), L"no leading zero, letter or sixth digit");
        }


        TEST_METHOD (SyncPicksUpEditsMadeElsewhere)
        {
            SettingsPanelState            state;
            std::unique_ptr<NetworkPage>  pageOwner = std::make_unique<NetworkPage>();   // heap: the page overflows the frame (C6262)
            NetworkPage                 & page      = *pageOwner;

            Load (state, s_kpszMachine);
            page.SetState (&state);

            state.SetNetworkLanAccess (true);
            page.Sync();

            Assert::IsTrue (page.GetLanToggle().IsChecked(), L"a staged change made elsewhere shows here");
        }
    };
}
