#include "Pch.h"

#include "../Dxui/MockDxuiPainter.h"
#include "../Dxui/MockDxuiTextRenderer.h"
#include "../Dxui/MockDxuiTheme.h"
#include "CassoExplorer/Window/DiskFileList.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileListTests
//
//  The list of files beside the disk picture, with no window: the keys, the
//  mouse, and the text of the chosen row.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskFileListTests)
{
public:

    static constexpr int  kWidth = 300;


    static void  Prepare (DiskFileList & list)
    {
        DxuiDpiScaler  scaler;



        list.SetRows       ({ { L"Files affected", L"Two" }, { L"HELLO", L"1 unreadable", 4 }, { L"A FILE WITH A NAME OF THIRTY CH", L"2 weak", 5 } });
        list.SetChosenText (L"Highlighted on the disk");
        list.Layout        (RECT { 0, 0, kWidth, 3 * DiskFileList::kRowDip }, scaler);
    }


    static bool  SendKey (DiskFileList & list, WPARAM vk)
    {
        DxuiKeyEvent  key;



        key.kind = DxuiKeyEventKind::Down;
        key.vk   = vk;

        return list.OnKey (key);
    }


    TEST_METHOD (Keys_ChooseOnlyRowsWithAFile)
    {
        DiskFileList      list;
        std::vector<int>  chosen;



        Prepare (list);
        list.SetOnChoose    ([&chosen] (int id) { chosen.push_back (id); });
        list.OnFocusChanged (true);

        Assert::IsTrue (SendKey (list, VK_DOWN));
        Assert::AreEqual (4, list.GetChosenId());

        Assert::IsTrue (SendKey (list, VK_DOWN));
        Assert::AreEqual (5, list.GetChosenId());

        SendKey (list, VK_HOME);
        Assert::AreEqual (4, list.GetChosenId(), L"the first row has no file");
        Assert::IsTrue (chosen == std::vector<int> { 4, 5, 4 });
    }


    //  The list is one line until it is opened, by keyboard or mouse.
    TEST_METHOD (Summary_OpensAndCloses)
    {
        DiskFileList    list;
        DxuiMouseEvent  press;
        int             resized = 0;



        Prepare (list);
        list.SetSummary (L"2 files", [&resized]() { resized++; });
        Assert::AreEqual ((int) DiskFileList::kRowDip, list.GetHeightDip());
        Assert::AreEqual (std::wstring (L"2 files"), list.GetAccessibleName());
        Assert::IsFalse  (SendKey (list, VK_DOWN), L"no row to choose while it is closed");

        Assert::IsTrue   (SendKey (list, VK_RETURN));
        Assert::IsTrue   (list.IsOpen());
        Assert::AreEqual (4 * DiskFileList::kRowDip, list.GetHeightDip());
        Assert::AreEqual (1, resized);

        SendKey (list, VK_DOWN);
        Assert::AreEqual (4, list.GetChosenId());

        SendKey (list, VK_LEFT);
        Assert::IsFalse  (list.IsOpen());
        Assert::AreEqual ((int) DiskFileList::kNoId, list.GetChosenId());

        press.kind        = DxuiMouseEventKind::Down;
        press.button      = DxuiMouseButton::Left;
        press.positionDip = POINT { 10, 10 };

        Assert::IsTrue (list.OnMouse (press));
        Assert::IsTrue (list.IsOpen());

        list.Layout (RECT { 0, 0, kWidth, 4 * DiskFileList::kRowDip }, DxuiDpiScaler());
        press.positionDip.y = 2 * DiskFileList::kRowDip + 10;
        Assert::IsTrue   (list.OnMouse (press));
        Assert::AreEqual (4, list.GetChosenId());
    }





    TEST_METHOD (Paint_TheChosenRowsText_HasItsWholeWidth)
    {
        DiskFileList          list;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        float                 valueW  = 0.0f;
        float                 nameW   = 0.0f;
        float                 height  = 0.0f;
        bool                  isDrawn = false;



        Prepare (list);
        SendKey (list, VK_END);
        list.Paint (painter, text, theme);

        for (const RecordedTextCall & call : text.Calls())
        {
            text.MeasureString (call.text.c_str(), call.fontSizeDip, L"", nameW, height);
            Assert::IsTrue (nameW <= call.width, (L"clipped: " + call.text).c_str());

            isDrawn = isDrawn || call.text == L"Highlighted on the disk";
            valueW  = (std::max) (valueW, call.x + call.width);
        }

        Assert::IsTrue (isDrawn);
        Assert::IsTrue (valueW <= (float) kWidth);
    }
};





