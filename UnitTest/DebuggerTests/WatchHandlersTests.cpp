#include "Pch.h"

#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/Handlers/WatchHandlers.h"
#include "HandlerTestRig.h"
#include "TestHelpers.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlersTests
//
//  Watches, zero-page pointers and bookmarks, and their saved scripts.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (WatchHandlersTests)
    {
    public:

        using Rig = HandlerRig<WatchHandlers>;



        TEST_METHOD (W_AddListDisableClear)
        {
            Rig  rig;



            rig.target.memory[0x0036] = 0xF0;
            rig.target.memory[0x0037] = 0xFD;

            Assert::AreEqual (std::string ("#0 $0036 = $FDF0"), rig.RunOk ("WA 36").text.at (0), L"a watch shows the word at its address");
            Assert::AreEqual (std::string ("#1 $003C = $0000"), rig.RunOk ("W 3C").text.at (0));
            Assert::AreEqual ((size_t) 2, rig.RunOk ("WL").text.size());
            Assert::AreEqual ((size_t) 2, rig.RunOk ("WA").text.size(), L"WA alone lists");

            Assert::AreEqual (std::string ("#0 $0036 = $FDF0 (disabled)"), rig.RunOk ("WD 0").text.at (0));
            Assert::AreEqual (std::string ("#0 $0036 = $FDF0"),            rig.RunOk ("WE 0").text.at (0));
            Assert::AreEqual (std::string ("Removed watch 0 (0036)"),           rig.RunOk ("WC 0").text.at (0));
            Assert::AreEqual (std::string ("#1 $003C = $0000"),            rig.RunOk ("WL").text.at (0));
            Assert::AreEqual (std::string ("No watches."),                 rig.RunOk ("WC *").text.at (0));
            rig.RunFails ("WC 5", "no such watch");
            rig.RunFails ("WD 5", "no such watch");
        }



        //  A watch typed with EXPR is resolved once to what it is: a register
        //  reads as its value, never a word at the address its value makes; a
        //  symbol, the word at wherever it is now; *expr, the byte there. A
        //  name that is nothing known is an error. A plain W is AppleWin's
        //  address watch.
        //  A .b or .w suffix reads the byte or the word at the address, symbol
        //  or expression before it, and saves with the watch; a register
        //  takes none.
        TEST_METHOD (W_ExprWidthSuffixReadsAByteOrAWord)
        {
            Rig  rig;



            rig.target.memory[0x0300] = 0x34;
            rig.target.memory[0x0301] = 0x12;
            rig.target.memory[0x00FB] = 0x00;
            rig.target.memory[0x00FC] = 0x03;
            rig.session.GetSymbols().Add (SymbolTableId::User, "COUNT", 0x0300);

            Assert::AreEqual (std::string ("#0 300.b = $34"),   rig.RunOk ("W EXPR 300.b").text.at (0), L"an address's byte");
            Assert::AreEqual (std::string ("#1 $300.w = $1234"), rig.RunOk ("W EXPR $300.W").text.at (0), L"$ marks hex only, and .W a word, written .w");
            Assert::AreEqual (std::string ("#2 COUNT.b = $34"), rig.RunOk ("W EXPR count.b").text.at (0), L"a symbol's byte, in the symbol's case");
            Assert::AreEqual (std::string ("#3 FB+205.w = $1234"), rig.RunOk ("W EXPR FB+205.w").text.at (0), L"an expression's value as the address");
            rig.RunFails ("W EXPR A.b", "invalid arguments");

            Assert::IsTrue (WatchHandlers::MakeScript (rig.session, WatchListKind::Watch).find ("WA EXPR 300.b") != std::string::npos, L"the suffix saves with the watch");
        }



        TEST_METHOD (W_ExprIsResolvedOnceToWhatItIs)
        {
            Rig  rig;



            rig.target.registers.x    = 0x4C;
            rig.target.memory[0x004C] = 0x11;
            rig.target.memory[0x00FB] = 0xA5;
            rig.target.memory[0x0300] = 0x34;
            rig.target.memory[0x0301] = 0x12;
            rig.target.memory[0x0400] = 0x78;
            rig.target.memory[0x0401] = 0x56;
            rig.session.GetSymbols().Add (SymbolTableId::User, "COUNT", 0x0300);

            Assert::AreEqual (std::string ("#0 X = $4C"),     rig.RunOk ("W EXPR X").text.at (0), L"a register is its value");
            Assert::AreEqual (std::string ("#1 COUNT = $1234"), rig.RunOk ("W EXPR COUNT").text.at (0), L"a symbol is the word at it");
            Assert::AreEqual (std::string ("#2 *FB = $A5"),   rig.RunOk ("W EXPR *FB").text.at (0), L"a dereference is the byte there");

            rig.target.registers.x = 0x20;
            rig.session.GetSymbols().Add (SymbolTableId::User, "COUNT", 0x0400);

            Assert::AreEqual (std::string ("#0 X = $20"),     rig.RunOk ("WL").text.at (0), L"the register is read again");
            Assert::AreEqual (std::string ("#1 COUNT = $5678"), rig.RunOk ("WL").text.at (1), L"the symbol is followed to where it is now");

            Assert::AreEqual (std::string ("#3 ASDF = -- (ASDF is not a symbol.)"), rig.RunOk ("W EXPR ASDF").text.at (0), L"a name no symbol has is watched");
            rig.session.GetSymbols().Add (SymbolTableId::User, "ASDF", 0x0300);
            Assert::AreEqual (std::string ("#3 ASDF = $1234"), rig.RunOk ("WL").text.at (3), L"the name reads as the symbol once it is loaded");
            rig.RunFails ("W EXPR 1+", "invalid arguments");
            Assert::AreEqual (std::string ("#4 COUNT = $5678"), rig.RunOk ("W EXPR count").text.at (0), L"a symbol typed in another case is in its own");
            Assert::AreEqual (std::string ("#5 $0020 = $0000"), rig.RunOk ("W X").text.at (0), L"W alone is an address watch");
            Assert::IsTrue   (WatchHandlers::MakeScript (rig.session, WatchListKind::Watch).find ("WA EXPR *FB") != std::string::npos, L"a typed watch saves as typed");
        }



        //  P.C through P.N are P's flags in an expression, each 0 or 1.
        TEST_METHOD (TheFlagsAreNamesInAnExpression)
        {
            Rig   rig;
            Word  value = 0xFFFF;



            rig.target.registers.p = 0x81;

            Assert::IsTrue   (rig.session.TryResolveSymbol ("P.C", value));
            Assert::AreEqual ((Word) 1, value, L"the carry is set");
            Assert::IsTrue   (rig.session.TryResolveSymbol ("p.n", value));
            Assert::AreEqual ((Word) 1, value, L"N is set, in either case");
            Assert::IsTrue   (rig.session.TryResolveSymbol ("P.Z", value));
            Assert::AreEqual ((Word) 0, value, L"Z is clear");
            Assert::IsFalse  (rig.session.TryResolveSymbol ("P.Q", value), L"there is no Q flag");
        }



        TEST_METHOD (ZP_SlotsAndPointers)
        {
            Rig                       rig;
            std::vector<std::string>  list;



            rig.target.memory[0x0036] = 0xF0;
            rig.target.memory[0x0037] = 0xFD;

            Assert::AreEqual (std::string ("#0 $0036 -> $FDF0"), rig.RunOk ("ZP 36").text.at (0));
            Assert::AreEqual (std::string ("#3 $003C -> $0000"), rig.RunOk ("ZP3 3C").text.at (0), L"ZP3 fills slot 3");
            Assert::AreEqual (std::string ("#2 $0040 -> $0000"), rig.RunOk ("P2 40").text.at (0), L"P2 is ZP2");
            Assert::AreEqual (std::string ("#3 $0036 -> $FDF0"), rig.RunOk ("ZP3 36").text.at (0), L"a slot is replaced");

            list = rig.RunOk ("ZPL").text;
            Assert::AreEqual ((size_t) 3, list.size());
            Assert::IsTrue   (list[1].starts_with ("#2"), L"listed by slot");
            Assert::AreEqual (std::string ("#1 $0050 -> $0000"), rig.RunOk ("ZPA 50").text.at (0), L"ZPA takes the lowest free slot");

            Assert::AreEqual (std::string ("#3 $0036 -> $FDF0 (disabled)"), rig.RunOk ("ZPD 3").text.at (0));
            rig.RunOk ("ZPE 3");
            Assert::AreEqual (std::string ("Removed zero-page pointer 3 (0036)"), rig.RunOk ("ZPC 3").text.at (0));
            Assert::AreEqual (std::string ("No zero-page pointers."),        rig.RunOk ("ZPC *").text.at (0));
            rig.RunFails ("ZPC 9", "no such zero-page pointer");
        }



        //  ONLY ZP0-ZP7 ARE COMMANDS, so a pointer past slot 7 would save a
        //  line that does not replay. ZP and ZPA fill the lowest free slot
        //  and stop when all eight are in use.
        TEST_METHOD (ZP_StaysInTheEightSlots)
        {
            Rig  rig;



            rig.RunOk ("ZP7 10");
            Assert::AreEqual (std::string ("#0 $0020 -> $0000"), rig.RunOk ("ZPA 20").text.at (0));

            for (int slot = 1; slot < 7; ++slot)
            {
                rig.RunOk ("ZP 30");
            }

            rig.RunFails ("ZPA 40", "no free zero-page pointer");
            Assert::AreEqual ((size_t) 8, rig.RunOk ("ZPL").text.size());
        }



        //  A WORD WITH AN UNREADABLE BYTE HAS NO VALUE, rather than reading
        //  as $0000: I/O space answers nothing to a peek.
        TEST_METHOD (W_OnUnreadableMemory_HasNoValue)
        {
            Rig  rig;



            Assert::AreEqual (std::string ("#0 $C000"), rig.RunOk ("WA C000").text.at (0));
            Assert::AreEqual (std::string ("#1 $BFFF"), rig.RunOk ("WA BFFF").text.at (0), L"the high byte is at $C000");
            Assert::IsFalse  (std::get<WatchListData> (rig.Run ("WL").data).entries.at (0).value.has_value());
        }



        //  A ZERO-PAGE POINTER WRAPS WITHIN PAGE ZERO, as (zp) addressing
        //  does: the pointer at $FF takes its high byte from $00.
        TEST_METHOD (ZP_AtFF_WrapsToZero)
        {
            Rig  rig;



            rig.target.memory[0x00FF] = 0x34;
            rig.target.memory[0x0000] = 0x12;
            rig.target.memory[0x0100] = 0x99;

            Assert::AreEqual (std::string ("#0 $00FF -> $1234"), rig.RunOk ("ZP FF").text.at (0));
            Assert::AreEqual (std::string ("#0 $00FF = $9934"),  rig.RunOk ("WA FF").text.at (0), L"a watch reads the plain word");
        }



        TEST_METHOD (BM_AddListGo)
        {
            TestCpu  cpu;
            Rig      rig;
            Reply    reply;



            cpu.InitForTest();
            rig.target.instructionSet = cpu.GetInstructionSet();
            rig.target.memory[0x0400] = 0xA9;
            rig.target.memory[0x0401] = 0x41;

            Assert::AreEqual (std::string ("#0 $0400"), rig.RunOk ("BMA 400").text.at (0));
            Assert::AreEqual (std::string ("#1 $0500"), rig.RunOk ("bm 500").text.at (0));
            Assert::AreEqual ((size_t) 2, rig.RunOk ("BML").text.size());

            reply = rig.RunOk ("BMG 0");
            Assert::AreEqual ((size_t) 20, reply.text.size(), L"BMG lists code at the bookmark");
            Assert::AreEqual (std::string ("0400: A9 41    LDA  #$41"), reply.text[0]);

            rig.RunFails ("BMG 7", "no such bookmark");
            Assert::AreEqual (std::string ("BMG takes one id, not *."), rig.RunFails ("BMG *", "invalid arguments").error.detail);
            Assert::AreEqual (std::string ("Removed bookmark 1 (0500)"), rig.RunOk ("BMC 1").text.at (0));
            Assert::AreEqual (std::string ("No bookmarks."),        rig.RunOk ("BMC *").text.at (0));
        }



        TEST_METHOD (Saves_WriteScripts_ReplayRestoresTheLists)
        {
            Rig                       rig;
            std::vector<std::string>  watches;
            std::vector<std::string>  pointers;
            std::string               script;



            rig.RunOk ("WA 36");
            Assert::AreEqual (std::string ("Saved 1 watch to C:\\Work\\w.txt."), rig.RunOk ("WSAVE w.txt").text.at (0));
            rig.RunOk ("WA 3C");
            rig.RunOk ("WD 1");
            rig.RunOk ("ZP 36");
            rig.RunOk ("ZP5 3C");
            rig.RunOk ("BMA 400");
            watches  = rig.RunOk ("WL").text;
            pointers = rig.RunOk ("ZPL").text;

            Assert::AreEqual (std::string ("Saved 2 watches to C:\\Work\\w.txt."), rig.RunOk ("WSAVE w.txt").text.at (0));
            Assert::AreEqual (std::string ("WC *\nWA 0036\nWA 003C\nWD 1\n"), rig.files.PeekContent (L"C:\\Work\\w.txt"));
            rig.RunOk ("ZPSAVE z.txt");
            Assert::AreEqual (std::string ("ZPC *\nZP0 0036\nZP5 003C\n"),    rig.files.PeekContent (L"C:\\Work\\z.txt"));
            rig.RunOk ("BMSAVE b.txt");
            Assert::AreEqual (std::string ("BMC *\nBMA 0400\n"),              rig.files.PeekContent (L"C:\\Work\\b.txt"));

            rig.RunOk ("WC *");
            rig.RunOk ("WA 1234");
            rig.RunOk ("ZPC *");

            for (const wchar_t * name : { L"C:\\Work\\w.txt", L"C:\\Work\\z.txt" })
            {
                script = rig.files.PeekContent (name);

                for (size_t start = 0, end = script.find ('\n'); end != std::string::npos; start = end + 1, end = script.find ('\n', start))
                {
                    rig.RunOk (script.substr (start, end - start));
                }
            }

            Assert::IsTrue (watches  == rig.RunOk ("WL").text,  L"the replayed watches list as the saved ones did");
            Assert::IsTrue (pointers == rig.RunOk ("ZPL").text, L"the replayed pointers keep their slots");
            rig.RunFails ("WSAVE", "invalid arguments");
        }



        //  An id past the tables' range is reported as typed, not wrapped to
        //  a negative number.
        TEST_METHOD (WC_HugeId_IsReportedAsTyped)
        {
            Rig    rig;
            Reply  reply;



            reply = rig.Run ("WC 4294967295");
            Assert::AreEqual ((int) CommandStatus::Error, (int) reply.status);
            Assert::AreEqual (std::string ("There is no watch #4294967295."), reply.error.detail);
        }



        //  W with no address lists the watches, so GSSquared's layout shows
        //  the list rather than a "set" line for every existing watch.
        TEST_METHOD (W_Alone_InGSSquared_ListsTheWatches)
        {
            Rig    rig;
            Reply  reply;



            rig.RunOk ("W 36");

            reply = rig.session.ExecuteLine ("W", CommandMode::GSSquared);
            rig.session.FormatReply (reply, CommandMode::GSSquared);

            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status);
            Assert::AreEqual (std::string ("Current memory watches:"), reply.text.at (0));
        }



        //  BMG goes to one bookmark; * is not an id for it.
        TEST_METHOD (BMG_Star_IsNotAnId)
        {
            Rig    rig;
            Reply  reply;



            rig.RunOk ("BMA 400");

            reply = rig.Run ("BMG *");
            Assert::AreEqual ((int) CommandStatus::Error, (int) reply.status);
            Assert::AreEqual (std::string ("BMG takes one id, not *."), reply.error.detail);

            reply = rig.Run ("BMG");
            Assert::AreEqual (std::string ("Give a bookmark id."), reply.error.detail);
        }



        //  A plain ZP fills the lowest free slot, so a saved list replays with
        //  every pointer's id and state, next to one set by its slot.
        TEST_METHOD (ZPSAVE_PlainAndSlottedPointers_ReplayAsCommands)
        {
            Rig                       rig;
            std::vector<std::string>  pointers;
            std::string               script;



            rig.RunOk ("ZP7 300");
            rig.RunOk ("ZP 400");
            rig.RunOk ("ZP 500");
            rig.RunOk ("ZPD 1");
            pointers = rig.RunOk ("ZPL").text;

            rig.RunOk ("ZPSAVE z.txt");
            script = rig.files.PeekContent (L"C:\\Work\\z.txt");
            rig.RunOk ("ZPC *");

            for (size_t start = 0, end = script.find ('\n'); end != std::string::npos; start = end + 1, end = script.find ('\n', start))
            {
                rig.RunOk (script.substr (start, end - start));
            }

            Assert::IsTrue (pointers == rig.RunOk ("ZPL").text, L"pointers 0 and 1 replay with their ids and states");
        }



        //  A saved list writes each pointer with its ZPn slot, so the plain ZP
        //  that took slot 0 replays there too, and its disable line matches.
        TEST_METHOD (ZPSAVE_PlainPointer_SavesAsItsSlot)
        {
            Rig                       rig;
            std::vector<std::string>  pointers;
            std::string               script;



            rig.RunOk ("ZP7 3E");
            rig.RunOk ("ZP 40");
            rig.RunOk ("ZPD 0");
            pointers = rig.RunOk ("ZPL").text;

            rig.RunOk ("ZPSAVE z.txt");
            script = rig.files.PeekContent (L"C:\\Work\\z.txt");
            Assert::AreEqual (std::string ("ZPC *\nZP0 0040\nZP7 003E\nZPD 0\n"), script);

            for (size_t start = 0, end = script.find ('\n'); end != std::string::npos; start = end + 1, end = script.find ('\n', start))
            {
                rig.RunOk (script.substr (start, end - start));
            }

            Assert::IsTrue (pointers == rig.RunOk ("ZPL").text, L"the replayed pointers match the saved ones");
        }


        static constexpr Word      kBounces      = 0x2010;
        static constexpr uint32_t  kPc           = 0x2100;
        static constexpr Byte      kBouncesValue = 7;


        //  A program with the global `bounces`, an unsigned int, and a function
        //  `step` at $2100 with a local `pos`. The PC is outside `step`.
        static void LoadCInfo (Rig & rig)
        {
            DebugFile                    file;
            std::shared_ptr<CDebugInfo>  info     = std::make_shared<CDebugInfo>();
            CFunction                    step;
            CBlock                       block;
            CVariable                    bounces  = { .name = "bounces", .type = 0, .unit = 0, .scope = CVariableScope::Global };
            CVariable                    pos      = { .name = "pos",     .type = 0, .unit = 0, .scope = CVariableScope::Local };



            info->types.push_back ({ .kind = CType::Kind::Base, .name = "unsigned int", .byteSize = 2, .encoding = CBaseEncoding::Unsigned });
            info->files = { "a.c" };
            info->units.push_back ({ .name = "src/a.c", .file = 0 });

            bounces.location.kind              = CLocationKind::Expression;
            bounces.location.expression.pieces = { { .kind = CPieceKind::Address, .size = 2, .address = kBounces } };
            pos.location.kind                  = CLocationKind::Expression;
            pos.location.expression.pieces     = { { .kind = CPieceKind::Address, .size = 2, .address = kBounces } };

            info->variables.push_back (bounces);
            info->variables.push_back (pos);
            info->units[0].globals.push_back (0);
            block.variables.push_back (1);
            info->blocks.push_back (block);

            step.name   = "step";
            step.ranges = { { kPc, kPc + 0x100 } };
            step.block  = 0;
            info->functions.push_back (step);

            file.cDebugInfo = info;
            rig.session.GetFiles().SetDebugFile (std::move (file), L"C:\\Work\\prog.sys.elf");
            rig.target.memory[kBounces] = kBouncesValue;
            rig.target.registers.pc     = (Word) kPc;
        }


        static const WatchEntry & GetEntry (const Reply & reply)
        {
            const WatchListData  & list = std::get<WatchListData> (reply.data);



            Assert::AreEqual ((size_t) 1, list.entries.size(), L"the reply lists the watch");
            return list.entries[0];
        }


        //  With C debug info loaded, text with a C variable in it is a C watch:
        //  its rows are the evaluator's, its value is the first row's, and a
        //  variable is editable where a computed value has no place to write.
        //  It saves as it was typed.
        TEST_METHOD (W_ExprWithACVariableIsACWatchWithRows)
        {
            Rig                 rig;
            Reply               reply;
            const WatchEntry  * variable = nullptr;



            LoadCInfo (rig);

            reply    = rig.RunOk ("W EXPR bounces");
            variable = &GetEntry (reply);

            Assert::AreEqual ((size_t) 1, variable->cRows.size(), L"one row for a scalar");
            Assert::AreEqual (std::string ("7"), variable->valueText.value_or (""), L"the value is the first row's");
            Assert::IsTrue   (variable->error.empty());
            Assert::IsTrue   (variable->isValueEditable, L"a variable can be written");
            Assert::AreEqual (std::string ("bounces"), variable->expression);
            Assert::IsTrue   (WatchHandlers::MakeScript (rig.session, WatchListKind::Watch).find ("WA EXPR bounces") != std::string::npos, L"a C watch saves as typed");

            rig.target.memory[kBounces] = (Byte) (kBouncesValue + 1);
            reply = rig.RunOk ("WL");

            Assert::AreEqual (std::string ("8"), GetEntry (reply).valueText.value_or (""), L"WL reads the value again");
        }


        TEST_METHOD (W_ExprOfACComputedValueHasTheValueAndNoLocation)
        {
            Rig                 rig;
            Reply               reply;
            const WatchEntry  * entry = nullptr;



            LoadCInfo (rig);

            reply = rig.RunOk ("W EXPR bounces + 1");
            entry = &GetEntry (reply);

            Assert::AreEqual (std::string ("8"), entry->valueText.value_or (""));
            Assert::IsFalse  (entry->cRows.empty(), L"a computed value has a row");
            Assert::IsTrue   (entry->cRows[0].targets.empty(), L"a computed value has nowhere to write");
        }


        //  A C name that is not in scope at the PC is a C watch with the reason
        //  as its error and no value.
        TEST_METHOD (W_ExprOfACNameOutOfScopeHasItsReasonAsItsError)
        {
            Rig                 rig;
            Reply               reply;
            const WatchEntry  * entry = nullptr;



            LoadCInfo (rig);
            rig.target.registers.pc = 0x0300;

            reply = rig.RunOk ("W EXPR pos");
            entry = &GetEntry (reply);

            Assert::AreEqual (std::string ("'pos' isn't in scope here"), entry->error);
            Assert::IsFalse  (entry->valueText.has_value(), L"no value");
            Assert::IsFalse  (entry->cRows.empty(), L"the row with the reason");
            Assert::IsTrue   (entry->cRows[0].isError);

            rig.target.registers.pc = (Word) kPc;
            reply = rig.RunOk ("WL");

            Assert::IsTrue (GetEntry (reply).error.empty(), L"the name is in scope inside step");
        }


        //  Without C debug info, the same text is a symbol or an expression,
        //  never a C watch.
        TEST_METHOD (W_ExprIsNotACWatchWithoutCDebugInfo)
        {
            Rig    rig;
            Reply  reply = rig.RunOk ("W EXPR bounces");



            Assert::IsTrue  (GetEntry (reply).cRows.empty(), L"no C rows");
            Assert::IsFalse (GetEntry (reply).error.empty(), L"a name that is not a symbol has why in its error");
        }    };
}
