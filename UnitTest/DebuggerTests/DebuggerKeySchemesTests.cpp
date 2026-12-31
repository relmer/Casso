#include "Pch.h"

#include "Ui/Debugger/DebuggerKeySchemes.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerKeySchemesTests
//
//  The three keyboard schemes (FR-026c), and which keys a focused text box
//  keeps from them.
//
//  Two schemes bind Space and Enter, which a command box needs for typing, so
//  the box rule is the part that matters most: those keys reach the scheme only
//  from an empty box, as they do in AppleWin, and a letter never does, so a
//  scheme that binds O cannot eat the first letter of OUT.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (DebuggerKeySchemesTests)
    {
    public:

        using Action = DebuggerKeySchemes::Action;



        static Action Translate (DebuggerKeyScheme scheme, WPARAM vk, bool ctrl = false, bool shift = false)
        {
            int  id = 0;



            Assert::IsTrue (DebuggerKeySchemes::GetMap (scheme).TryTranslate (vk, ctrl, false, shift, id));
            return (Action) id;
        }



        TEST_METHOD (VisualStudio_IsTheDefault)
        {
            Assert::IsTrue (DebuggerKeySchemes::kDefault == DebuggerKeyScheme::VisualStudio);
        }


        TEST_METHOD (VisualStudio_Keys)
        {
            Assert::IsTrue (Translate (DebuggerKeyScheme::VisualStudio, VK_F5)                     == Action::Run);
            Assert::IsTrue (Translate (DebuggerKeyScheme::VisualStudio, VK_F5,  false, true)       == Action::Pause);
            Assert::IsTrue (Translate (DebuggerKeyScheme::VisualStudio, VK_F11)                    == Action::StepInto);
            Assert::IsTrue (Translate (DebuggerKeyScheme::VisualStudio, VK_F10)                    == Action::StepOver);
            Assert::IsTrue (Translate (DebuggerKeyScheme::VisualStudio, VK_F11, false, true)       == Action::StepOut);
            Assert::IsTrue (Translate (DebuggerKeyScheme::VisualStudio, VK_F9)                     == Action::ToggleBreakpoint);
            Assert::IsTrue (Translate (DebuggerKeyScheme::VisualStudio, VK_F10, true)              == Action::RunToCursor);
        }


        TEST_METHOD (AppleWin_Keys)
        {
            Assert::IsTrue (Translate (DebuggerKeyScheme::AppleWin, VK_SPACE)                      == Action::StepInto);
            Assert::IsTrue (Translate (DebuggerKeyScheme::AppleWin, VK_SPACE, true)                == Action::StepOver);
            Assert::IsTrue (Translate (DebuggerKeyScheme::AppleWin, VK_SPACE, false, true)         == Action::StepOut);
            Assert::IsTrue (Translate (DebuggerKeyScheme::AppleWin, VK_RETURN)                     == Action::Run);
            Assert::IsTrue (Translate (DebuggerKeyScheme::AppleWin, VK_DOWN,  true)                == Action::RunToCursor);
        }


        TEST_METHOD (GSSquared_Keys)
        {
            Assert::IsTrue (Translate (DebuggerKeyScheme::GSSquared, VK_SPACE)                     == Action::StepInto);
            Assert::IsTrue (Translate (DebuggerKeyScheme::GSSquared, VK_RETURN)                    == Action::Run);
            Assert::IsTrue (Translate (DebuggerKeyScheme::GSSquared, 'O')                          == Action::StepOver);
            Assert::IsTrue (Translate (DebuggerKeyScheme::GSSquared, 'R')                          == Action::StepOut);
        }


        TEST_METHOD (EverySchemeReachesEveryAction)
        {
            for (DebuggerKeyScheme scheme : { DebuggerKeyScheme::VisualStudio, DebuggerKeyScheme::AppleWin, DebuggerKeyScheme::GSSquared })
            {
                const DxuiKeyMap &  map = DebuggerKeySchemes::GetMap (scheme);

                for (int action = (int) Action::First; action <= (int) Action::Last; ++action)
                {
                    Assert::IsFalse (map.GetChordText (action).empty(), map.GetName().c_str());
                }
            }
        }


        TEST_METHOD (EverySchemeRestartsWithTheEmulatorWindowsKeys)
        {
            for (DebuggerKeyScheme scheme : { DebuggerKeyScheme::VisualStudio, DebuggerKeyScheme::AppleWin, DebuggerKeyScheme::GSSquared })
            {
                const DxuiKeyMap &  map = DebuggerKeySchemes::GetMap (scheme);
                int                 id  = 0;

                Assert::IsTrue (Translate (scheme, VK_F12, true) == Action::Reset,    L"Ctrl+F12 resets");
                Assert::IsTrue (Translate (scheme, VK_F12)       == Action::ResetKey, L"F12 presses Reset");
                Assert::IsTrue (map.TryTranslate (VK_F12,    true, true, false, id) && (Action) id == Action::Reset,  L"Ctrl+Alt+F12 resets with the Open Apple key down");
                Assert::IsTrue (map.TryTranslate ('R',       true, true, false, id) && (Action) id == Action::Reboot, L"Ctrl+Alt+R reboots");
                Assert::IsTrue (map.TryTranslate (VK_CANCEL, true, true, false, id) && (Action) id == Action::Reboot, L"Ctrl+Alt+Break reboots");
            }
        }


        //  Ctrl+Alt+P power-cycles in the emulator window. Here it is the first
        //  key of the BASIC program pane's chord.
        TEST_METHOD (NoSchemePowerCyclesWithCtrlAltP)
        {
            for (DebuggerKeyScheme scheme : { DebuggerKeyScheme::VisualStudio, DebuggerKeyScheme::AppleWin, DebuggerKeyScheme::GSSquared })
            {
                const DxuiKeyMap  & map    = DebuggerKeySchemes::GetMap (scheme);
                DxuiKeyStroke       prefix = { 'P', true, true, false };
                int                 id     = 0;

                Assert::IsTrue (map.Match (prefix, std::nullopt, id) == DxuiKeyMatch::Prefix, map.GetName().c_str());
                Assert::IsTrue (map.Match ({ 'P', false, false, false }, prefix, id) == DxuiKeyMatch::Command && id == (int) Action::ShowBasicProgram, map.GetName().c_str());
            }
        }


        TEST_METHOD (VisualStudio_CtrlBreakPausesAndWithAltReboots)
        {
            const DxuiKeyMap  & map = DebuggerKeySchemes::GetMap (DebuggerKeyScheme::VisualStudio);
            int                 id  = 0;



            Assert::IsTrue   (map.Match ({ VK_CANCEL, true, false, false }, std::nullopt, id) == DxuiKeyMatch::Command);
            Assert::AreEqual ((int) Action::Pause, id, L"Ctrl+Break");
            Assert::IsTrue   (map.Match ({ VK_CANCEL, true, true, false }, std::nullopt, id) == DxuiKeyMatch::Command);
            Assert::AreEqual ((int) Action::Reboot, id, L"Ctrl+Alt+Break");
        }


        TEST_METHOD (EverySchemeFindsWithTheWindowsKeys)
        {
            for (DebuggerKeyScheme scheme : { DebuggerKeyScheme::VisualStudio, DebuggerKeyScheme::AppleWin, DebuggerKeyScheme::GSSquared })
            {
                Assert::IsTrue (Translate (scheme, 'F',   true)         == Action::Find,         L"Ctrl+F opens the find bar");
                Assert::IsTrue (Translate (scheme, VK_F3)               == Action::FindNext,     L"F3 finds the next match");
                Assert::IsTrue (Translate (scheme, VK_F3, false, true)  == Action::FindPrevious, L"Shift+F3 finds the one before");
            }
        }


        TEST_METHOD (EverySchemeBindsEachChordOnce)
        {
            for (DebuggerKeyScheme scheme : { DebuggerKeyScheme::VisualStudio, DebuggerKeyScheme::AppleWin, DebuggerKeyScheme::GSSquared })
            {
                const std::vector<DxuiKeyChord> &  chords = DebuggerKeySchemes::GetMap (scheme).GetChords();

                for (size_t i = 0; i < chords.size(); i++)
                {
                    for (size_t j = i + 1; j < chords.size(); j++)
                    {
                        bool  same = chords[i].vk == chords[j].vk && chords[i].ctrl == chords[j].ctrl &&
                                     chords[i].alt == chords[j].alt && chords[i].shift == chords[j].shift &&
                                     chords[i].prefix.vk == chords[j].prefix.vk && chords[i].prefix.ctrl == chords[j].prefix.ctrl &&
                                     chords[i].prefix.alt == chords[j].prefix.alt && chords[i].prefix.shift == chords[j].prefix.shift;

                        Assert::IsFalse (same, DebuggerKeySchemes::GetMap (scheme).GetName().c_str());
                    }
                }
            }
        }


        //  A key that runs a command is found before a chord's first key, so
        //  the chord could never start.
        TEST_METHOD (NoKeyIsAlsoAChordsFirstKey)
        {
            int  checked = 0;



            for (DebuggerKeyScheme scheme : { DebuggerKeyScheme::VisualStudio, DebuggerKeyScheme::AppleWin, DebuggerKeyScheme::GSSquared })
            {
                const DxuiKeyMap &  map = DebuggerKeySchemes::GetMap (scheme);

                for (const DxuiKeyChord & chord : map.GetChords())
                {
                    int  id = 0;

                    if (chord.prefix.vk != 0)
                    {
                        Assert::IsTrue (map.Match (chord.prefix, std::nullopt, id) == DxuiKeyMatch::Prefix, map.GetChordText (chord.id).c_str());
                        checked++;
                    }
                }
            }

            Assert::IsTrue (checked > 0, L"the schemes have chords");
        }


        TEST_METHOD (NamesRoundTrip)
        {
            DebuggerKeyScheme  scheme = DebuggerKeyScheme::VisualStudio;



            for (DebuggerKeyScheme each : { DebuggerKeyScheme::VisualStudio, DebuggerKeyScheme::AppleWin, DebuggerKeyScheme::GSSquared })
            {
                Assert::IsTrue (DebuggerKeySchemes::TryParse (DebuggerKeySchemes::GetName (each), scheme));
                Assert::IsTrue (scheme == each);
            }

            Assert::IsTrue  (DebuggerKeySchemes::TryParse ("applewin", scheme), L"case does not matter");
            Assert::IsFalse (DebuggerKeySchemes::TryParse ("Emacs",    scheme));
        }


        TEST_METHOD (OutsideABox_TheSchemeGetsEveryKey)
        {
            Assert::IsFalse (DebuggerKeySchemes::DoesBoxKeepKey ('O',       false, false, false, true, false));
            Assert::IsFalse (DebuggerKeySchemes::DoesBoxKeepKey (VK_SPACE,  false, false, false, false, false));
            Assert::IsFalse (DebuggerKeySchemes::DoesBoxKeepKey (VK_RETURN, false, false, false, false, false));
        }


        TEST_METHOD (InABox_SpaceAndEnterReachTheSchemeOnlyWhenItIsEmpty)
        {
            Assert::IsFalse (DebuggerKeySchemes::DoesBoxKeepKey (VK_SPACE,  false, false, true, true, false));
            Assert::IsFalse (DebuggerKeySchemes::DoesBoxKeepKey (VK_RETURN, false, false, true, true, false));
            Assert::IsTrue  (DebuggerKeySchemes::DoesBoxKeepKey (VK_SPACE,  false, false, true, false, false), L"typing a space");
            Assert::IsTrue  (DebuggerKeySchemes::DoesBoxKeepKey (VK_RETURN, false, false, true, false, false), L"submitting a line");
        }


        //  At a Monitor prompt an empty line and a space continue examining,
        //  so the box keeps them rather than the scheme running or stepping.
        TEST_METHOD (InABox_AnEmptyLineThatIsInputKeepsSpaceAndEnter)
        {
            Assert::IsTrue  (DebuggerKeySchemes::DoesBoxKeepKey (VK_SPACE,  false, false, true, true, true));
            Assert::IsTrue  (DebuggerKeySchemes::DoesBoxKeepKey (VK_RETURN, false, false, true, true, true));
            Assert::IsFalse (DebuggerKeySchemes::DoesBoxKeepKey (VK_F10,    false, false, true, true, true), L"function keys still step");
        }


        TEST_METHOD (InABox_LettersAndEditingKeysStayWithIt)
        {
            Assert::IsTrue (DebuggerKeySchemes::DoesBoxKeepKey ('O',      false, false, true, true, false), L"the O of OUT");
            Assert::IsTrue (DebuggerKeySchemes::DoesBoxKeepKey ('7',      false, false, true, true, false));
            Assert::IsTrue (DebuggerKeySchemes::DoesBoxKeepKey (VK_LEFT,  false, false, true, false, false));
            Assert::IsTrue (DebuggerKeySchemes::DoesBoxKeepKey (VK_BACK,  false, false, true, false, false));
        }


        TEST_METHOD (InABox_FunctionKeysAndChordsReachTheScheme)
        {
            Assert::IsFalse (DebuggerKeySchemes::DoesBoxKeepKey (VK_F10,   false, false, true, false, false));
            Assert::IsFalse (DebuggerKeySchemes::DoesBoxKeepKey (VK_SPACE, true,  false, true, false, false), L"Ctrl+Space");
            Assert::IsFalse (DebuggerKeySchemes::DoesBoxKeepKey (VK_DOWN,  true,  false, true, false, false), L"Ctrl+Down");
        }



        //  Visual Studio's window keys, and Ctrl+` for the console, in every
        //  scheme.
        TEST_METHOD (EverySchemeOpensThePanesWithVisualStudiosKeys)
        {
            for (DebuggerKeyScheme scheme : { DebuggerKeyScheme::VisualStudio, DebuggerKeyScheme::AppleWin, DebuggerKeyScheme::GSSquared })
            {
                const DxuiKeyMap  & map = DebuggerKeySchemes::GetMap (scheme);
                int                 id  = 0;

                Assert::IsTrue (map.Match ({ 'D', true, true, false }, std::nullopt, id) == DxuiKeyMatch::Command && id == (int) Action::ShowDisassembly);
                Assert::IsTrue (map.Match ({ 'B', true, true, false }, std::nullopt, id) == DxuiKeyMatch::Command && id == (int) Action::ShowBreakpoints);
                Assert::IsTrue (map.Match ({ 'C', true, true, false }, std::nullopt, id) == DxuiKeyMatch::Command && id == (int) Action::ShowCallStack);
                Assert::IsTrue (map.Match ({ 'G', true, true, false }, std::nullopt, id) == DxuiKeyMatch::Command && id == (int) Action::ShowRegisters);
                Assert::IsTrue (map.Match ({ 'H', true, true, false }, std::nullopt, id) == DxuiKeyMatch::Command && id == (int) Action::ShowHeatMap);
                Assert::IsTrue (map.Match ({ 'H', true, true, true  }, std::nullopt, id) == DxuiKeyMatch::Command && id == (int) Action::ShowHeatRanges);
                Assert::IsTrue (map.Match ({ VK_OEM_3, true, false, false }, std::nullopt, id) == DxuiKeyMatch::Command && id == (int) Action::ShowConsole);
                Assert::IsTrue (map.Match ({ 'M', true, true, false }, std::nullopt, id) == DxuiKeyMatch::Prefix);
                Assert::IsTrue (map.Match ({ '3', false, false, false }, DxuiKeyStroke { 'M', true, true, false }, id) == DxuiKeyMatch::Command && id == (int) Action::ShowMemory3);
            }
        }



        //  Pause/Break runs or pauses in every scheme, as it does in the
        //  emulator's window.
        TEST_METHOD (PauseBreakRunsOrPausesInEveryScheme)
        {
            for (DebuggerKeyScheme scheme : { DebuggerKeyScheme::VisualStudio, DebuggerKeyScheme::AppleWin, DebuggerKeyScheme::GSSquared })
            {
                int  id = 0;

                Assert::IsTrue (DebuggerKeySchemes::GetMap (scheme).Match ({ VK_PAUSE, false, false, false }, std::nullopt, id) == DxuiKeyMatch::Command);
                Assert::AreEqual ((int) Action::RunOrPause, id);
            }
        }


        TEST_METHOD (AChordsSecondKeyMayKeepTheFirstKeysModifiers)
        {
            const DxuiKeyMap  & map    = DebuggerKeySchemes::GetMap (DebuggerKeyScheme::VisualStudio);
            DxuiKeyStroke       memory = { 'M', true, true, false };
            int                 id     = 0;



            Assert::IsTrue (map.Match ({ '2', true, true, false }, memory, id) == DxuiKeyMatch::Command && id == (int) Action::ShowMemory2, L"Ctrl+Alt+M, Ctrl+Alt+2");
            Assert::IsTrue (map.Match ({ '2', true, true, true }, memory, id) == DxuiKeyMatch::None, L"not with Shift as well");
        }



        TEST_METHOD (ThePaneKeysReadAsVisualStudioWritesThem)
        {
            const DxuiKeyMap  & map = DebuggerKeySchemes::GetMap (DebuggerKeyScheme::VisualStudio);



            Assert::AreEqual (std::wstring (L"Ctrl+Alt+B"),            map.GetChordText ((int) Action::ShowBreakpoints));
            Assert::AreEqual (std::wstring (L"Ctrl+Alt+M, 1"),         map.GetChordText ((int) Action::ShowMemory1));
            Assert::AreEqual (std::wstring (L"Ctrl+` or Ctrl+Alt+I"),  map.GetChordText ((int) Action::ShowConsole));
        }



        TEST_METHOD (EachShowActionHasItsPaneAndBack)
        {
            for (int a = (int) Action::ShowDisassembly; a <= (int) Action::ShowBasicProgram; a++)
            {
                std::wstring  pane = DebuggerKeySchemes::GetPaneOfAction ((Action) a);

                Assert::IsFalse (pane.empty());
                Assert::IsTrue  (DebuggerKeySchemes::GetActionOfPane (pane) == (Action) a, pane.c_str());
            }

            Assert::IsTrue (DebuggerKeySchemes::GetPaneOfAction (Action::Run).empty());
            Assert::IsTrue (DebuggerKeySchemes::GetPaneOfAction (Action::RunOrPause).empty());
            Assert::IsTrue (!DebuggerKeySchemes::GetActionOfPane (L"source").has_value());
        }
    };
}
