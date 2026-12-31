#include "Pch.h"

#include "Shell/Input/EmulatorShortcuts.h"
#include "Shell/Input/ShortcutSet.h"
#include "resource.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  AcceleratorTableTests
//
//  The accelerator table built from the shortcuts. TranslateAccelerator matches
//  a row only when the Alt state matches its FALT flag, so while Alt is an Apple
//  key each reset shortcut has a row with the flag and one without.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (AcceleratorTableTests)
{
public:

    TEST_METHOD (Reset_IsCtrlF12WithOrWithoutAlt)
    {
        std::vector<ACCEL>  rows = GetRows (IDM_MACHINE_RESET);



        Assert::AreEqual ((size_t) 2, rows.size());
        Assert::IsTrue   (HasRow (rows, { VK_F12, true, false, false }));
        Assert::IsTrue   (HasRow (rows, { VK_F12, true, true,  false }));
    }


    TEST_METHOD (ResetKey_IsF12WithOrWithoutAlt)
    {
        std::vector<ACCEL>  rows = GetRows (IDM_MACHINE_RESET_KEY);



        Assert::AreEqual ((size_t) 2, rows.size());
        Assert::IsTrue   (HasRow (rows, { VK_F12, false, false, false }));
        Assert::IsTrue   (HasRow (rows, { VK_F12, false, true,  false }));
    }


    TEST_METHOD (Reset_WhileAltIsNotAnAppleKey_HasNoAltRow)
    {
        ShortcutSet  shortcuts;



        Assert::AreEqual ((size_t) 1, GetRows (IDM_MACHINE_RESET,     shortcuts, false).size());
        Assert::AreEqual ((size_t) 1, GetRows (IDM_MACHINE_RESET_KEY, shortcuts, false).size());
    }


    TEST_METHOD (Reset_AChangedShortcut_HasAnAltRow)
    {
        ShortcutSet         shortcuts;
        std::vector<ACCEL>  rows;



        shortcuts.Remove (IDM_MACHINE_RESET, { VK_F12, true });
        shortcuts.Assign (IDM_MACHINE_RESET, { VK_F9,  true });
        rows = GetRows (IDM_MACHINE_RESET, shortcuts, true);

        Assert::AreEqual ((size_t) 2, rows.size());
        Assert::IsTrue   (HasRow (rows, { VK_F9, true, false, false }));
        Assert::IsTrue   (HasRow (rows, { VK_F9, true, true,  false }));
        Assert::AreEqual ((size_t) 1, shortcuts.GetStrokes (IDM_MACHINE_RESET).size(), L"the shortcuts have no added row");
    }


    TEST_METHOD (Reset_TheAltRow_IsLeftOutWhenAnotherCommandHasIt)
    {
        ShortcutSet         shortcuts;
        std::vector<ACCEL>  rows;



        shortcuts.Assign (IDM_MACHINE_PAUSE, { VK_F12, true, true });
        rows = GetRows (IDM_MACHINE_RESET, shortcuts, true);

        Assert::AreEqual ((size_t) 1, rows.size());
        Assert::IsTrue   (HasRow (GetRows (IDM_MACHINE_PAUSE, shortcuts, true), { VK_F12, true, true, false }));
    }


    TEST_METHOD (PowerCycle_IsCtrlAltP)
    {
        std::vector<ACCEL>  rows = GetRows (IDM_MACHINE_POWERCYCLE);



        Assert::AreEqual ((size_t) 1, rows.size());
        Assert::IsTrue   (HasRow (rows, { 'P', true, true, false }));
    }


    TEST_METHOD (Pause_IsPauseAlone)
    {
        std::vector<ACCEL>  rows = GetRows (IDM_MACHINE_PAUSE);



        Assert::AreEqual ((size_t) 1, rows.size());
        Assert::IsTrue   (HasRow (rows, { VK_PAUSE, false, false, false }));
    }


    TEST_METHOD (Reboot_IsCtrlAltRAndCtrlAltBreak)
    {
        std::vector<ACCEL>  rows = GetRows (IDM_MACHINE_REBOOT);



        Assert::AreEqual ((size_t) 2, rows.size());
        Assert::IsTrue   (HasRow (rows, { 'R', true, true, false }));
        Assert::IsTrue   (HasRow (rows, { VK_CANCEL, true, true, false }));
    }


    TEST_METHOD (Debugger_IsF7Alone)
    {
        std::vector<ACCEL>  rows = GetRows (IDM_VIEW_DEBUGGER);



        Assert::AreEqual ((size_t) 1, rows.size());
        Assert::IsTrue   (HasRow (rows, { VK_F7, false, false, false }));
    }


    TEST_METHOD (CopyText_IsCtrlShiftC)
    {
        std::vector<ACCEL>  rows = GetRows (IDM_EDIT_COPY_TEXT);



        Assert::AreEqual ((size_t) 1, rows.size());
        Assert::IsTrue   (HasRow (rows, { 'C', true, false, true }));
    }


    TEST_METHOD (Paste_IsCtrlV)
    {
        std::vector<ACCEL>  rows = GetRows (IDM_EDIT_PASTE);



        Assert::AreEqual ((size_t) 1, rows.size());
        Assert::IsTrue   (HasRow (rows, { 'V', true, false, false }));
    }


    TEST_METHOD (Eject_IsCtrlShiftAndTheDrive)
    {
        Assert::IsTrue (HasRow (GetRows (IDM_DISK_EJECT1), { '1', true, false, true }));
        Assert::IsTrue (HasRow (GetRows (IDM_DISK_EJECT2), { '2', true, false, true }));
        Assert::IsTrue (HasRow (GetRows (IDM_DISK_EJECT3), { '3', true, false, true }));
    }


    TEST_METHOD (Comma_OpensSettings_AndMachineConfigurationWithShift)
    {
        std::vector<ACCEL>  settings = GetRows (IDM_VIEW_SETTINGS);
        std::vector<ACCEL>  machine  = GetRows (IDM_MACHINE_CONFIGURATION);
        int                 comma    = 0;



        for (const ACCEL & row : EmulatorShortcuts::MakeAccelerators (ShortcutSet(), true))
        {
            comma += row.key == VK_OEM_COMMA ? 1 : 0;
        }

        Assert::AreEqual ((size_t) 1, settings.size());
        Assert::AreEqual ((size_t) 1, machine.size());
        Assert::AreEqual (2, comma, L"no other command has the key");
        Assert::IsTrue   (HasRow (settings, { VK_OEM_COMMA, true, false, false }), L"Ctrl+, opens Settings");
        Assert::IsTrue   (HasRow (machine,  { VK_OEM_COMMA, true, false, true }),  L"Ctrl+Shift+, opens Machine configuration");
    }


private:

    static std::vector<ACCEL> GetRows (int commandId, const ShortcutSet & shortcuts = ShortcutSet(), bool isAltAnAppleKey = true)
    {
        std::vector<ACCEL>  rows = EmulatorShortcuts::MakeAccelerators (shortcuts, isAltAnAppleKey);



        std::erase_if (rows, [commandId] (const ACCEL & row) { return row.cmd != commandId; });

        return rows;
    }


    //  Whether a row has the key with exactly these modifiers.
    static bool HasRow (const std::vector<ACCEL> & rows, const DxuiKeyStroke & stroke)
    {
        return std::ranges::any_of (rows, [&stroke] (const ACCEL & row)
        {
            return (row.fVirt & FVIRTKEY) != 0 && row.key == stroke.vk &&
                   ((row.fVirt & FCONTROL) != 0) == stroke.ctrl &&
                   ((row.fVirt & FALT)     != 0) == stroke.alt  &&
                   ((row.fVirt & FSHIFT)   != 0) == stroke.shift;
        });
    }
};
