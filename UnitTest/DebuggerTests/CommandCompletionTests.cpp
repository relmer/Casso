#include "Pch.h"

#include "ControllerRig.h"
#include "Ui/Debugger/CommandCompletion.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CommandCompletionTests
//
//  The command box's gray suggestion and PowerShell-style completion
//  (FR-128, FR-131).
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (CommandCompletionTests)
    {
    public:
        TEST_METHOD (ConsoleLine_HandsItsSuggestionToTheWindow)
        {
            ControllerRig         rig;
            DebuggerViewSnapshot  before = rig.view.Build (rig.controller.GetSession(), true);
            DebuggerViewSnapshot  after;



            rig.view.GetCommands().ExecuteConsoleLine (rig.controller.GetSession(), "nobp 0");
            after = rig.view.Build (rig.controller.GetSession(), true);

            Assert::AreEqual (std::string ("bpc 0"), after.suggestion);
            Assert::AreNotEqual (before.suggestionSerial, after.suggestionSerial, L"each line gives a new serial");
        }



        //  Pasted text whose first word is no command offers nothing.
        TEST_METHOD (ALineThatIsNoCommandOffersNothing)
        {
            CommandCompletion  completion;
            std::wstring       result;



            completion.SetMode    (CommandMode::AppleWin);
            completion.SetSymbols ({ L"ERROR" });

            Assert::AreEqual (std::wstring(), completion.GetGhost (L"[3:27 PM] Loaded the debug project for Apple //e", true, {}));
            Assert::IsFalse  (completion.TryComplete (L"[3:27 PM] Loaded the debug project for Apple //e", true, result));
            Assert::AreEqual (std::wstring (L"RROR"), completion.GetGhost (L"bp e", true, {}), L"a command's argument still completes");
        }



        TEST_METHOD (Suggestion_ShowsGrayAndTabTakesIt)
        {
            CommandCompletion  completion;
            std::wstring       result;



            completion.OfferSuggestion (L"bpc 0", L"");

            Assert::AreEqual (std::wstring (L"bpc 0"), completion.GetGhost (L"", true, {}));
            Assert::IsTrue   (completion.TryAcceptSuggestion (L"", result));
            Assert::AreEqual (std::wstring (L"bpc 0"), result);
            Assert::AreEqual (std::wstring(), completion.GetGhost (L"", true, {}), L"taken once");
        }



        TEST_METHOD (Suggestion_AnyTypingDropsIt)
        {
            CommandCompletion  completion;
            std::wstring       result;



            completion.OfferSuggestion (L"bpc 0", L"");

            Assert::AreEqual (std::wstring(), completion.GetGhost (L"x", true, {}));
            Assert::AreEqual (std::wstring(), completion.GetGhost (L"", true, {}), L"deleting the typing does not bring it back");
            Assert::IsFalse  (completion.TryAcceptSuggestion (L"", result));
        }



        TEST_METHOD (History_NewestMatchingLineShowsGrayAndRightTakesIt)
        {
            CommandCompletion          completion;
            std::vector<std::wstring>  history = { L"bpm 400", L"bp 300", L"r" };
            std::wstring               result;



            Assert::AreEqual (std::wstring (L" 300"), completion.GetGhost (L"bp", true, history));
            Assert::AreEqual (std::wstring(),         completion.GetGhost (L"bp", false, history), L"only at the end of the line");
            Assert::IsTrue   (completion.TryAcceptHistory (L"bp", history, result));
            Assert::AreEqual (std::wstring (L"bp 300"), result);
        }



        TEST_METHOD (History_MatchesInEitherCase)
        {
            CommandCompletion          completion;
            std::vector<std::wstring>  history = { L"BP main" };
            std::wstring               result;



            Assert::AreEqual (std::wstring (L" main"), completion.GetGhost (L"bp", true, history));
            Assert::IsTrue   (completion.TryAcceptHistory (L"bp", history, result));
            Assert::AreEqual (std::wstring (L"bp main"), result, L"the typed text keeps its case");
        }



        TEST_METHOD (Tab_CompletesTheModesCommandsAndCycles)
        {
            CommandCompletion  completion;
            std::wstring       first;
            std::wstring       second;
            std::wstring       back;



            completion.SetMode (CommandMode::WinDbg);

            Assert::IsTrue   (completion.TryComplete (L"b 300", true, first));
            Assert::IsTrue   (completion.TryComplete (first, true, second));
            Assert::AreNotEqual (first, second, L"a second press steps to the next match");
            Assert::IsTrue   (first.ends_with (L" 300") && second.ends_with (L" 300"), L"the arguments are kept");
            Assert::IsTrue   (completion.TryComplete (second, false, back));
            Assert::AreEqual (first, back, L"Shift+Tab steps back");
        }



        //  A word after the command word completes from the symbols, in their
        //  case, and cycles; its first match shows in gray, and Right arrow
        //  takes it.
        TEST_METHOD (Tab_CompletesASymbolAfterTheCommandWord)
        {
            CommandCompletion  completion;
            std::wstring       first;
            std::wstring       second;
            std::wstring       right;



            completion.SetMode    (CommandMode::AppleWin);
            completion.SetSymbols ({ L"draw_row", L"draw_bar", L"count" });

            Assert::AreEqual (std::wstring (L"ar"), completion.GetGhost (L"bp draw_b", true, {}), L"the rest of draw_bar in gray");
            Assert::IsTrue   (completion.TryComplete (L"bp DRAW", true, first));
            Assert::AreEqual (std::wstring (L"bp draw_bar"), first, L"the first match, in its case");
            Assert::IsTrue   (completion.TryComplete (first, true, second));
            Assert::AreEqual (std::wstring (L"bp draw_row"), second, L"a second press steps to the next");
            Assert::IsTrue   (completion.TryAcceptHistory (L"w cou", {}, right));
            Assert::AreEqual (std::wstring (L"w count"), right, L"Right arrow takes the gray text");
            Assert::AreEqual (std::wstring(), completion.GetGhost (L"draw", true, {}), L"the command word is no symbol");
        }


        //  A command that takes only keywords, such as SRC [ON|OFF|CLEAR],
        //  completes its keywords and no symbols.
        TEST_METHOD (Tab_CompletesACommandsKeywordsAndNoSymbols)
        {
            CommandCompletion  completion;
            std::wstring       result;



            completion.SetMode    (CommandMode::AppleWin);
            completion.SetSymbols ({ L"OFFBSR1", L"onward" });

            Assert::AreEqual (std::wstring (L"f"), completion.GetGhost (L"src of", true, {}), L"OFF, not OFFBSR1");
            Assert::IsTrue   (completion.TryComplete (L"src cl", true, result));
            Assert::AreEqual (std::wstring (L"src clear"), result, L"in the case typed");
            Assert::IsTrue   (completion.TryComplete (L"SRC O", true, result));
            Assert::AreEqual (std::wstring (L"SRC ON"), result);
            Assert::IsTrue   (completion.TryComplete (result, true, result));
            Assert::AreEqual (std::wstring (L"SRC OFF"), result, L"no symbol among the matches");
            Assert::IsTrue   (completion.TryComplete (result, true, result));
            Assert::AreEqual (std::wstring (L"SRC ON"), result);
            Assert::AreEqual (std::wstring (L"FBSR1"), completion.GetGhost (L"bp OF", true, {}), L"a command that takes an address completes symbols");
        }


        TEST_METHOD (Tab_WordNoCommandStartsWith_CompletesNothing)
        {
            CommandCompletion  completion;
            std::wstring       result;



            completion.SetMode (CommandMode::AppleWin);
            Assert::IsFalse (completion.TryComplete (L"zzzq", true, result));
        }



        TEST_METHOD (F8_StepsBackThroughLinesStartingWithTheTypedText)
        {
            CommandCompletion          completion;
            std::vector<std::wstring>  history = { L"bp 100", L"r", L"bp 200", L"bp 300" };
            std::wstring               result;



            Assert::IsTrue   (completion.TrySearchHistory (L"bp", history, result));
            Assert::AreEqual (std::wstring (L"bp 300"), result);
            Assert::IsTrue   (completion.TrySearchHistory (result, history, result));
            Assert::AreEqual (std::wstring (L"bp 200"), result);
            Assert::IsTrue   (completion.TrySearchHistory (result, history, result));
            Assert::AreEqual (std::wstring (L"bp 100"), result);
            Assert::IsFalse  (completion.TrySearchHistory (result, history, result), L"the oldest stays put");
        }



        //  A project switch replaces the history with a shorter one while
        //  the last match is in the box: the next press searches the new history
        //  from its newest line, with the same prefix.
        TEST_METHOD (F8_AfterTheHistoryIsReplacedSearchesTheNewOneFromItsEnd)
        {
            CommandCompletion          completion;
            std::vector<std::wstring>  history  = { L"bp 1", L"bp 2", L"bp 3", L"bp 4", L"bp 5" };
            std::vector<std::wstring>  replaced = { L"bp 9", L"r" };
            std::wstring               result;



            Assert::IsTrue   (completion.TrySearchHistory (L"bp", history, result));
            Assert::IsTrue   (completion.TrySearchHistory (result, history, result));
            Assert::AreEqual (std::wstring (L"bp 4"), result);

            Assert::IsTrue   (completion.TrySearchHistory (result, replaced, result));
            Assert::AreEqual (std::wstring (L"bp 9"), result);
        }
    };
}