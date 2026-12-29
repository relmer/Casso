#include "Pch.h"

#include "Shell/Input/EmulatorShortcuts.h"
#include "Ui/Chrome/EmulatorCommands.h"
#include "resource.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ShortcutTableTests
//
//  The table of commands, their names, and their default shortcuts.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ShortcutTableTests)
{
public:

    TEST_METHOD (EveryMenuCommand_IsInTheTable)
    {
        size_t  checked = 0;



        for (const EmulatorMenuEntry & entry : EmulatorCommands::GetMenuEntries())
        {
            const ShortcutCommand  * command = EmulatorShortcuts::Find (entry.commandId);

            if (EmulatorCommands::IsSeparator (entry))
            {
                continue;
            }

            Assert::IsNotNull (command, entry.label);
            Assert::IsFalse   (command->name.empty(),  entry.label);
            Assert::IsFalse   (command->label.empty(), entry.label);
            Assert::IsTrue    (command->menu == entry.menu, entry.label);
            checked++;
        }

        Assert::IsTrue   (checked > 0);
        Assert::AreEqual (checked + 1, EmulatorShortcuts::GetCommands().size(), L"the Reset key is the only command on no menu");
    }


    TEST_METHOD (ResetKey_IsLastAndOnNoMenu)
    {
        const ShortcutCommand  & command = EmulatorShortcuts::GetCommands().back();



        Assert::AreEqual ((int) IDM_MACHINE_RESET_KEY, (int) command.commandId);
        Assert::IsFalse  (command.menu.has_value());
    }


    TEST_METHOD (Commands_AreInMenuOrder)
    {
        MainMenuId  previous = MainMenuId::File;



        for (const ShortcutCommand & command : EmulatorShortcuts::GetCommands())
        {
            if (command.menu.has_value())
            {
                Assert::IsTrue (*command.menu >= previous, command.label.c_str());
                previous = *command.menu;
            }
        }
    }


    TEST_METHOD (Names_AreUniqueAndWellFormed)
    {
        std::set<std::string>  seen;
        std::regex             pattern ("[a-z]+\\.[a-z][A-Za-z0-9]*");



        for (const ShortcutCommand & command : EmulatorShortcuts::GetCommands())
        {
            Assert::IsTrue (seen.insert (command.name).second,        command.label.c_str());
            Assert::IsTrue (std::regex_match (command.name, pattern), command.label.c_str());
        }
    }


    TEST_METHOD (Names_StartWithTheMenu)
    {
        for (const ShortcutCommand & command : EmulatorShortcuts::GetCommands())
        {
            std::wstring  menu;
            std::string   narrow;
            int           index = -1;
            wchar_t       key   = 0;

            if (!command.menu.has_value())
            {
                continue;
            }

            DxuiMenuBar::ParseMnemonic (EmulatorCommands::GetMenuName (*command.menu), menu, index, key);

            for (wchar_t ch : menu)
            {
                narrow += (char) towlower (ch);
            }

            Assert::IsTrue (command.name.starts_with (narrow + "."), command.label.c_str());
        }
    }


    TEST_METHOD (Labels_HaveNoMenuMarks)
    {
        for (const ShortcutCommand & command : EmulatorShortcuts::GetCommands())
        {
            Assert::IsTrue  (command.label.find (L'&') == std::wstring::npos, command.label.c_str());
            Assert::IsFalse (command.label.ends_with (L"..."),                command.label.c_str());
        }
    }


    TEST_METHOD (DefaultStrokes_AreOnOneCommandEach)
    {
        std::vector<DxuiKeyStroke>  seen;



        for (const ShortcutCommand & command : EmulatorShortcuts::GetCommands())
        {
            for (const DxuiKeyStroke & stroke : command.defaults)
            {
                Assert::IsTrue (std::ranges::find (seen, stroke) == seen.end(), command.label.c_str());
                seen.push_back (stroke);
            }
        }

        Assert::IsFalse (seen.empty());
    }


    TEST_METHOD (Find_ReturnsNullForAnUnknownCommand)
    {
        Assert::IsNull    (EmulatorShortcuts::Find (0xFFFF));
        Assert::IsNull    (EmulatorShortcuts::FindByName ("machine.nothing"));
        Assert::IsNotNull (EmulatorShortcuts::FindByName ("machine.reset"));
    }
};
