#include "Pch.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiListViewTreeTests
//
//  Tree rows: the chevron's press, and Left and Right on the keyboard's row.
//
//  Geometry: a 400x300 px rect at 96 DPI with the header hidden, so a row is
//  30 px tall. The rows are a root, its child A, A's leaf, and its child B,
//  which is closed.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiListViewTreeTests)
{
public:

    using Twisty = DxuiListView::Cell::Twisty;

    enum Row { kRoot, kA, kLeaf, kB };


    static DxuiListView::Cell  MakeCell (const wchar_t * text, int depth, Twisty twisty)
    {
        DxuiListView::Cell  cell { text };

        cell.treeDepth = depth;
        cell.twisty    = twisty;
        return cell;
    }


    void  Configure()
    {
        DxuiDpiScaler  scaler;

        scaler.SetDpi (96);

        m_list.SetColumns    ({ DxuiListView::Column { L"Hits", 60 }, DxuiListView::Column { L"Name", 200 } });
        m_list.SetShowHeader (false);
        m_list.Layout        (RECT { 0, 0, 400, 300 }, scaler);
        m_list.SetRows       ({ { DxuiListView::Cell { L"1" }, MakeCell (L"root", 0, Twisty::Expanded)  },
                                { DxuiListView::Cell { L"2" }, MakeCell (L"A",    1, Twisty::Expanded)  },
                                { DxuiListView::Cell { L"3" }, MakeCell (L"leaf", 2, Twisty::None)      },
                                { DxuiListView::Cell { L"4" }, MakeCell (L"B",    1, Twisty::Collapsed) } });

        m_list.SetOnTreeToggled      ([this] (int row, bool isExpanded) { m_toggles.push_back ({ row, isExpanded }); });
        m_list.SetOnSelectionChanged ([this] (int row) { m_selected.push_back (row); });
        m_list.SetOnActivateRow      ([this] (int row) { m_activated.push_back (row); });
    }


    bool  PressKey (WPARAM vk, bool ctrl = false)
    {
        DxuiKeyEvent  ev;

        ev.kind = DxuiKeyEventKind::Down;
        ev.vk   = vk;
        ev.ctrl = ctrl;
        return m_list.OnKey (ev);
    }


    void  Click (POINT at)
    {
        DxuiMouseEvent  ev;

        ev.button      = DxuiMouseButton::Left;
        ev.positionDip = at;
        ev.kind        = DxuiMouseEventKind::Down;
        (void) m_list.AsControl().OnMouse (ev);
        ev.kind        = DxuiMouseEventKind::Up;
        (void) m_list.AsControl().OnMouse (ev);
    }


    //  A press on a chevron opens or closes its row, and neither selects nor
    //  activates it; a leaf has none.
    TEST_METHOD (AChevronsPressTogglesItsRowAlone)
    {
        RECT  chevron = {};
        RECT  text    = {};

        Configure();

        Assert::IsTrue   (m_list.TryGetChevronRectPx (kB, chevron));
        Assert::IsTrue   (m_list.GetCellTextRectPx (kB, 1, text));
        Assert::AreEqual (text.left, chevron.right, L"just ahead of the text");

        Click ({ (chevron.left + chevron.right) / 2, (chevron.top + chevron.bottom) / 2 });

        Assert::AreEqual ((size_t) 1, m_toggles.size());
        Assert::AreEqual ((int) kB, m_toggles[0].first);
        Assert::IsTrue   (m_toggles[0].second);
        Assert::AreEqual (-1, m_list.GetSelectedRow());
        Assert::IsTrue   (m_activated.empty());

        Assert::IsFalse  (m_list.TryGetChevronRectPx (kLeaf, chevron));

        Click ({ text.left + 2, text.top + 5 });
        Assert::AreEqual ((size_t) 1, m_toggles.size(), L"the text's press selects");
        Assert::AreEqual ((int) kB, m_list.GetSelectedRow());
    }


    TEST_METHOD (RightOpensAClosedRowAndGoesToAnOpenRowsChild)
    {
        Configure();
        m_list.SetSelectedRow (kB);

        Assert::IsTrue   (PressKey (VK_RIGHT));
        Assert::AreEqual ((size_t) 1, m_toggles.size());
        Assert::IsTrue   (m_toggles[0] == std::pair<int, bool> { kB, true });

        m_list.SetSelectedRow (kRoot);
        Assert::IsTrue   (PressKey (VK_RIGHT));
        Assert::AreEqual ((size_t) 1, m_toggles.size(), L"already open");
        Assert::IsTrue   (m_selected == std::vector<int> { kA });

        m_list.SetSelectedRow (kLeaf);
        Assert::IsTrue   (PressKey (VK_RIGHT), L"taken, with nothing to open");
        Assert::AreEqual ((int) kLeaf, m_list.GetSelectedRow());
    }


    TEST_METHOD (LeftClosesAnOpenRowAndGoesFromAnyOtherToItsParent)
    {
        Configure();
        m_list.SetSelectedRow (kLeaf);

        Assert::IsTrue   (PressKey (VK_LEFT));
        Assert::AreEqual ((int) kA, m_list.GetSelectedRow());
        Assert::IsTrue   (m_toggles.empty());

        Assert::IsTrue   (PressKey (VK_LEFT));
        Assert::IsTrue   (m_toggles[0] == std::pair<int, bool> { kA, false });

        m_list.SetSelectedRow (kB);
        Assert::IsTrue   (PressKey (VK_LEFT));
        Assert::AreEqual ((int) kRoot, m_list.GetSelectedRow(), L"past A and its leaf");
        Assert::IsFalse  (PressKey (VK_LEFT, true), L"Ctrl+Left is the host's");
    }


    //  With no callback, and on a row that is no tree's, the keys are the
    //  host's.
    TEST_METHOD (OnlyATreeWithACallbackTakesTheKeys)
    {
        Configure();
        m_list.SetSelectedRow   (kB);
        m_list.SetOnTreeToggled ({});
        Assert::IsFalse (PressKey (VK_RIGHT));

        Configure();
        m_list.SetRows        ({ { DxuiListView::Cell { L"1" }, DxuiListView::Cell { L"plain" } } });
        m_list.SetSelectedRow (0);
        Assert::IsFalse (PressKey (VK_RIGHT));
    }

private:
    DxuiListView                       m_list;
    std::vector<std::pair<int, bool>>  m_toggles;
    std::vector<int>                   m_selected;
    std::vector<int>                   m_activated;
};
