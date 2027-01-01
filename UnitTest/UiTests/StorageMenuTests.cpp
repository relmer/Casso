#include "Pch.h"

#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Shell/EmulatorShell.h"
#include "resource.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  StorageMenuTests
//
//  The Storage menu of a machine with hard disks and 3.5-inch drives: a
//  submenu for each, labeled as its right-click menu is headed.
//
//  EmulatorShell is driven without Initialize, as DriveBandTapeLayoutTests
//  does.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (StorageMenuTests)
{
public:

    class TestShell : public EmulatorShell
    {
    public:
        using EmulatorShell::BuildStorageMenuRows;
    };


    static SlotConfig  MakeCard (int slot, const char * card, const char * drive, size_t count)
    {
        SlotConfig  config;
        PortConfig  port;



        config.slot   = slot;
        config.device = card;
        port.device   = drive;
        config.ports.assign (count, port);

        return config;
    }


    static std::wstring  GetText (const DxuiPopupMenuItem & row)
    {
        std::wstring  text;
        int           index = -1;
        wchar_t       key   = 0;



        if (row.command != nullptr)
        {
            DxuiMenuBar::ParseMnemonic (row.command->GetLabelText(), text, index, key);
        }

        return text;
    }


    static std::vector<DxuiPopupMenuItem>  GetSubmenus (TestShell & shell)
    {
        std::vector<DxuiPopupMenuItem>  submenus;



        for (const DxuiPopupMenuItem & row : shell.BuildStorageMenuRows())
        {
            if (row.kind == DxuiPopupMenuItem::Kind::Submenu)
            {
                submenus.push_back (row);
            }
        }

        return submenus;
    }


    TEST_METHOD (EveryDriveHasASubmenu)
    {
        std::unique_ptr<TestShell>      shell    = std::make_unique<TestShell>();
        std::vector<DxuiPopupMenuItem>  submenus;



        shell->GetMachine().GetConfig().machineId = "Apple2eEnhanced";
        shell->GetMachine().GetConfig().slots     = { MakeCard (5, kpszLironCardDevice,     kpszUniDisk35Device, 1),
                                                      MakeCard (7, kpszAppleScsiCardDevice, kpszHd20scDevice,    2) };

        submenus = GetSubmenus (*shell);

        Assert::AreEqual ((size_t) 3, submenus.size());
        Assert::AreEqual (std::wstring (L"UniDisk 3.5"),               GetText (submenus[0]));
        Assert::AreEqual (std::wstring (L"Hard Disk 20SC, SCSI ID 0"), GetText (submenus[1]));
        Assert::AreEqual (std::wstring (L"Hard Disk 20SC, SCSI ID 1"), GetText (submenus[2]));

        Assert::AreEqual (std::wstring (L"Insert disk..."),       GetText (submenus[0].children.front()));
        Assert::AreEqual (std::wstring (L"Change disk image..."), GetText (submenus[1].children.front()));
    }


    TEST_METHOD (RowsForEveryDriveAreNotInTheStorageMenu)
    {
        std::unique_ptr<TestShell>      shell = std::make_unique<TestShell>();
        std::vector<DxuiPopupMenuItem>  rows;



        shell->GetMachine().GetConfig().machineId = "Apple2eEnhanced";
        shell->GetMachine().GetConfig().slots     = { MakeCard (5, kpszLironCardDevice,     kpszUniDisk35Device, 1),
                                                      MakeCard (7, kpszAppleScsiCardDevice, kpszHd20scDevice,    1) };

        rows = shell->BuildStorageMenuRows();

        for (const DxuiPopupMenuItem & submenu : GetSubmenus (*shell))
        {
            rows.insert (rows.end(), submenu.children.begin(), submenu.children.end());
        }

        for (const DxuiPopupMenuItem & row : rows)
        {
            int  id = (row.command != nullptr) ? row.command->id : 0;

            Assert::IsFalse (id == IDM_VIEW_AUTOHIDE_DRIVES || id == IDM_VIEW_FLOPPIES_ON_DESK || id == IDM_VIEW_HARD_DISKS_ON_DESK, L"the View menu has it");
        }
    }


    TEST_METHOD (TwoDrivesOfOneKindHaveDifferentTitles)
    {
        std::unique_ptr<TestShell>      shell    = std::make_unique<TestShell>();
        std::vector<DxuiPopupMenuItem>  submenus;



        shell->GetMachine().GetConfig().machineId = "Apple2eEnhanced";
        shell->GetMachine().GetConfig().slots     = { MakeCard (5, kpszLironCardDevice, kpszUniDisk35Device, 2) };

        submenus = GetSubmenus (*shell);

        Assert::AreEqual ((size_t) 2, submenus.size());
        Assert::AreEqual (std::wstring (L"UniDisk 3.5, slot 5 drive 1"), GetText (submenus[0]));
        Assert::AreEqual (std::wstring (L"UniDisk 3.5, slot 5 drive 2"), GetText (submenus[1]));
    }
};
