#include "Pch.h"
#include "ExplorerWindowPartsRig.h"
#include "CassoExplorer/Model/FocusRing.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerMenuKeyTests
//
//  Keys pressed while a drop-down of the command bar or the preview's toolbar
//  is open, run through ExplorerWindowParts with no window. A click on a
//  button opens its menu and doesn't move the focus.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ExplorerMenuKeyTests)
{
public:

    using Rig = ExplorerWindowPartsRig;



    //  A folder with a.txt selected and the list focused.
    struct Folder
    {
        Rig  rig;

        explicit Folder (PickerRequest * picker = nullptr)
        {
            rig.app.picker = picker;
            rig.SeedBytes ({ ' ' },      L"C:\\Disks\\ z.txt");
            rig.SeedBytes ({ 'H', 'i' }, L"C:\\Disks\\a.txt");
            rig.SeedBytes ({ 'H', 'o' }, L"C:\\Disks\\b.txt");
            rig.SeedBytes (std::vector<Byte> (8192, 0x55), L"C:\\Disks\\screen.bin");
            rig.Open();
            rig.prefs.previewVisible = (picker == nullptr);
            rig.parts->preview.SetPinned (true);
            Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks"));
            rig.parts->listPane.FillList();
            Assert::IsTrue (rig.parts->listPane.SelectRowNamed (L"a.txt"));
            rig.parts->preview.FillPreview();
            rig.parts->layout.RecomputeLayout();
            rig.parts->input.SetFocusPane (ExplorerPane::List);
        }

        bool  Press (WPARAM vk, bool alt = false)
        {
            return rig.parts->input.HandleKey (DxuiKeyEvent { .kind = DxuiKeyEventKind::Down, .vk = vk, .alt = alt });
        }

        bool  Type (wchar_t ch)
        {
            return rig.parts->input.HandleKey (DxuiKeyEvent { .kind = DxuiKeyEventKind::Char, .vk = (WPARAM) ch });
        }

        //  Opens a button's menu with a click on it.
        void  ClickMenu (DxuiToolbar & bar, int commandId)
        {
            RECT  button = {};



            Assert::IsTrue  (bar.TryGetEntryRect (commandId, button));
            rig.Click (button);
            Assert::IsTrue  (bar.IsMenuOpen(), std::format (L"a click opens the menu of command {}", commandId).c_str());
        }

        DxuiToolbar       & Bar()         { return rig.parts->toolbars.GetCommandBar(); }
        DxuiToolbar       & PreviewBar()  { return rig.parts->preview.GetToolbar(); }
        ExplorerPane        Focus()       { return rig.parts->input.GetFocusPane(); }
        std::vector<int>    Selected()    { return rig.browser.GetSelectedRows(); }
        DxuiListView::View  View()        { return rig.parts->listPane.GetColumns().GetView(); }
    };



    TEST_METHOD (Escape_ClosesAMenuOpenedByAClick_AndLeavesTheFocus)
    {
        Folder            folder;
        std::vector<int>  selected = folder.Selected();



        //  A menu doesn't open again from the same button for a moment, so
        //  each click is on a different button from the last.
        for (ExplorerPane pane : { ExplorerPane::List, ExplorerPane::Tree, ExplorerPane::Tabs, ExplorerPane::Preview })
        {
            for (int command : { (int) CassoExplorerCommands::kNew, (int) CassoExplorerCommands::kSort, (int) CassoExplorerCommands::kView, (int) DxuiToolbar::kSeeMoreId })
            {
                folder.rig.parts->input.SetFocusPane (pane);
                Assert::IsTrue  (folder.Focus() == pane);
                folder.ClickMenu (folder.Bar(), command);

                Assert::IsTrue  (folder.Press (VK_ESCAPE));
                Assert::IsFalse (folder.Bar().IsMenuOpen(), L"Esc closes the menu");
                Assert::IsTrue  (folder.Focus() == pane, L"the focus is where it was");
                Assert::IsTrue  (folder.Selected() == selected);
            }
        }
    }


    TEST_METHOD (ArrowsAndEnter_PickARowOfAMenuOpenedByAClick)
    {
        Folder              folder;
        std::vector<int>    selected = folder.Selected();
        DxuiListView::View  before   = folder.View();



        folder.ClickMenu (folder.Bar(), CassoExplorerCommands::kView);

        for (WPARAM vk : { VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT })
        {
            Assert::IsTrue (folder.Press (vk));
            Assert::IsTrue (folder.Bar().IsMenuOpen());
        }

        Assert::IsTrue (folder.Selected() == selected, L"the arrows don't move the list's selection");
        Assert::IsTrue (folder.Press (VK_ESCAPE));

        if (folder.Bar().IsMenuOpen())
        {
            Assert::IsTrue (folder.Press (VK_ESCAPE), L"the first Esc closed a submenu");
        }

        folder.ClickMenu (folder.Bar(), CassoExplorerCommands::kSort);
        folder.ClickMenu (folder.Bar(), CassoExplorerCommands::kView);
        Assert::IsTrue  (folder.Press (VK_DOWN));
        Assert::IsTrue  (folder.Press (VK_RETURN));
        Assert::IsFalse (folder.Bar().IsMenuOpen());
        Assert::IsTrue  (folder.View() != before, L"Enter picks the view under the highlight");
        Assert::IsTrue  (folder.Selected() == selected);
        Assert::IsTrue  (folder.Focus() == ExplorerPane::List);
    }


    //  A letter typed at the list jumps to a row, and a Space's character
    //  arrives after the Space closed the menu.
    TEST_METHOD (Characters_DontReachTheListBehindAMenu)
    {
        Folder              folder;
        std::vector<int>    selected = folder.Selected();
        DxuiListView::View  before   = folder.View();



        folder.ClickMenu (folder.Bar(), CassoExplorerCommands::kView);
        Assert::IsTrue (folder.Press ('B'));
        folder.Type (L'b');
        Assert::IsTrue (folder.Bar().IsMenuOpen());
        Assert::IsTrue (folder.Selected() == selected, L"the letter doesn't jump to b.txt");

        Assert::IsTrue  (folder.Press (VK_DOWN));
        Assert::IsTrue  (folder.Press (VK_SPACE));
        folder.Type (L' ');
        Assert::IsFalse (folder.Bar().IsMenuOpen());
        Assert::IsTrue  (folder.View() != before, L"Space picks the view under the highlight");
        Assert::IsTrue  (folder.Selected() == selected, L"the Space doesn't jump to the file whose name starts with one");

        folder.Press ('B');
        folder.Type (L'b');
        Assert::IsFalse (folder.Selected() == selected, L"with the menu closed, a letter jumps to a row");
    }


    TEST_METHOD (Escape_ClosesAMenuBeforeTheAddressBeingEdited)
    {
        Folder  folder;



        folder.rig.parts->commandManager.Dispatch (CassoExplorerCommands::kEditAddress);
        Assert::IsTrue (folder.rig.parts->addressBar.IsEditing());

        folder.ClickMenu (folder.Bar(), CassoExplorerCommands::kView);
        Assert::IsTrue  (folder.Press (VK_ESCAPE));
        Assert::IsFalse (folder.Bar().IsMenuOpen());
        Assert::IsTrue  (folder.rig.parts->addressBar.IsEditing(), L"the address is open for editing");
        Assert::IsTrue  (folder.Focus() == ExplorerPane::Address);

        Assert::IsTrue  (folder.Press (VK_ESCAPE));
        Assert::IsFalse (folder.rig.parts->addressBar.IsEditing(), L"a second Esc ends the edit");
    }


    TEST_METHOD (Escape_ClosesAMenuBeforeThePicker)
    {
        PickerRequest  request;
        Folder         folder (&request);



        folder.ClickMenu (folder.Bar(), CassoExplorerCommands::kView);
        Assert::IsTrue  (folder.Press (VK_ESCAPE));
        Assert::IsFalse (folder.Bar().IsMenuOpen());
        Assert::IsFalse (folder.rig.window.closed, L"the picker is open");

        Assert::IsTrue  (folder.Press (VK_ESCAPE));
        Assert::IsTrue  (folder.rig.window.closed, L"a second Esc cancels it");
    }


    //  The preview's toolbar, in its pane and with the preview expanded, where
    //  Esc also collapses it.
    TEST_METHOD (Escape_ClosesAMenuOfThePreviewsToolbar)
    {
        Folder  folder;



        //  A picture's bytes, which have a View as menu.
        Assert::IsTrue (folder.rig.parts->listPane.SelectRowNamed (L"screen.bin"));
        folder.rig.parts->preview.FillPreview();
        folder.rig.parts->layout.RecomputeLayout();

        folder.ClickMenu (folder.PreviewBar(), CassoExplorerCommands::kViewAs);
        Assert::IsTrue  (folder.Press (VK_ESCAPE));
        Assert::IsFalse (folder.PreviewBar().IsMenuOpen());
        Assert::IsTrue  (folder.Focus() == ExplorerPane::List);

        folder.rig.parts->commandManager.Dispatch (CassoExplorerCommands::kExpandPreview);
        folder.rig.parts->layout.RecomputeLayout();
        Assert::IsTrue  (folder.rig.parts->preview.IsExpanded());

        folder.ClickMenu (folder.PreviewBar(), CassoExplorerCommands::kViewAs);
        Assert::IsTrue  (folder.Press (VK_ESCAPE));
        Assert::IsFalse (folder.PreviewBar().IsMenuOpen());
        Assert::IsTrue  (folder.rig.parts->preview.IsExpanded(), L"the preview is expanded");

        Assert::IsTrue  (folder.Press (VK_ESCAPE));
        Assert::IsFalse (folder.rig.parts->preview.IsExpanded(), L"a second Esc collapses it");
    }


    //  A menu opened with Enter on its button returns the focus to the button.
    //  An Alt key such as Alt+F4 isn't taken from the list.
    TEST_METHOD (KeyboardMenus_AndAltKeys)
    {
        Folder  folder;
        int     button = 0;



        while (folder.Bar().GetEntryCommandId (button) != CassoExplorerCommands::kView)
        {
            button++;
        }

        folder.rig.parts->input.SetFocusStop (FocusStop { FocusStop::Kind::CommandBarEntry, button });
        Assert::IsTrue  (folder.Press (VK_RETURN));
        Assert::IsTrue  (folder.Bar().IsMenuOpen());
        Assert::IsTrue  (folder.Press (VK_DOWN));
        Assert::IsTrue  (folder.Press (VK_ESCAPE));
        Assert::IsFalse (folder.Bar().IsMenuOpen());
        Assert::IsTrue  (folder.Focus() == ExplorerPane::CommandBar);
        Assert::AreEqual (button, folder.Bar().GetFocusIndex());

        folder.rig.parts->input.SetFocusPane (ExplorerPane::List);
        folder.ClickMenu (folder.Bar(), CassoExplorerCommands::kSort);
        Assert::IsFalse (folder.Press (VK_F4, true), L"Alt+F4 is left for Windows");
    }
};





