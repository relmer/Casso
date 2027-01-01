#include "Pch.h"

#include "Z80MachineRig.h"
#include "Debugger/CapturedDebugTarget.h"
#include "Debugger/CommandModeHelp.h"
#include "Debugger/DebugViewCapture.h"
#include "Debugger/Handlers/WatchHandlers.h"
#include "Debugger/WatchTable.h"
#include "Ui/Debugger/BreakpointActions.h"
#include "Ui/Debugger/BreakpointDefinitionCheck.h"
#include "Ui/Debugger/BreakpointDialog.h"
#include "Ui/Debugger/DebuggerViewState.h"
#include "Ui/Debugger/DisassemblyOptions.h"
#include "Ui/Debugger/FlagsDialog.h"
#include "Ui/Debugger/LatestSnapshot.h"
#include "Ui/Debugger/MemoryActions.h"
#include "Ui/Debugger/Panes/BreakpointsPane.h"
#include "Ui/Debugger/RegisterHistory.h"
#include "Ui/Debugger/SessionActions.h"
#include "Ui/Debugger/WatchActions.h"
#include "Ui/Debugger/WatchEdits.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Z80PaneTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  PaneRig
    //
    //  A machine with a Z80 card, stopped at its Z80 program, and the state the
    //  debugger window's panes are built from.
    //
    ////////////////////////////////////////////////////////////////////////////////

    struct PaneRig : Z80MachineRig
    {
        std::unique_ptr<DebuggerViewState>  view = std::make_unique<DebuggerViewState>();



        explicit PaneRig (Card which) : Z80MachineRig (which)
        {
            Start();
        }

        std::shared_ptr<DebuggerViewSnapshot>  Build() { return std::make_shared<DebuggerViewSnapshot> (view->Build (session)); }

        std::vector<std::string> Act (DebuggerAction action, bool isEchoed = true)
        {
            action.isEchoed = isEchoed;
            return view->GetCommands().ExecuteAction (session, action);
        }

        Word GetZ80 (const std::string & name)
        {
            Word  value = 0;



            Assert::IsTrue (session.TryGetRegister (DebugProcessor::Z80, name, value), TextEncoding::NarrowToWide (name).c_str());
            return value;
        }

        std::wstring Where (const char * what) const { return TextEncoding::NarrowToWide (std::format ("{} on card {}", what, (int) card)); }

        static std::string GetRegister (const DebuggerViewSnapshot & snapshot, const std::string & name)
        {
            auto  found = std::ranges::find (snapshot.registers, name, &DebuggerViewSnapshot::RegisterRow::name);



            return (found != snapshot.registers.end()) ? found->value : std::string ("none");
        }

        static const DebuggerViewSnapshot::CodeLine & GetCurrentLine (const DebuggerViewSnapshot & snapshot)
        {
            auto  found = std::ranges::find (snapshot.code, true, &DebuggerViewSnapshot::CodeLine::isCurrent);



            Assert::IsTrue (found != snapshot.code.end(), L"the PC's line is in view");
            return *found;
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Z80PaneTests
    //
    //  The panes have the current processor's registers, flags, stack, and code, and
    //  what they do is for that processor.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Z80PaneTests)
    {
    public:

        using Card = Z80MachineRig::Card;

        static constexpr Card  kCards[] = { Card::SoftCard, Card::ZRam, Card::Premium };



        TEST_METHOD (TheSnapshotHasTheCurrentProcessorsState)
        {
            for (Card card : kCards)
            {
                PaneRig                                rig (card);
                std::shared_ptr<DebuggerViewSnapshot>  snapshot;



                rig.RunOk ("R HL 1234");
                rig.RunOk ("R AF 5AC5");
                rig.RunOk ("R SP 3000");
                rig.PutZ80 (0x3000, { 0x78, 0x56, 0xBC, 0x9A });

                snapshot = rig.Build();
                Assert::IsTrue   (snapshot->hasZ80);
                Assert::IsTrue   (snapshot->processor == DebugProcessor::Z80);
                Assert::AreEqual (std::string ("1234"), PaneRig::GetRegister (*snapshot, "HL"));
                Assert::AreEqual (std::string ("3000"), PaneRig::GetRegister (*snapshot, "SP"));
                Assert::AreEqual (std::string ("none"), PaneRig::GetRegister (*snapshot, "X"), L"a 6502 register");
                Assert::AreEqual (std::string ("SZ...P.C"), snapshot->flags);

                Assert::IsTrue   (snapshot->stack.size() >= 2);
                Assert::AreEqual ((Word) 0x3000, snapshot->stack.back().address, L"the newest word is last");
                Assert::AreEqual ((Word) 0x5678, snapshot->stack.back().value);
                Assert::IsTrue   (snapshot->stack.back().isWord);
                Assert::AreEqual ((Word) 0x9ABC, snapshot->stack[snapshot->stack.size() - 2].value);
                Assert::AreEqual (card != Card::Premium, snapshot->stack.back().memory.has_value(), rig.Where ("a memory pane address").c_str());

                Assert::AreEqual ((Word) 0x0000, PaneRig::GetCurrentLine (*snapshot).address);
                Assert::AreEqual (std::string ("3E 5A"), PaneRig::GetCurrentLine (*snapshot).bytes);
                Assert::IsTrue   (PaneRig::GetCurrentLine (*snapshot).instruction.starts_with ("LD A,"));
                Assert::IsTrue   (DisassemblyOptions::CanTakeBreakpoint (PaneRig::GetCurrentLine (*snapshot)), L"6502 code has no LD");

                rig.RunOk ("CPU 6502");
                snapshot = rig.Build();
                Assert::IsTrue   (snapshot->processor == DebugProcessor::M6502);
                Assert::AreNotEqual (std::string ("none"), PaneRig::GetRegister (*snapshot, "X"));
                Assert::AreEqual (std::string ("none"), PaneRig::GetRegister (*snapshot, "HL"));
                Assert::IsFalse  (!snapshot->stack.empty() && snapshot->stack.back().isWord);
                Assert::IsTrue   (PaneRig::GetCurrentLine (*snapshot).address >= 0x0300, L"the 6502's PC");
            }
        }


        TEST_METHOD (ACapturedTargetHasTheSameZ80AsTheMachine)
        {
            for (Card card : kCards)
            {
                PaneRig              rig     (card);
                auto                 capture  = std::make_shared<DebugViewCapture>();
                CapturedDebugTarget  captured (capture);
                Byte                 live     = 0;
                Byte                 copy     = 0;
                Word                 liveAt   = 0;
                Word                 copyAt   = 0;
                int                  wrong    = 0;



                DebugViewCapture::Take (rig.target, CallRecord(), 0, 0, *capture);

                Assert::IsTrue   (captured.HasZ80());
                Assert::AreEqual (rig.target.IsZ80Exclusive(), captured.IsZ80Exclusive());
                Assert::IsTrue   (rig.target.GetNextProcessor() == captured.GetNextProcessor());
                Assert::AreEqual (rig.target.GetZ80Registers().pc, captured.GetZ80Registers().pc);

                for (uint32_t at = 0; at <= 0xFFFF; at++)
                {
                    bool  isLive = rig.target.TryPeekZ80 ((Word) at, live);
                    bool  isCopy = captured.TryPeekZ80   ((Word) at, copy);

                    wrong += (isLive != isCopy || (isLive && live != copy)) ? 1 : 0;
                    isLive = rig.target.TryGet6502Address ((Word) at, liveAt);
                    isCopy = captured.TryGet6502Address   ((Word) at, copyAt);
                    wrong += (isLive != isCopy || (isLive && liveAt != copyAt)) ? 1 : 0;
                }

                Assert::AreEqual (0, wrong, rig.Where ("addresses that differ").c_str());

                //  The capture is of the stop, so a later change isn't in it.
                rig.PutZ80 (0x2000, { 0x77 });
                Assert::IsTrue   (captured.TryPeekZ80 (0x2000, copy));
                Assert::AreEqual ((Byte) 0x11, copy);
            }
        }


        //  A step on one processor changes only its values, and coming back to
        //  the other one marks nothing.
        TEST_METHOD (ChangedValuesAreForEachProcessor)
        {
            for (Card card : kCards)
            {
                PaneRig         rig (card);
                LatestSnapshot  latest;
                std::string     af = LatestSnapshot::GetRegisterKey (DebugProcessor::Z80, "AF");
                std::string     pc = LatestSnapshot::GetRegisterKey (DebugProcessor::M6502, "PC");
                auto            show = [&] { latest.Set (rig.Build()); latest.UpdateStopChanges(); };



                show();
                rig.RunOk ("T");
                show();
                Assert::IsTrue  (latest.GetStopChanges().IsChanged (af), rig.Where ("LD A,5AH").c_str());

                rig.RunOk ("CPU 6502");
                show();
                Assert::IsTrue  (latest.GetProcessor() == DebugProcessor::M6502);
                Assert::IsFalse (latest.GetStopChanges().IsChanged (pc) && card != Card::Premium, rig.Where ("the 6502 has not run").c_str());
                Assert::IsFalse (latest.GetStopChanges().IsChanged (LatestSnapshot::GetRegisterKey (DebugProcessor::M6502, "X")));

                rig.RunOk ("CPU Z80");
                show();
                Assert::IsFalse (latest.GetStopChanges().GetDelta (LatestSnapshot::GetRegisterKey (DebugProcessor::Z80, "HL")).size() > 0);
            }
        }


        TEST_METHOD (EachProcessorHasItsPlaceInAView)
        {
            PaneRig  rig (Card::SoftCard);



            (void) rig.Build();
            rig.view->GetCodeViews().CenterCodeOn (0x5000);
            Assert::IsTrue (std::ranges::any_of (rig.Build()->code, [] (const auto & line) { return line.address == 0x5000; }));

            rig.RunOk ("CPU 6502");
            (void) rig.Build();
            rig.view->GetCodeViews().CenterCodeOn (0x0900);
            Assert::IsTrue (std::ranges::any_of (rig.Build()->code, [] (const auto & line) { return line.address == 0x0900; }));

            rig.RunOk ("CPU Z80");
            Assert::IsTrue (std::ranges::any_of (rig.Build()->code, [] (const auto & line) { return line.address == 0x5000; }), L"the Z80's place again");
        }


        //  The window sends the processor, then the address, with no snapshot
        //  built between them.
        TEST_METHOD (AnAddressSentAfterAChangeOfProcessorIsForTheNewOne)
        {
            PaneRig  rig (Card::SoftCard);



            (void) rig.Build();
            rig.view->GetCodeViews().CenterCodeOn (0x5000);
            (void) rig.Build();
            rig.Act (SessionActions::GetSetProcessor (DebugProcessor::M6502, CommandMode::AppleWin), false);
            rig.view->GetCodeViews().CenterCodeOn (0x0900);
            Assert::IsTrue (std::ranges::any_of (rig.Build()->code, [] (const auto & line) { return line.address == 0x0900; }));

            rig.view->GetCommands().ExecuteConsoleLine (rig.session, "CPU Z80");
            Assert::IsTrue (std::ranges::any_of (rig.Build()->code, [] (const auto & line) { return line.address == 0x5000; }), L"the Z80's view was not moved");
            rig.view->GetCodeViews().CenterCodeOn (0x6000);
            Assert::IsTrue (std::ranges::any_of (rig.Build()->code, [] (const auto & line) { return line.address == 0x6000; }));
        }


        //  A pane's action is for the pane's processor, whichever one is
        //  current when it runs.
        TEST_METHOD (AnActionIsForThePanesProcessor)
        {
            for (Card card : kCards)
            {
                PaneRig                                rig      (card);
                std::shared_ptr<DebuggerViewSnapshot>  snapshot = rig.Build();
                Cpu6502Registers                       before;
                Byte                                   value    = 0;
                BreakpointListData                     list;



                rig.RunOk ("CPU 6502");
                before = rig.target.GetRegisters();

                rig.Act (MemoryActions::GetSetRegister ("HL", (Word) 0x1234, CommandMode::AppleWin, DebugProcessor::Z80));
                Assert::AreEqual ((Word) 0x1234, rig.GetZ80 ("HL"), rig.Where ("HL").c_str());

                rig.Act (MemoryActions::GetSetRegister ("A", std::string ("77"), CommandMode::AppleWin, DebugProcessor::Z80));
                Assert::AreEqual ((Word) 0x77, rig.GetZ80 ("A"));
                Assert::AreEqual (before.a, rig.target.GetRegisters().a, L"the 6502 has an A too");

                rig.Act (MemoryActions::GetEnterZ80Word (0x2004, 0xBEEF, CommandMode::AppleWin));
                Assert::IsTrue   (rig.target.TryPeekZ80 (0x2004, value));
                Assert::AreEqual ((Byte) 0xEF, value);

                rig.Act (BreakpointActions::GetToggleBreakpoint (*snapshot, 0x0002, CommandMode::AppleWin));
                BreakpointHandlers::ListAll (rig.session, list);
                Assert::AreEqual ((size_t) 1, list.breakpoints.size());
                Assert::IsTrue   (list.breakpoints[0].processor == DebugProcessor::Z80);
                Assert::IsTrue   (rig.session.GetProcessor() == DebugProcessor::M6502, L"the action doesn't change the current one");

                rig.RunOk ("CPU Z80");
                snapshot = rig.Build();
                Assert::IsTrue (std::ranges::any_of (snapshot->code, [] (const auto & line) { return line.address == 0x0002 && line.hasBreakpoint; }), rig.Where ("the gutter").c_str());

                rig.Act (BreakpointActions::GetToggleBreakpoint (*snapshot, 0x0002, CommandMode::AppleWin));
                BreakpointHandlers::ListAll (rig.session, list = {});
                Assert::AreEqual ((size_t) 0, list.breakpoints.size(), L"toggled off");

                rig.Act (MemoryActions::GetPoke (0x0400, 0x42, CommandMode::AppleWin));
                Assert::IsTrue   (rig.target.TryPeek (0x0400, value));
                Assert::AreEqual ((Byte) 0x42, value, L"a memory pane's address is the Apple's");
            }
        }


        //  Each action's line, typed in the mode it was echoed in, has the same
        //  effect as the action.
        TEST_METHOD (AnEchoedLineTypedAgainHasTheSameEffect)
        {
            static constexpr CommandMode  kModes[] = { CommandMode::AppleWin, CommandMode::Monitor, CommandMode::GSSquared, CommandMode::WinDbg, CommandMode::Casso };



            for (CommandMode mode : kModes)
            {
                for (DebugProcessor current : { DebugProcessor::Z80, DebugProcessor::M6502 })
                {
                    PaneRig                   rig   (Card::SoftCard);
                    std::wstring              where = std::format (L"mode {} current {}", (int) mode, (int) current);
                    std::string               prompt;
                    std::vector<std::string>  lines;
                    auto                      run   = [&] (DebuggerAction action)
                    {
                        action.echoMode = mode;
                        lines           = rig.Act (action);
                        prompt          = DebugSession::GetPrompt (mode);
                        Assert::IsTrue (!lines.empty() && lines[0].starts_with (prompt), where.c_str());

                        return lines[0].substr (prompt.size());
                    };
                    auto                      again = [&] (const std::string & line)
                    {
                        Reply  reply = rig.view->GetCommands().ExecuteWindowLine (rig.session, line, mode);



                        Assert::IsTrue (reply.status == CommandStatus::Ok, (where + L": " + TextEncoding::NarrowToWide (line + " " + reply.error.detail)).c_str());
                    };
                    std::string               line;
                    Byte                      value = 0;



                    rig.Act (SessionActions::GetSetProcessor (current, mode));
                    Assert::IsTrue (rig.session.GetProcessor() == current, where.c_str());

                    line = run (MemoryActions::GetSetRegister ("HL", (Word) 0x1234, mode, DebugProcessor::Z80));
                    rig.Act (MemoryActions::GetSetRegister ("HL", (Word) 0, mode, DebugProcessor::Z80));
                    again (line);
                    Assert::AreEqual ((Word) 0x1234, rig.GetZ80 ("HL"), where.c_str());

                    line = run (MemoryActions::GetSetRegister ("X", (Word) 0x56, mode, DebugProcessor::M6502));
                    rig.Act (MemoryActions::GetSetRegister ("X", (Word) 0, mode, DebugProcessor::M6502));
                    again (line);
                    Assert::AreEqual ((Byte) 0x56, rig.target.GetRegisters().x, where.c_str());

                    line = run (MemoryActions::GetEnterZ80Word (0x2004, 0xBEEF, mode));
                    rig.PutZ80 (0x2004, { 0, 0 });
                    again (line);
                    Assert::IsTrue   (rig.target.TryPeekZ80 (0x2005, value));
                    Assert::AreEqual ((Byte) 0xBE, value, where.c_str());

                    line = run (WatchActions::GetAddWatch ("Z80:HL", mode));
                    again (line);
                    Assert::AreEqual ((size_t) 2, rig.session.GetWatches().GetAll().size(), where.c_str());
                    Assert::IsTrue   (rig.session.GetWatches().GetAll()[1].processor == DebugProcessor::Z80, where.c_str());
                    Assert::AreEqual (std::string ("HL"), rig.session.GetWatches().GetAll()[1].expression, where.c_str());
                }
            }
        }


        //  A register edit's undo sets the same processor's register.
        TEST_METHOD (ARegisterEditIsUndoneOnItsProcessor)
        {
            PaneRig                                rig      (Card::SoftCard);
            RegisterHistory                        history;
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = rig.Build();
            std::optional<DebuggerAction>          undo;



            history.Record ("HL", 0x0000, 0x1234, snapshot->pc, snapshot->cycles);
            rig.Act (MemoryActions::GetSetRegister ("HL", (Word) 0x1234, CommandMode::AppleWin, DebugProcessor::Z80));

            undo = history.TryUndo (CommandMode::AppleWin, DebugProcessor::Z80);
            Assert::IsTrue   (undo.has_value());
            Assert::IsTrue   (undo->processor == DebugProcessor::Z80);
            rig.RunOk ("CPU 6502");
            rig.Act (*undo);
            Assert::AreEqual ((Word) 0, rig.GetZ80 ("HL"));
        }


        TEST_METHOD (AWatchReadsItsProcessor)
        {
            for (Card card : kCards)
            {
                PaneRig                                  rig      (card);
                std::shared_ptr<DebuggerViewSnapshot>    snapshot;
                const DebuggerViewSnapshot::WatchLine  * watch    = nullptr;
                Byte                                     value    = 0;



                rig.RunOk ("R HL 1234");
                rig.RunOk ("R A 77");
                rig.PutZ80 (0x2004, { 0xEF, 0xBE });
                rig.machine.GetMemoryBus().WriteByte (0x2004, 0x21);
                rig.machine.GetMemoryBus().WriteByte (0x2005, 0x43);

                rig.RunOk ("WA 2004");
                rig.RunOk ("W EXPR HL");
                rig.RunOk ("W EXPR A");
                rig.RunOk ("W EXPR M6502:2004");
                rig.RunOk ("CPU 6502");
                rig.RunOk ("W EXPR X");
                rig.RunOk ("W EXPR z80:HL+1");

                for (const char * current : { "CPU 6502", "CPU Z80" })
                {
                    rig.RunOk (current);
                    snapshot = rig.Build();
                    Assert::AreEqual ((size_t) 6, snapshot->watches.size());
                    Assert::AreEqual (std::string ("BEEF"), snapshot->watches[0].value, rig.Where (current).c_str());
                    Assert::AreEqual (std::string ("1234"), snapshot->watches[1].value, rig.Where (current).c_str());
                    Assert::AreEqual (std::string ("77"),   snapshot->watches[2].value, rig.Where (current).c_str());
                    Assert::AreEqual (std::string ("4321"), snapshot->watches[3].value, rig.Where (current).c_str());
                    Assert::IsTrue   (snapshot->watches[3].processor == DebugProcessor::M6502);
                    Assert::IsTrue   (snapshot->watches[4].isRegister && snapshot->watches[4].processor == DebugProcessor::M6502);
                    Assert::AreEqual (std::string ("1235"), snapshot->watches[5].value, rig.Where (current).c_str());
                    Assert::AreEqual (card == Card::Premium, !snapshot->watches[0].memory.has_value());
                }

                //  An edit in the pane, and its undo, while the other processor
                //  is current.
                rig.RunOk ("CPU 6502");
                watch = &snapshot->watches[0];
                Assert::AreEqual (std::string ("Z80:2004"), WatchEdits::GetTypedText (*watch));

                for (const DebuggerAction & action : WatchEdits::GetWatchEditActions (*snapshot, watch->id, std::nullopt, 1, "1122", CommandMode::AppleWin))
                {
                    rig.Act (action);
                }

                Assert::IsTrue   (rig.target.TryPeekZ80 (0x2004, value));
                Assert::AreEqual ((Byte) 0x22, value, rig.Where ("the watched word").c_str());
                Assert::IsTrue   (rig.target.TryPeek (0x2004, value));
                Assert::AreEqual ((Byte) 0x21, value, L"not the 6502's");

                rig.Act (WatchEdits::GetWatchUndo (*snapshot, watch->id, std::nullopt, 1, CommandMode::AppleWin)->actions[0]);
                Assert::IsTrue   (rig.target.TryPeekZ80 (0x2004, value));
                Assert::AreEqual ((Byte) 0xEF, value);

                rig.Act (WatchEdits::GetWatchEditActions (*snapshot, snapshot->watches[2].id, std::nullopt, 1, "31", CommandMode::AppleWin)[0]);
                Assert::AreEqual ((Word) 0x31, rig.GetZ80 ("A"));
            }
        }


        TEST_METHOD (WatchesAndBookmarksAreSavedForTheirProcessor)
        {
            PaneRig      rig (Card::SoftCard);
            std::string  watches;
            std::string  bookmarks;
            Reply        reply;



            rig.RunOk ("WA 2004");
            rig.RunOk ("W EXPR HL");
            rig.RunOk ("BMA 0002");
            rig.RunOk ("CPU 6502");
            rig.RunOk ("WA 2004");
            rig.RunOk ("BMA 0300");

            reply = rig.RunOk ("WL");
            Assert::IsTrue (reply.text[0].starts_with ("#0 Z80:$2004 = $"));
            Assert::IsTrue (reply.text[1].starts_with ("#1 Z80:HL = $"));
            Assert::IsTrue (reply.text[2].starts_with ("#2 $2004 = $"));
            Assert::AreEqual (std::string ("#0 Z80:$0002"), rig.RunOk ("BML").text[0]);

            watches   = WatchHandlers::MakeScript (rig.session, WatchListKind::Watch);
            bookmarks = WatchHandlers::MakeScript (rig.session, WatchListKind::Bookmark);
            Assert::AreEqual (std::string ("WC *\nZ80:WA 2004\nZ80:WA EXPR HL\nWA 2004\n"), watches);
            Assert::AreEqual (std::string ("BMC *\nZ80:BMA 0002\nBMA 0300\n"), bookmarks);

            //  The lines of a saved list, with either processor current.
            Assert::AreEqual (S_OK, rig.files.WriteAllText (L"C:\\Work\\saved.txt", watches + bookmarks));

            for (const char * current : { "CPU 6502", "CPU Z80" })
            {
                rig.RunOk (current);
                rig.RunOk ("LOAD \"saved.txt\"");
                Assert::AreEqual (watches,   WatchHandlers::MakeScript (rig.session, WatchListKind::Watch));
                Assert::AreEqual (bookmarks, WatchHandlers::MakeScript (rig.session, WatchListKind::Bookmark));
            }

            //  BMG lists the bookmark's processor's code.
            rig.RunOk ("CPU 6502");
            reply = rig.RunOk ("BMG 0");
            Assert::IsTrue (reply.text[0].find ("($2000),A") != std::string::npos, TextEncoding::NarrowToWide (reply.text[0]).c_str());
        }


        TEST_METHOD (AZ80WatchNeedsAZ80)
        {
            MachineHandlerRig<WatchHandlers>  rig;
            DebuggerViewSnapshot              snapshot;



            Assert::AreEqual (std::string ("This machine doesn't have a Z80 card."), rig.RunFails ("W EXPR Z80:HL", "invalid arguments").error.detail);
            Assert::AreEqual (std::string ("This machine doesn't have a Z80 card."), WatchEdits::GetWatchError (snapshot, "Z80:HL"));
            Assert::AreEqual (std::string(), WatchEdits::GetWatchError (snapshot, "M6502:X"));

            snapshot.hasZ80 = true;
            Assert::AreEqual (std::string(), WatchEdits::GetWatchError (snapshot, "Z80:HL"));
        }


        TEST_METHOD (TheDialogsAreForAProcessor)
        {
            DebuggerViewSnapshot  snapshot;
            BreakpointDefinition  definition;



            snapshot.hasZ80 = true;
            Assert::AreEqual    (std::string(), BreakpointDefinitionCheck::GetConditionError ("HL=1234", snapshot));
            Assert::AreEqual    (std::string(), BreakpointDefinitionCheck::GetConditionError ("X=12", snapshot));
            Assert::AreNotEqual (std::string(), BreakpointDefinitionCheck::GetConditionError ("NOSUCH=12", snapshot));

            snapshot.hasZ80 = false;
            Assert::AreNotEqual (std::string(), BreakpointDefinitionCheck::GetConditionError ("IX=1234", snapshot), L"no Z80");

            {
                BreakpointInfo  info;



                info.kind         = BreakpointKind::Opcode;
                info.processor    = DebugProcessor::Z80;
                info.opcodePrefix = 0xED;
                info.opcode       = 0xB0;
                Assert::AreEqual (std::string ("ED B0"), BreakpointDialog::GetFields (info).value);

                definition.type    = BreakpointDefinition::Type::Opcode;
                snapshot.hasZ80    = true;
                snapshot.processor = DebugProcessor::Z80;

                for (const char * value : { "ED B0", "LDIR", "HALT", "DD CB 46" })
                {
                    definition.value = value;
                    Assert::AreEqual (std::string(), BreakpointDefinitionCheck::GetError (definition, snapshot, std::nullopt));
                }

                definition.value = "ED";
                Assert::AreNotEqual (std::string(), BreakpointDefinitionCheck::GetError (definition, snapshot, std::nullopt));
            }

            Assert::AreEqual ((size_t) 8, FlagsDialog::GetFlags (DebugProcessor::Z80).size());
            Assert::AreNotEqual (FlagsDialog::Describe (0x81), FlagsDialog::Describe (0x81, DebugProcessor::Z80));
        }


        //  The list is only for a type that can be for either processor, on a
        //  machine with both.
        TEST_METHOD (TheBreakpointDialogHasAProcessorListWhereThereIsAChoice)
        {
            using Type = BreakpointDialog::Type;

            PaneRig                                rig        (Card::Premium);
            std::shared_ptr<DebuggerViewSnapshot>  snapshot   = rig.Build();
            BreakpointDialog::ProcessorList        processors = BreakpointsPane::GetProcessors (snapshot.get());



            Assert::AreEqual ((size_t) 2, processors.names.size());
            Assert::AreEqual (std::wstring (L"Z80"), processors.names[(size_t) DebugProcessor::Z80]);
            Assert::AreEqual (TextEncoding::NarrowToWide (snapshot->name6502), processors.names[(size_t) DebugProcessor::M6502]);
            Assert::AreEqual (rig.target.GetZ80Registers().pc, processors.pcs[(size_t) DebugProcessor::Z80]);
            Assert::AreEqual (rig.target.GetRegisters().pc,    processors.pcs[(size_t) DebugProcessor::M6502]);
            Assert::AreNotEqual (processors.pcs[0], processors.pcs[1], L"the test needs two addresses");

            for (Type type : { Type::Execute, Type::Condition, Type::Read, Type::Write, Type::ReadWrite, Type::Value, Type::Opcode })
            {
                Assert::IsTrue (BreakpointDialog::HasProcessorList (processors, type));
                Assert::IsTrue (BreakpointDialog::GetProcessor (processors, type, DebugProcessor::Z80, DebugProcessor::M6502) == DebugProcessor::M6502, L"the one chosen");
            }

            for (Type type : { Type::Disk, Type::BasicLine, Type::SourceLine, Type::VideoLine, Type::Beam })
            {
                Assert::IsFalse (BreakpointDialog::HasProcessorList (processors, type));
                Assert::IsTrue  (BreakpointDialog::GetProcessor (processors, type, DebugProcessor::M6502, DebugProcessor::Z80) == DebugProcessor::M6502, L"nothing to choose");
            }

            snapshot->hasZ80 = false;
            processors       = BreakpointsPane::GetProcessors (snapshot.get());
            Assert::IsFalse (BreakpointDialog::HasProcessorList (processors, Type::Execute), L"no Z80");
            Assert::IsFalse (BreakpointDialog::HasProcessorList (BreakpointsPane::GetProcessors (nullptr), Type::Execute));
        }


        //  A new breakpoint's address changes to the chosen processor's PC,
        //  unless another was typed.
        TEST_METHOD (TheNewAddressIsTheChosenProcessorsPc)
        {
            Assert::AreEqual (std::wstring (L"FB9D"), BreakpointDialog::GetAddressAfter (L"C8A0",  L"C8A0", L"FB9D"));
            Assert::AreEqual (std::wstring (L"FDED"), BreakpointDialog::GetAddressAfter (L"FDED",  L"C8A0", L"FB9D"));
            Assert::AreEqual (std::wstring(),         BreakpointDialog::GetAddressAfter (L"",      L"C8A0", L"FB9D"));
        }


        //  The dialog's breakpoint is for the processor chosen in it, whichever
        //  is current, and so is an edit's.
        TEST_METHOD (TheDialogsBreakpointIsForTheProcessorChosen)
        {
            for (DebugProcessor current : { DebugProcessor::M6502, DebugProcessor::Z80 })
            {
                PaneRig                         rig    (Card::SoftCard);
                const std::vector<Breakpoint>  & all   = rig.session.GetBreakpoints().GetAll();
                DebugProcessor                   other = (current == DebugProcessor::Z80) ? DebugProcessor::M6502 : DebugProcessor::Z80;
                BreakpointDialog::Result        result { BreakpointDefinition::MakeExecute ("0300"), "", false, std::nullopt, other };
                std::vector<std::string>        lines;
                std::string                     line;
                BreakpointInfo                  info;
                auto                            run    = [&] (std::optional<int> id)
                {
                    lines = {};

                    for (const DebuggerAction & action : BreakpointsPane::GetDialogActions (result, id, info, rig.session.GetNextId(), CommandMode::AppleWin))
                    {
                        lines = rig.Act (action);
                    }

                    line = lines.at (0).substr (std::string (DebugSession::GetPrompt (CommandMode::AppleWin)).size());
                };



                rig.Act (SessionActions::GetSetProcessor (current, CommandMode::AppleWin));

                run (std::nullopt);
                Assert::AreEqual ((size_t) 1, all.size());
                Assert::IsTrue   (all.at (0).processor == other, L"a new one");

                info.id          = all.at (0).id;
                info.processor   = other;
                result.processor = current;
                run (info.id);
                Assert::AreEqual ((size_t) 1, all.size());
                Assert::IsTrue   (all.at (0).processor == current, L"an edit");
                Assert::IsTrue   (rig.session.GetProcessor() == current, L"the current one is the same");

                //  The edit's echoed line has the same effect.
                rig.RunOk (std::format ("BPEDIT {} {}:BP 0300", info.id, (other == DebugProcessor::Z80) ? "Z80" : "M6502"));
                Assert::IsTrue (all.at (0).processor == other);
                rig.RunOk (line);
                Assert::IsTrue (all.at (0).processor == current, TextEncoding::NarrowToWide (line).c_str());
            }
        }


        //  A definition is checked for the processor chosen: its registers, and
        //  its breakpoints for a duplicate.
        TEST_METHOD (TheDialogChecksForTheProcessorChosen)
        {
            using Type = BreakpointDialog::Type;

            PaneRig                                rig (Card::SoftCard);
            std::shared_ptr<DebuggerViewSnapshot>  snapshot;
            BreakpointDefinition                   place = BreakpointDefinition::MakeExecute ("0300");
            BreakpointDefinition                   rule  { Type::Condition, false, false, "", "", "HL == 1234" };



            rig.RunOk ("Z80:BP 0300");
            snapshot = rig.Build();

            Assert::AreEqual    (std::string(), BreakpointDefinitionCheck::GetError (rule,  *snapshot, std::nullopt, DebugProcessor::Z80));
            Assert::AreNotEqual (std::string(), BreakpointDefinitionCheck::GetError (rule,  *snapshot, std::nullopt, DebugProcessor::M6502));
            Assert::AreNotEqual (std::string(), BreakpointDefinitionCheck::GetError (place, *snapshot, std::nullopt, DebugProcessor::Z80));
            Assert::AreEqual    (std::string(), BreakpointDefinitionCheck::GetError (place, *snapshot, std::nullopt, DebugProcessor::M6502));

            Assert::IsTrue  (BreakpointDialog::GetConditionTip (Type::Execute, DebugProcessor::Z80).find (L"HL") != std::wstring::npos);
            Assert::IsTrue  (BreakpointDialog::GetConditionTip (Type::Execute, DebugProcessor::Z80).find (L"P.C") == std::wstring::npos);
            Assert::IsFalse (BreakpointDialog::GetConditionTip (Type::Execute).find (L"HL") != std::wstring::npos);
        }
    };
}
