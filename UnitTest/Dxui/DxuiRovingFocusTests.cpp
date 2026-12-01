#include "Pch.h"

#include "MockDxuiControl.h"
#include "MockDxuiPainter.h"
#include "MockDxuiTextRenderer.h"


using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRovingFocusTests
//
//  A list of controls that is one tab stop with the arrow keys between its
//  members; a tab stop reached only from its anchor; and the dropdown's
//  quiet mode, its keys when the arrows don't open it, and where its text
//  ends.
//
////////////////////////////////////////////////////////////////////////////////

namespace DxuiTests
{
    TEST_CLASS (DxuiRovingFocusTests)
    {
    public:

        static DxuiKeyEvent MakeKey (WPARAM vk)
        {
            DxuiKeyEvent  ev;



            ev.kind = DxuiKeyEventKind::Down;
            ev.vk   = vk;

            return ev;
        }


        TEST_METHOD (Roving_OnlyTheActiveMemberIsATabStop)
        {
            MockDxuiControl  a;
            MockDxuiControl  b;
            MockDxuiControl  c;
            DxuiRovingFocus  group;



            group.SetMembers ({ &a, &b, &c });
            group.SetActive  (1);

            Assert::AreEqual (IDxuiControl::kTabIndexExcluded, a.GetTabIndex());
            Assert::AreEqual (IDxuiControl::kTabIndexGeometry, b.GetTabIndex());
            Assert::AreEqual (IDxuiControl::kTabIndexExcluded, c.GetTabIndex());
            Assert::AreEqual (2, group.IndexOf (&c));
            Assert::AreEqual (-1, group.IndexOf (nullptr));
        }


        TEST_METHOD (Roving_KeysMoveWithoutWrapping)
        {
            MockDxuiControl  a;
            MockDxuiControl  b;
            MockDxuiControl  c;
            DxuiRovingFocus  group;



            group.SetMembers ({ &a, &b, &c });
            group.SetActive  (1);

            Assert::AreEqual (0,  group.GetTarget (MakeKey (VK_UP)));
            Assert::AreEqual (2,  group.GetTarget (MakeKey (VK_DOWN)));
            Assert::AreEqual (0,  group.GetTarget (MakeKey (VK_HOME)));
            Assert::AreEqual (0,  group.GetTarget (MakeKey (VK_PRIOR)));
            Assert::AreEqual (2,  group.GetTarget (MakeKey (VK_END)));
            Assert::AreEqual (2,  group.GetTarget (MakeKey (VK_NEXT)));
            Assert::AreEqual (-1, group.GetTarget (MakeKey (VK_RETURN)));

            group.SetActive (2);
            Assert::AreEqual (2, group.GetTarget (MakeKey (VK_DOWN)), L"no wrap past the last");

            group.SetActive (0);
            Assert::AreEqual (0, group.GetTarget (MakeKey (VK_UP)), L"no wrap past the first");
        }


        TEST_METHOD (AnchoredStop_TabReachesItOnlyFromItsAnchor)
        {
            DxuiPanel          panel;
            MockDxuiControl &  field  = panel.Add<MockDxuiControl>();
            MockDxuiControl &  button = panel.Add<MockDxuiControl>();
            MockDxuiControl &  after  = panel.Add<MockDxuiControl>();
            DxuiFocusManager   focus;



            field.SetBounds  (RECT { 0,   0, 100, 20 });
            button.SetBounds (RECT { 80,  0, 100, 20 });
            after.SetBounds  (RECT { 120, 0, 200, 20 });
            button.SetTabStopAnchor (&field);

            focus.SetRowEpsilonDip (32.0f);
            focus.Attach (&panel);

            focus.SetFocused (&field);
            Assert::IsTrue   (focus.HandleKey (DxuiFocusKey::Tab));
            Assert::AreEqual (static_cast<void *> (&button), static_cast<void *> (focus.GetFocusedControl()), L"Tab from the field reaches the button");

            Assert::IsTrue   (focus.HandleKey (DxuiFocusKey::Tab));
            Assert::AreEqual (static_cast<void *> (&after), static_cast<void *> (focus.GetFocusedControl()));

            Assert::IsTrue   (focus.HandleKey (DxuiFocusKey::ShiftTab));
            Assert::AreEqual (static_cast<void *> (&field), static_cast<void *> (focus.GetFocusedControl()), L"Shift+Tab from outside passes over the button");
        }


        TEST_METHOD (ComboBox_ArrowsLeftForTheHostWhenTheyDontOpen)
        {
            DxuiComboBox  combo;



            combo.SetItems      ({ L"One", L"Two" });
            combo.SetSelected   (0);
            combo.SetFocused    (true);
            combo.SetArrowsOpen (false);

            Assert::IsFalse (combo.HandleKey (VK_DOWN));
            Assert::IsFalse (combo.IsOpen(), L"Down on a closed box doesn't open it");

            Assert::IsTrue  (combo.HandleKey (VK_F4));
            Assert::IsTrue  (combo.IsOpen());

            Assert::IsTrue   (combo.HandleKey (VK_DOWN));
            Assert::IsTrue   (combo.HandleKey (VK_ESCAPE));
            Assert::IsFalse  (combo.IsOpen());
            Assert::AreEqual (0, combo.GetSelectedIndex(), L"Esc keeps the selection");
        }


        TEST_METHOD (ComboBox_QuietBoxDrawsNoFrameUntilFocused)
        {
            DxuiComboBox          combo;
            DxuiDpiScaler         scaler;
            MockDxuiPainter       idle;
            MockDxuiPainter       focused;
            MockDxuiTextRenderer  text;
            auto             countFrames = [] (const MockDxuiPainter & p)
            {
                return std::count_if (p.Calls().begin(), p.Calls().end(),
                                      [] (const RecordedPaintCall & call) { return call.kind == RecordedPaintKind::FillRoundedRect; });
            };



            scaler.SetDpi (96);
            combo.SetItems  ({ L"One" });
            combo.SetQuiet  (true);
            combo.Layout    (RECT { 0, 0, 200, 28 }, scaler);
            combo.PaintBase (idle, text);

            combo.SetFocused (true);
            combo.PaintBase  (focused, text);

            Assert::AreEqual ((ptrdiff_t) 0, countFrames (idle));
            Assert::AreEqual ((ptrdiff_t) 1, countFrames (focused));
        }


        TEST_METHOD (ComboBox_TextRightFollowsTheTextAndStopsShortOfTheReserve)
        {
            DxuiComboBox          combo;
            DxuiDpiScaler         scaler;
            MockDxuiTextRenderer  text;
            float                 shortRight = 0.0f;
            float                 longRight  = 0.0f;



            scaler.SetDpi (96);
            combo.SetElide (DxuiElide::Tail);
            combo.SetTrailingReserveDip (20);
            combo.Layout   (RECT { 0, 0, 200, 28 }, scaler);

            combo.SetItems    ({ L"Abc", std::wstring (100, L'x') });
            combo.SetSelected (0);
            shortRight = combo.GetTextRightPx (text);

            combo.SetSelected (1);
            longRight = combo.GetTextRightPx (text);

            Assert::IsTrue (shortRight > (float) DxuiComboBox::kTextInsetDip, L"past the inset by the text's width");
            Assert::IsTrue (shortRight < longRight);
            Assert::IsTrue (longRight <= 200.0f - 20.0f - 20.0f, L"a cut name ends before the reserve and the arrow");
        }
    };
}
