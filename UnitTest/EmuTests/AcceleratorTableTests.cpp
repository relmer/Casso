#include "Pch.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  AcceleratorTableTests
//
//  The accelerator table in Casso.rc. TranslateAccelerator matches an entry
//  only when the Alt state matches its ALT flag, so a shortcut that takes Alt
//  as Open Apple has an entry with the flag and one without.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (AcceleratorTableTests)
{
public:

    //  Ctrl+F12 resets the machine, and with Alt down as Open Apple or
    //  Closed Apple it is a Ctrl-Open-Apple-Reset.
    TEST_METHOD (Reset_IsCtrlF12WithOrWithoutAlt)
    {
        std::vector<std::string>  entries = ReadEntries ("IDM_MACHINE_RESET");



        Assert::AreEqual ((size_t) 2, entries.size());
        Assert::IsTrue   (HasEntry (entries, "VK_F12", true, false), L"Ctrl+F12 resets");
        Assert::IsTrue   (HasEntry (entries, "VK_F12", true, true),  L"Ctrl+Alt+F12 resets");
    }


    TEST_METHOD (ResetKeyAlone_IsF12)
    {
        std::vector<std::string>  entries = ReadEntries ("IDM_MACHINE_RESET_KEY");



        Assert::AreEqual ((size_t) 1, entries.size());
        Assert::IsTrue   (HasEntry (entries, "VK_F12", false, false), L"F12 presses Reset");
    }


    TEST_METHOD (PowerCycle_IsCtrlAltP)
    {
        std::vector<std::string>  entries = ReadEntries ("IDM_MACHINE_POWERCYCLE");



        Assert::AreEqual ((size_t) 1, entries.size());
        Assert::IsTrue   (HasEntry (entries, "\"P\"", true, true), L"Ctrl+Alt+P power-cycles");
    }


    TEST_METHOD (Pause_IsPauseAlone)
    {
        std::vector<std::string>  entries = ReadEntries ("IDM_MACHINE_PAUSE");



        Assert::AreEqual ((size_t) 1, entries.size());
        Assert::IsTrue   (HasEntry (entries, "VK_PAUSE", false, false), L"Pause pauses");
    }


    TEST_METHOD (Reboot_IsCtrlAltRAndCtrlAltBreak)
    {
        std::vector<std::string>  entries = ReadEntries ("IDM_MACHINE_REBOOT");



        Assert::AreEqual ((size_t) 2, entries.size());
        Assert::IsTrue   (HasEntry (entries, "\"R\"",    true, true), L"Ctrl+Alt+R reboots");
        Assert::IsTrue   (HasEntry (entries, "VK_CANCEL", true, true), L"Ctrl+Alt+Break reboots");
    }


    TEST_METHOD (Debugger_IsF7Alone)
    {
        std::vector<std::string>  entries = ReadEntries ("IDM_VIEW_DEBUGGER");



        Assert::AreEqual ((size_t) 1, entries.size());
        Assert::IsTrue   (HasEntry (entries, "VK_F7", false, false), L"F7 opens the debugger");
    }


    //  Shift is the only difference between the two windows' shortcuts.
    TEST_METHOD (Comma_OpensSettings_AndMachineConfigurationWithShift)
    {
        std::vector<std::string>  settings = ReadEntries ("IDM_VIEW_SETTINGS");
        std::vector<std::string>  machine  = ReadEntries ("IDM_MACHINE_CONFIGURATION");
        std::vector<std::string>  comma    = ReadEntries ("VK_OEM_COMMA");



        Assert::AreEqual ((size_t) 1, settings.size());
        Assert::AreEqual ((size_t) 1, machine.size());
        Assert::AreEqual ((size_t) 2, comma.size(), L"no other command has the key");
        Assert::IsTrue   (HasEntry (settings, "VK_OEM_COMMA", true, false),       L"Ctrl+, opens Settings");
        Assert::IsTrue   (HasEntry (machine,  "VK_OEM_COMMA", true, false, true), L"Ctrl+Shift+, opens Machine configuration");
    }


private:

    static std::string GetRcPath()
    {
        std::string  thisFile = __FILE__;
        size_t       lastSep  = thisFile.find_last_of ("\\/");
        std::string  emuTests = thisFile.substr (0, lastSep);



        return emuTests + "\\..\\..\\Casso\\Casso.rc";
    }


    //  The lines of the accelerator table that dispatch the command.
    static std::vector<std::string> ReadEntries (const std::string & command)
    {
        std::ifstream             file (GetRcPath());
        std::string               line;
        std::vector<std::string>  entries;
        bool                      inTable = false;



        Assert::IsTrue (file.is_open(), L"Casso.rc opens");

        while (std::getline (file, line))
        {
            if (line.find ("ACCELERATORS") != std::string::npos)
            {
                inTable = true;
            }
            else if (inTable && line.rfind ("END", 0) == 0)
            {
                inTable = false;
            }
            else if (inTable && line.find (command + ",") != std::string::npos)
            {
                entries.push_back (line);
            }
        }

        return entries;
    }


    //  Whether an entry has the key with exactly these modifiers.
    static bool HasEntry (const std::vector<std::string> & entries, const std::string & key, bool ctrl, bool alt, bool shift = false)
    {
        bool  found = false;



        for (const std::string & entry : entries)
        {
            bool  isKey   = entry.find (key)       != std::string::npos;
            bool  isCtrl  = entry.find ("CONTROL") != std::string::npos;
            bool  isShift = entry.find ("SHIFT")   != std::string::npos;
            bool  isAlt   = entry.find ("ALT")     != std::string::npos;

            found = found || (isKey && isCtrl == ctrl && isShift == shift && isAlt == alt);
        }

        return found;
    }
};
