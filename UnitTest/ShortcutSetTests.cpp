#include "Pch.h"

#include "Shell/Input/EmulatorShortcuts.h"
#include "Shell/Input/ShortcutSet.h"
#include "resource.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ShortcutSetTests
//
//  Assigning, removing, and resetting shortcuts, and the saved overrides.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ShortcutSetTests)
{
public:

    static constexpr DxuiKeyStroke  kCtrlF12 = { VK_F12, true, false, false };
    static constexpr DxuiKeyStroke  kCtrlF9  = { VK_F9,  true, false, false };
    static constexpr DxuiKeyStroke  kPause   = { VK_PAUSE };


    static void CheckNoStrokeIsOnTwoCommands (const ShortcutSet & set)
    {
        std::vector<DxuiKeyStroke>  seen;



        for (const ShortcutCommand & command : EmulatorShortcuts::GetCommands())
        {
            for (const DxuiKeyStroke & stroke : set.GetStrokes (command.commandId))
            {
                Assert::IsTrue (std::ranges::find (seen, stroke) == seen.end(), command.label.c_str());
                seen.push_back (stroke);
            }
        }
    }


    TEST_METHOD (NewSet_HasTheDefaults)
    {
        ShortcutSet  set;



        for (const ShortcutCommand & command : EmulatorShortcuts::GetCommands())
        {
            Assert::IsTrue (set.GetStrokes (command.commandId) == command.defaults, command.label.c_str());
        }

        Assert::IsFalse (set.HasChanges());
        Assert::IsTrue  (set.GetOverrides().empty());
    }


    TEST_METHOD (Assign_AddsAfterTheOthers)
    {
        ShortcutSet  set;



        set.Assign (IDM_MACHINE_RESET, kCtrlF9);

        Assert::IsTrue (set.GetStrokes (IDM_MACHINE_RESET) == std::vector<DxuiKeyStroke> { kCtrlF12, kCtrlF9 });
        Assert::IsTrue (set.FindCommand (kCtrlF9) == (WORD) IDM_MACHINE_RESET);
        Assert::IsTrue (set.IsChanged (IDM_MACHINE_RESET));
    }


    TEST_METHOD (Assign_TakesTheStrokeFromTheOtherCommand)
    {
        ShortcutSet    set;
        DxuiKeyStroke  numPlus = { VK_ADD, true };



        set.Assign (IDM_MACHINE_RESET, numPlus);

        Assert::IsTrue   (set.FindCommand (numPlus) == (WORD) IDM_MACHINE_RESET);
        Assert::AreEqual ((size_t) 2, set.GetStrokes (IDM_VIEW_ZOOM_IN).size(), L"Zoom in's other shortcuts stay");
        CheckNoStrokeIsOnTwoCommands (set);
    }


    TEST_METHOD (Assign_AStrokeTheCommandHas_ChangesNothing)
    {
        ShortcutSet  set;



        set.Assign (IDM_MACHINE_RESET, kCtrlF12);

        Assert::IsFalse (set.HasChanges());
    }


    TEST_METHOD (Remove_LeavesTheOthers)
    {
        ShortcutSet    set;
        DxuiKeyStroke  first = set.GetStrokes (IDM_VIEW_ZOOM_IN).front();



        set.Remove (IDM_VIEW_ZOOM_IN, first);

        Assert::AreEqual ((size_t) 2, set.GetStrokes (IDM_VIEW_ZOOM_IN).size());
        Assert::IsFalse  (set.FindCommand (first).has_value());
    }


    TEST_METHOD (Remove_TheOnlyShortcut_IsAnEmptyOverride)
    {
        ShortcutSet             set;
        ShortcutSet::Overrides  overrides;



        set.Remove (IDM_MACHINE_PAUSE, kPause);
        overrides = set.GetOverrides();

        Assert::AreEqual ((size_t) 1, overrides.size());
        Assert::IsTrue   (overrides.at ("machine.pause").empty());
    }


    TEST_METHOD (GetResetConflicts_ReturnsTheDefaultsAnotherCommandHas)
    {
        ShortcutSet  set;



        Assert::IsTrue (set.GetResetConflicts (IDM_MACHINE_RESET).empty());

        set.Assign (IDM_MACHINE_PAUSE, kCtrlF12);

        Assert::IsTrue (set.GetResetConflicts (IDM_MACHINE_RESET) == std::vector<DxuiKeyStroke> { kCtrlF12 });
        Assert::IsTrue (set.GetResetConflicts (IDM_MACHINE_PAUSE).empty());
    }


    TEST_METHOD (ResetCommand_TakesItsDefaultsBack)
    {
        ShortcutSet  set;



        set.Assign       (IDM_MACHINE_PAUSE, kCtrlF12);
        set.ResetCommand (IDM_MACHINE_RESET);

        Assert::IsFalse (set.IsChanged (IDM_MACHINE_RESET));
        Assert::IsFalse (set.IsChanged (IDM_MACHINE_PAUSE), L"Pause has only its default again");
        CheckNoStrokeIsOnTwoCommands (set);
    }


    TEST_METHOD (ResetCommand_LeavesOtherChanges)
    {
        ShortcutSet  set;



        set.Assign       (IDM_MACHINE_RESET, kCtrlF9);
        set.Remove       (IDM_MACHINE_PAUSE, kPause);
        set.ResetCommand (IDM_MACHINE_RESET);

        Assert::IsFalse (set.IsChanged (IDM_MACHINE_RESET));
        Assert::IsTrue  (set.IsChanged (IDM_MACHINE_PAUSE));
    }


    TEST_METHOD (ResetAll_LeavesNoOverrides)
    {
        ShortcutSet  set;



        set.Assign   (IDM_MACHINE_PAUSE, kCtrlF12);
        set.Remove   (IDM_VIEW_SETTINGS, set.GetStrokes (IDM_VIEW_SETTINGS).front());
        set.ResetAll();

        Assert::IsTrue (set == ShortcutSet());
        Assert::IsTrue (set.GetOverrides().empty());
    }


    TEST_METHOD (Overrides_RoundTrip)
    {
        ShortcutSet  set;
        ShortcutSet  loaded;



        set.Assign (IDM_MACHINE_PAUSE, kCtrlF12);
        set.Assign (IDM_VIEW_STATUS_BAR, { VK_OEM_COMMA, true, true, false });
        set.Remove (IDM_VIEW_ZOOM_IN, set.GetStrokes (IDM_VIEW_ZOOM_IN).front());
        loaded.ApplyOverrides (set.GetOverrides());

        Assert::IsTrue (loaded == set);
    }


    TEST_METHOD (ApplyOverrides_TakesAStrokeFromACommandsDefault)
    {
        ShortcutSet  set;



        set.ApplyOverrides ({ { "machine.pause", { "Ctrl+F12" } } });

        Assert::IsTrue (set.FindCommand (kCtrlF12) == (WORD) IDM_MACHINE_PAUSE);
        Assert::IsTrue (set.GetStrokes (IDM_MACHINE_RESET).empty());
        CheckNoStrokeIsOnTwoCommands (set);
    }


    TEST_METHOD (ApplyOverrides_ForBothCommands_SwapsThem)
    {
        ShortcutSet  set;



        set.ApplyOverrides ({ { "machine.pause", { "Ctrl+F12" } }, { "machine.reset", { "Pause" } } });

        Assert::IsTrue (set.GetStrokes (IDM_MACHINE_PAUSE) == std::vector<DxuiKeyStroke> { kCtrlF12 });
        Assert::IsTrue (set.GetStrokes (IDM_MACHINE_RESET) == std::vector<DxuiKeyStroke> { kPause });
    }


    TEST_METHOD (ApplyOverrides_SameStrokeTwice_GoesToTheFirstInTableOrder)
    {
        ShortcutSet  set;



        set.ApplyOverrides ({ { "machine.pause", { "Ctrl+F9" } }, { "edit.copyScreenText", { "Ctrl+F9" } } });

        Assert::IsTrue (set.FindCommand (kCtrlF9) == (WORD) IDM_EDIT_COPY_TEXT);
        Assert::IsTrue (set.GetStrokes (IDM_MACHINE_PAUSE).empty());
    }


    //  A UserPrefs.json edited by hand.
    TEST_METHOD (ApplyOverrides_NeverChangesPaste)
    {
        ShortcutSet  set;



        set.ApplyOverrides ({ { "edit.paste", { "Ctrl+F9" } }, { "machine.pause", { "Ctrl+V" } } });

        Assert::IsFalse (set.HasChanges());
        Assert::IsTrue  (set.FindCommand ({ 'V', true }) == (WORD) IDM_EDIT_PASTE);
    }


    TEST_METHOD (ApplyOverrides_IgnoresAnUnknownCommand)
    {
        ShortcutSet  set;



        set.ApplyOverrides ({ { "machine.nothing", { "Ctrl+F12" } } });

        Assert::IsFalse (set.HasChanges());
    }


    TEST_METHOD (ApplyOverrides_IgnoresAStrokeItCantParse)
    {
        ShortcutSet  set;



        set.ApplyOverrides ({ { "machine.reset", { "Ctrl+Nothing", "Ctrl+F9" } } });

        Assert::IsTrue (set.GetStrokes (IDM_MACHINE_RESET) == std::vector<DxuiKeyStroke> { kCtrlF9 });
    }


    TEST_METHOD (ApplyOverrides_WithNoStrokeItCanParse_LeavesTheDefaults)
    {
        ShortcutSet  set;



        set.ApplyOverrides ({ { "machine.reset", { "Ctrl+Nothing" } } });

        Assert::IsFalse (set.HasChanges());
    }


    TEST_METHOD (ApplyOverrides_AnEmptyList_RemovesTheShortcut)
    {
        ShortcutSet  set;



        set.ApplyOverrides ({ { "machine.reset", {} } });

        Assert::IsTrue (set.GetStrokes (IDM_MACHINE_RESET).empty());
        Assert::IsTrue (set.IsChanged (IDM_MACHINE_RESET));
    }
};
