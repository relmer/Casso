#include "Pch.h"

#include "Debugger/AppleWinParser.h"
#include "MockExpressionContext.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinParserTests
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (AppleWinParserTests)
    {
    public:

        static AppleWinParseResult ParseOk (const std::string & line)
        {
            MockExpressionContext  context;
            AppleWinParseResult    result  = AppleWinParser::Parse (line, context);
            std::wstring           where   = TextEncoding::NarrowToWide (line);



            Assert::AreEqual ((int) ParseStatus::Ok, (int) result.status, (where + L": " + TextEncoding::NarrowToWide (result.error)).c_str());
            return result;
        }

        static AppleWinParseResult ParseFails (const std::string & line, ParseStatus status)
        {
            MockExpressionContext  context;
            AppleWinParseResult    result  = AppleWinParser::Parse (line, context);
            std::wstring           where   = TextEncoding::NarrowToWide (line);



            Assert::AreEqual ((int) status, (int) result.status, where.c_str());
            Assert::IsFalse  (result.error.empty(), where.c_str());
            return result;
        }



        //  SKIP adds a routine by name, and FADD is a name before a number.
        TEST_METHOD (SKIP_TakesASymbolBeforeAHexNumber)
        {
            MockExpressionContext  context;
            AppleWinParseResult    byName;
            AppleWinParseResult    byNumber;



            context.symbols = { { "FADD", 0xE7BE }, { "FAC", 0x009D }, { "ACC", 0x0045 } };

            for (const char * name : { "FADD", "FAC", "ACC" })
            {
                byName   = AppleWinParser::Parse (std::string ("SKIP ")  + name, context);
                byNumber = AppleWinParser::Parse (std::string ("SKIP $") + name, context);

                Assert::AreEqual (std::string (name),     byName.command.text);
                Assert::AreEqual (context.symbols[name],  byName.command.a1);
                Assert::IsTrue   (byNumber.command.text.empty());
                Assert::AreEqual ((Word) std::stoul (name, nullptr, 16), byNumber.command.a1);
            }
        }



        //  PANEL lists, opens and closes device panels; the name is kept as
        //  typed, since only the window knows which panels exist.
        TEST_METHOD (Panel_ListOpenClose)
        {
            AppleWinParseResult  open  = ParseOk ("PANEL disk");
            AppleWinParseResult  close = ParseOk ("panel close MMU");



            Assert::AreEqual ((int) DebugVerb::ListPanels, (int) ParseOk ("PANEL").command.verb);
            Assert::AreEqual ((int) DebugVerb::ListPanels, (int) ParseOk ("PANEL LIST").command.verb);
            Assert::AreEqual ((int) DebugVerb::OpenPanel,  (int) open.command.verb);
            Assert::AreEqual (std::string ("disk"),        open.command.text);
            Assert::AreEqual ((int) DebugVerb::ClosePanel, (int) close.command.verb);
            Assert::AreEqual (std::string ("MMU"),         close.command.text);
            Assert::AreEqual (std::string ("Disk II"),     ParseOk ("PANEL Disk II").command.text, L"a title may hold a space");
            Assert::AreEqual (std::string ("Disk II"),     ParseOk ("PANEL CLOSE Disk II").command.text);
            ParseFails ("PANEL CLOSE", ParseStatus::Invalid);
        }


        //  PANEL SHOW prints a panel; its name may contain a space.
        TEST_METHOD (Panel_Show_PrintsAPanel)
        {
            AppleWinParseResult  show = ParseOk ("panel show Disk II");



            Assert::AreEqual ((int) DebugVerb::ShowPanel, (int) show.command.verb);
            Assert::AreEqual (std::string ("Disk II"),    show.command.text);
            ParseFails ("PANEL SHOW", ParseStatus::Invalid);
        }


        //  A panel's title can hold a space, and FindProvider matches titles,
        //  so every word after the verb is the name.
        TEST_METHOD (Panel_NameWithSpace_IsOneName)
        {
            AppleWinParseResult  open  = ParseOk ("PANEL Disk II");
            AppleWinParseResult  close = ParseOk ("PANEL CLOSE Disk II");



            Assert::AreEqual ((int) DebugVerb::OpenPanel,  (int) open.command.verb);
            Assert::AreEqual (std::string ("Disk II"),     open.command.text);
            Assert::AreEqual ((int) DebugVerb::ClosePanel, (int) close.command.verb);
            Assert::AreEqual (std::string ("Disk II"),     close.command.text);
        }


        //  The name-first form, PANEL name CLOSE, closes the panel too.
        TEST_METHOD (Panel_NameFirstClose_ClosesPanel)
        {
            AppleWinParseResult  close  = ParseOk ("PANEL disk close");
            AppleWinParseResult  spaced = ParseOk ("PANEL Disk II CLOSE");



            Assert::AreEqual ((int) DebugVerb::ClosePanel, (int) close.command.verb);
            Assert::AreEqual (std::string ("disk"),        close.command.text);
            Assert::AreEqual ((int) DebugVerb::ClosePanel, (int) spaced.command.verb);
            Assert::AreEqual (std::string ("Disk II"),     spaced.command.text);
        }


        TEST_METHOD (Names_IgnoreCase_HexWithAndWithoutDollar)
        {
            Assert::AreEqual ((int) DebugVerb::SetReadWatchpoint, (int) ParseOk ("bpmr C019").command.verb);
            Assert::AreEqual ((Word) 0xC019,                      ParseOk ("BPMR $C019").command.a1);
            Assert::AreEqual ((Word) 0xC019,                      ParseOk ("BpMr c019").command.a1);
        }



        TEST_METHOD (Watchpoints_BeforeOrAfter)
        {
            Assert::AreEqual (std::string ("AFTER"),  ParseOk ("BPM C030").command.text);
            Assert::AreEqual (std::string ("BEFORE"), ParseOk ("BPMW 0400 before").command.text);
            Assert::AreEqual (std::string ("AFTER"),  ParseOk ("BPMR C0EC AFTER").command.text);
            Assert::AreEqual ((Word) 0x040F,          ParseOk ("BPM 400,10 BEFORE").command.a2);
            ParseFails ("BPM 400 SIDEWAYS", ParseStatus::Invalid);
        }



        TEST_METHOD (Expressions_ThroughEvaluator)
        {
            Assert::AreEqual ((Word) 0x0302, ParseOk ("BP PC+2").command.a1);
            Assert::AreEqual ((Word) 0xFC58, ParseOk ("BP HOME").command.a1);
            Assert::AreEqual ((Word) 10,     ParseOk ("BP 0n10").command.a1);
        }



        TEST_METHOD (Ranges_LengthAndLast)
        {
            AppleWinParseResult  length = ParseOk ("BPM 400,10");
            AppleWinParseResult  last   = ParseOk ("D 300:30F");
            AppleWinParseResult  single = ParseOk ("U 300");



            Assert::AreEqual ((Word) 0x0400, length.command.a1);
            Assert::AreEqual ((Word) 0x040F, length.command.a2);
            Assert::AreEqual ((Word) 0x030F, last.command.a2);
            Assert::IsTrue   (single.command.hasA1);
            Assert::IsFalse  (single.command.hasA2);
            ParseFails ("BPM 400,0", ParseStatus::Invalid);
        }



        TEST_METHOD (Run_StopSkipAndCounts)
        {
            AppleWinParseResult  go   = ParseOk ("G C600 D000,3000");
            AppleWinParseResult  bare = ParseOk ("GG");



            Assert::AreEqual ((Word) 0xC600, go.command.a1);
            Assert::AreEqual ((Word) 0xD000, go.command.a2);
            Assert::AreEqual ((Word) 0xFFFF, go.command.a3);
            Assert::IsFalse  (bare.command.hasA1);
            Assert::AreEqual ((int) DebugVerb::GoFullSpeed, (int) bare.command.verb);
            Assert::AreEqual ((uint32_t) 16, ParseOk ("T 10").command.count);
            Assert::AreEqual ((uint32_t) 1,  ParseOk ("P").command.count);
        }



        TEST_METHOD (Registers_ShowAndSet)
        {
            AppleWinParseResult  set  = ParseOk ("R A=41");
            AppleWinParseResult  pc   = ParseOk ("r pc = FA62");
            AppleWinParseResult  dec  = ParseOk ("R A 0n10");



            Assert::AreEqual ((int) DebugVerb::ShowRegisters, (int) ParseOk ("R").command.verb);
            Assert::AreEqual ((int) DebugVerb::SetRegister,   (int) set.command.verb);
            Assert::AreEqual (std::string ("A"),  set.command.text);
            Assert::AreEqual ((Word) 0x41,        set.command.a1);
            Assert::AreEqual (std::string ("PC"), pc.command.text);
            Assert::AreEqual ((Word) 0xFA62,      pc.command.a1);
            Assert::AreEqual ((Word) 10,          dec.command.a1);
            ParseFails ("R Q 1", ParseStatus::Invalid);
        }



        TEST_METHOD (Flags_FromNameOrArgument)
        {
            Assert::AreEqual (std::string ("C"), ParseOk ("CLC").command.text);
            Assert::AreEqual (std::string ("Z"), ParseOk ("RZ").command.text);
            Assert::AreEqual (std::string ("N"), ParseOk ("SN").command.text);
            Assert::AreEqual (std::string ("D"), ParseOk ("SE d").command.text);
            ParseFails ("CL Q", ParseStatus::Invalid);
        }



        TEST_METHOD (Breakpoints_ConditionsIdsAndOpcodes)
        {
            AppleWinParseResult  bpr   = ParseOk ("BPR A ! 0");
            AppleWinParseResult  bprEq = ParseOk ("BPR A 0");
            AppleWinParseResult  bpx   = ParseOk ("BPX < FA62");
            AppleWinParseResult  op    = ParseOk ("BRKOP 6C");



            Assert::AreEqual ((int) DebugVerb::SetRegisterBreakpoint,    (int) bpr.command.verb);
            Assert::AreEqual (std::string ("A!=0"),  bpr.command.expression.text);
            Assert::AreEqual (std::string ("A=0"),   bprEq.command.expression.text);
            Assert::AreEqual ((int) DebugVerb::SetConditionalBreakpoint, (int) bpx.command.verb);
            Assert::AreEqual (std::string ("PC<FA62"), bpx.command.expression.text);
            Assert::AreEqual ((Byte) 0x6C,           op.command.values.at (0));
            Assert::AreEqual ((uint32_t) 3,          ParseOk ("BPC 3").command.count);
            Assert::AreEqual (std::string ("*"),     ParseOk ("BPC *").command.text);
            Assert::AreEqual (std::string ("ALL ON"), ParseOk ("brk all on").command.text);
            Assert::AreEqual ((Word) 0x00A0,         ParseOk ("BPV A0").command.a1);
            Assert::AreEqual ((Word) 0x00AF,         ParseOk ("BPV A0,10").command.a2);
            ParseFails ("BPC x", ParseStatus::Invalid);
            ParseFails ("BPM",   ParseStatus::Invalid);
            ParseFails ("BPA",   ParseStatus::Invalid);
            ParseFails ("BPV",   ParseStatus::Invalid);
        }



        //  A register condition reads the register even with a symbol of its
        //  name, and compares with the whole value: A = 40|2 is A == $42,
        //  never (A == $40) | 2. The text stays as typed.
        TEST_METHOD (Breakpoints_ARegisterConditionComparesTheRegisterWithTheWholeValue)
        {
            MockExpressionContext  context;
            AppleWinParseResult    bpr     = ParseOk ("BPR A = 40|2");
            AppleWinParseResult    shadow  = ParseOk ("BPR X = 1");
            int32_t                value   = 0;
            std::string            error;
            HRESULT                hr      = S_OK;



            context.symbols["X"] = 0x0300;

            hr = DebugExpressionEvaluator::Evaluate (bpr.command.expression, context, value, error);
            Assert::AreEqual (S_OK, hr);
            Assert::AreEqual (0, value, L"A is $41, not 40|2");
            Assert::AreEqual (std::string ("A=40|2"), bpr.command.expression.text);

            hr = DebugExpressionEvaluator::Evaluate (shadow.command.expression, context, value, error);
            Assert::AreEqual (S_OK, hr);
            Assert::AreEqual (1, value, L"X is the register, not the symbol");
        }



        TEST_METHOD (Memory_EnterFillSearchMoveAndFiles)
        {
            AppleWinParseResult  me   = ParseOk ("ME 300 A9 41 60");
            AppleWinParseResult  mew  = ParseOk ("MEW 300 1234");
            AppleWinParseResult  fill = ParseOk ("F 300,10 EA");
            AppleWinParseResult  move = ParseOk ("M 800 300,10");
            AppleWinParseResult  load = ParseOk ("BLOAD out.bin 300");



            Assert::IsTrue   (std::vector<Byte> ({ 0xA9, 0x41, 0x60 }) == me.command.values);
            Assert::IsTrue   (std::vector<Byte> ({ 0x34, 0x12 })       == mew.command.values);
            Assert::AreEqual ((Word) 0x030F, fill.command.a2);
            Assert::AreEqual ((Byte) 0xEA,   fill.command.values.at (0));
            Assert::AreEqual ((Word) 0x0800, move.command.a3);
            Assert::AreEqual ((Word) 0x0300, move.command.a1);
            Assert::AreEqual (std::string ("out.bin"), load.command.text);
            Assert::AreEqual ((Word) 0x0300, load.command.a1);
            ParseFails ("OUT C030 1234", ParseStatus::Invalid);
            ParseFails ("BSAVE",         ParseStatus::Invalid);
        }


        //  A quoted file name keeps its spaces, and the range still follows it.
        TEST_METHOD (Memory_QuotedFileNameWithSpaces)
        {
            AppleWinParseResult  load = ParseOk ("BLOAD \"my file.bin\" 300");
            AppleWinParseResult  save = ParseOk ("BSAVE \"my file.bin\" 300,10");



            Assert::AreEqual (std::string ("my file.bin"), load.command.text);
            Assert::AreEqual ((Word) 0x0300, load.command.a1);
            Assert::AreEqual (std::string ("my file.bin"), save.command.text);
            Assert::AreEqual ((Word) 0x030F, save.command.a2);
            ParseFails ("BLOAD \"my file.bin 300", ParseStatus::Invalid);
        }



        TEST_METHOD (CorrectedForms_FromAppleWinSource)
        {
            AppleWinParseResult  fill3  = ParseOk ("F 2000 3FFF 00");
            AppleWinParseResult  mebW   = ParseOk ("MEB 300 A9 1234 60");
            AppleWinParseResult  bpa    = ParseOk ("BPA C030");
            AppleWinParseResult  change = ParseOk ("BPCHANGE 2 Es");
            AppleWinParseResult  edit   = ParseOk ("BPEDIT 1 BPR A = 41");
            AppleWinParseResult  calc   = ParseOk ("CALC 'A'+1");



            Assert::AreEqual ((Word) 0x2000, fill3.command.a1);
            Assert::AreEqual ((Word) 0x3FFF, fill3.command.a2);
            Assert::IsTrue   (std::vector<Byte> ({ 0x00 }) == fill3.command.values);

            Assert::IsTrue   (std::vector<Byte> ({ 0xA9, 0x34, 0x12, 0x60 }) == mebW.command.values);

            Assert::AreEqual ((int) DebugVerb::SetBreakpointAndWatchpoint, (int) bpa.command.verb);
            Assert::AreEqual ((int) DebugVerb::SetMemoryWatchpoint,        (int) ParseOk ("BPIO C000").command.verb);
            Assert::AreEqual ((int) DebugVerb::StepInto,                   (int) ParseOk ("TL 3").command.verb);
            Assert::AreEqual ((uint32_t) 3,                                ParseOk ("TL 3").command.count);
            Assert::AreEqual ((int) DebugVerb::DefineBytes,                (int) ParseOk ("Z 300").command.verb);
            Assert::AreEqual ((int) DebugVerb::ListData,                   (int) ParseOk ("B").command.verb);

            Assert::AreEqual ((uint32_t) 2,       change.command.count);
            Assert::AreEqual (std::string ("Es"), change.command.text);
            Assert::AreEqual ((uint32_t) 1,       edit.command.count);
            Assert::AreEqual (std::string ("BPR A = 41"), edit.command.text);
            ParseFails ("BPEDIT 1", ParseStatus::Invalid);

            Assert::AreEqual ((Word) 0x42, calc.command.a1);
            Assert::IsTrue   (calc.command.hasA1);
            ParseFails ("CALC", ParseStatus::Invalid);
        }



        TEST_METHOD (Search_ItemsAndWildcards)
        {
            AppleWinParseResult  text   = ParseOk ("S F000,1000 'Ap' \"b\" AD ? C0 3? ?1 C030");



            Assert::AreEqual ((Word) 0xF000, text.command.a1);
            Assert::IsTrue   (std::vector<Byte> ({ 0xC1, 0xF0, 0x62, 0xAD, 0x00, 0xC0, 0x30, 0x01, 0x30, 0xC0 }) == text.command.values);
            Assert::IsTrue   (std::vector<Byte> ({ 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0xFF, 0xF0, 0x0F, 0xFF, 0xFF }) == text.command.mask);
            Assert::IsTrue   (std::vector<Byte> ({ 0x00 }) == ParseOk ("SH 800,8000 ??").command.mask);
            ParseFails ("S 800,10",        ParseStatus::Invalid);
            ParseFails ("S 800,10 'open",  ParseStatus::Invalid);
        }



        TEST_METHOD (DataDirectives_NameForms)
        {
            AppleWinParseResult  plain = ParseOk ("DB 300:30F");
            AppleWinParseResult  named = ParseOk ("DW TABLE 3F0");
            AppleWinParseResult  eq    = ParseOk ("ASC GREETING = 800:80B");
            AppleWinParseResult  bare  = ParseOk ("DB");
            AppleWinParseResult  undef = ParseOk ("X 305");



            Assert::AreEqual ((Word) 0x0300,           plain.command.a1);
            Assert::IsTrue   (plain.command.text.empty());
            Assert::AreEqual (std::string ("TABLE"),    named.command.text);
            Assert::AreEqual ((Word) 0x03F0,           named.command.a1);
            Assert::AreEqual (std::string ("GREETING"), eq.command.text);
            Assert::AreEqual ((Word) 0x080B,           eq.command.a2);
            Assert::IsFalse  (bare.command.hasA1);
            Assert::AreEqual ((int) DebugVerb::RemoveData, (int) undef.command.verb);
            Assert::AreEqual ((Word) 0x0305,           undef.command.a1);
        }



        //  With two arguments the first is always the name, even when it
        //  would also evaluate; '=' may touch either side; extra tokens fail.
        TEST_METHOD (DataDirectives_NameThatEvaluatesAndEqualsForms)
        {
            for (const char * line : { "DB FACE 300", "DB A 300", "DB FACE=300", "DB FACE= 300", "DB FACE =300", "DB FACE = 300" })
            {
                AppleWinParseResult  result = ParseOk (line);
                std::wstring         where  (line, line + strlen (line));



                Assert::IsTrue   (result.command.text == "FACE" || result.command.text == "A", where.c_str());
                Assert::IsTrue   (result.command.hasA1, where.c_str());
                Assert::AreEqual ((Word) 0x0300, result.command.a1, where.c_str());
            }

            ParseFails ("DB TABLE 300 310",   ParseStatus::Invalid);
            ParseFails ("DB TABLE = 300 310", ParseStatus::Invalid);
            ParseFails ("DB = 300",           ParseStatus::Invalid);
        }



        //  A block name made of hex digits is still a name when an address
        //  follows it.
        TEST_METHOD (DataDirectives_HexDigitNameBeforeAnAddress)
        {
            AppleWinParseResult  eq    = ParseOk ("ASC ADD = 800:80B");
            AppleWinParseResult  named = ParseOk ("DW BEEF 3F0");



            Assert::AreEqual (std::string ("ADD"),  eq.command.text);
            Assert::AreEqual ((Word) 0x0800,        eq.command.a1);
            Assert::AreEqual ((Word) 0x080B,        eq.command.a2);
            Assert::AreEqual (std::string ("BEEF"), named.command.text);
            Assert::AreEqual ((Word) 0x03F0,        named.command.a1);
        }



        //  A $ or # prefix is not a digit: $41 and #41 search for one byte.
        TEST_METHOD (Search_PrefixedByteIsOneByte)
        {
            Assert::IsTrue (std::vector<Byte> ({ 0x41 })       == ParseOk ("S 300,100 $41").command.values);
            Assert::IsTrue (std::vector<Byte> ({ 0x41 })       == ParseOk ("S 300,100 #41").command.values);
            Assert::IsTrue (std::vector<Byte> ({ 0x41, 0x01 }) == ParseOk ("S 300,100 $141").command.values);
        }



        TEST_METHOD (Symbols_TableSubcommands)
        {
            AppleWinParseResult  load = ParseOk ("SYMUSER LOAD \"game.sym\",800");



            Assert::AreEqual ((int) DebugVerb::ShowSymbolInfo, (int) ParseOk ("SYM").command.verb);
            Assert::AreEqual ((int) DebugVerb::ClearSymbols,   (int) ParseOk ("SYMASM clear").command.verb);
            Assert::AreEqual ((int) DebugVerb::EnableSymbols,  (int) ParseOk ("SYMMAIN OFF").command.verb);
            Assert::AreEqual ((uint32_t) 0,                    ParseOk ("SYMMAIN OFF").command.count);
            Assert::AreEqual ((uint32_t) 1,                    ParseOk ("SYMMAIN on").command.count);
            Assert::AreEqual ((int) DebugVerb::LoadSymbols,    (int) load.command.verb);
            Assert::AreEqual (std::string ("\"game.sym\",800"), load.command.text);
            Assert::AreEqual ((int) DebugVerb::SaveSymbols,    (int) ParseOk ("SYMUSER SAVE \"out.sym\"").command.verb);
            Assert::AreEqual ((int) DebugVerb::RemoveSymbol,   (int) ParseOk ("SYM ~ LIFE").command.verb);
            Assert::AreEqual ((int) DebugVerb::LookupSymbol,   (int) ParseOk ("SYM game.sym").command.verb);
            ParseFails ("SYMUSER LOAD", ParseStatus::Invalid);
        }



        TEST_METHOD (Shorthand_ListAndMove)
        {
            AppleWinParseResult  list = ParseOk ("300L");
            AppleWinParseResult  move = ParseOk ("4000<2000.3FFFM");



            Assert::AreEqual ((int) DebugVerb::Disassemble, (int) list.command.verb);
            Assert::AreEqual ((Word) 0x0300,                list.command.a1);
            Assert::AreEqual ((int) DebugVerb::MoveMemory,  (int) move.command.verb);
            Assert::AreEqual ((Word) 0x4000,                move.command.a3);
            Assert::AreEqual ((Word) 0x2000,                move.command.a1);
            Assert::AreEqual ((Word) 0x3FFF,                move.command.a2);
            ParseFails ("FROG",  ParseStatus::Unknown);
            ParseFails ("FROGL", ParseStatus::Unknown);
        }



        //  A move whose source range ends before its start fails to parse, as M
        //  does, and is not run as a one-byte move.
        TEST_METHOD (Shorthand_MoveWithAReversedRangeIsRefused)
        {
            AppleWinParseResult  move = ParseFails ("300<2000.1000M", ParseStatus::Invalid);



            Assert::AreEqual (std::string ("The range ends at $1000, before its start at $2000."), move.error);
        }



        TEST_METHOD (Shorthand_DepositAndGo)
        {
            AppleWinParseResult  deposit = ParseOk ("300:60");
            AppleWinParseResult  spaced  = ParseOk ("300: A9 00");
            AppleWinParseResult  go      = ParseOk ("300G");



            Assert::AreEqual ((int) DebugVerb::EnterBytes, (int) deposit.command.verb);
            Assert::AreEqual ((Word) 0x0300,               deposit.command.a1);
            Assert::IsTrue   (std::vector<Byte> ({ 0x60 }) == deposit.command.values);
            Assert::IsTrue   (std::vector<Byte> ({ 0xA9, 0x00 }) == spaced.command.values);
            Assert::AreEqual ((int) DebugVerb::Go,         (int) go.command.verb);
            Assert::AreEqual ((Word) 0x0300,               go.command.a3);
        }



        TEST_METHOD (Lists_AddressesIdsAndSlots)
        {
            AppleWinParseResult  zp = ParseOk ("ZP3 36");



            Assert::AreEqual ((Word) 0x0036,  ParseOk ("WA 36").command.a1);
            Assert::AreEqual ((uint32_t) 3,   zp.command.count);
            Assert::AreEqual ((Word) 0x0036,  zp.command.a1);
            Assert::AreEqual ((uint32_t) 2,   ParseOk ("BMC 2").command.count);
            Assert::AreEqual (std::string ("*"), ParseOk ("WC *").command.text);
        }



        TEST_METHOD (Symbols_LookupAddRemoveLoad)
        {
            AppleWinParseResult  add = ParseOk ("SYM LIFE = 300");



            Assert::AreEqual ((int) DebugVerb::AddSymbol,    (int) add.command.verb);
            Assert::AreEqual (std::string ("LIFE"),          add.command.text);
            Assert::AreEqual ((Word) 0x0300,                 add.command.a1);
            Assert::AreEqual ((int) DebugVerb::RemoveSymbol, (int) ParseOk ("SYM ! LIFE").command.verb);
            Assert::AreEqual ((int) DebugVerb::LookupSymbol, (int) ParseOk ("SYM HOME").command.verb);
        }



        TEST_METHOD (Symbols_AddOrRemoveWithoutAName_SaysWhy)
        {
            ParseFails ("SYM = 300", ParseStatus::Invalid);
            ParseFails ("SYM !",     ParseStatus::Invalid);
            ParseFails ("SYM ~",     ParseStatus::Invalid);
        }



        //  A file name is the rest of the line as typed, so its spaces and
        //  tabs survive.
        TEST_METHOD (FileNamesKeepTheirSpacing)
        {
            Assert::AreEqual (std::string ("my  syms.sym"),   ParseOk ("SYM LOAD my  syms.sym").command.text);
            Assert::AreEqual (std::string ("a\tb.sym"),       ParseOk ("SYM SAVE a\tb.sym").command.text);
            Assert::AreEqual (std::string ("\"trace  one.txt\""), ParseOk ("HISTORY SAVE \"trace  one.txt\"").command.text);
            Assert::AreEqual (std::string ("LDA  #$41"),     ParseOk ("HISTORY FIND BACK CASE FROM 99 MAX 3 LIMIT 5 LDA  #$41").command.text);
        }



        //  HISTORY SAVE's file name is one word, or has quotation marks. Any
        //  other word is an option or an error, so a part of a name is never
        //  taken for an option, or an option for a part of the name.
        TEST_METHOD (Engine_HistorySaveFileName)
        {
            AppleWinParseResult  quoted = ParseOk ("HISTORY SAVE \"my skip run.txt\" SKIP CALLS");
            AppleWinParseResult  option = ParseOk ("HISTORY SAVE \"a.txt SKIP CALLS\"");



            Assert::AreEqual (std::string ("\"my skip run.txt\""), quoted.command.text);
            Assert::IsTrue   (quoted.command.traceSkip.areCallsSkipped);

            Assert::AreEqual (std::string ("\"a.txt SKIP CALLS\""), option.command.text);
            Assert::IsFalse  (option.command.traceSkip.areCallsSkipped);

            ParseFails ("HISTORY SAVE my trace.txt",        ParseStatus::Invalid);
            ParseFails ("HISTORY SAVE \"my trace.txt",      ParseStatus::Invalid);
            ParseFails ("HISTORY SAVE \"\"",                ParseStatus::Invalid);
            ParseFails ("HISTORY SAVE \"a.txt\"b LAST",     ParseStatus::Invalid);
            ParseFails ("HISTORY SAVE trace.txt a:b",       ParseStatus::Invalid);
            ParseFails ("HISTORY SAVE trace.txt SKIP",      ParseStatus::Invalid);
            ParseFails ("HISTORY SAVE trace.txt COLUMNS",   ParseStatus::Invalid);
            ParseFails ("HISTORY SAVE trace.txt CYCLES",    ParseStatus::Invalid);
        }



        //  The options are the same in any order, with spaces beside a list's
        //  commas or without them.
        TEST_METHOD (Engine_HistorySaveOptionsInAnyOrder)
        {
            std::vector<TraceSkip::Range>  routines = { { 0x0400, 0x0400 }, { 0xF800, 0xFFFF } };



            for (const char * line : { "HISTORY SAVE t.txt SKIP $400,$F800.$FFFF COLUMNS PC,INSTR LAST COLLAPSE",
                                       "HISTORY SAVE t.txt LAST COLLAPSE COLUMNS PC, INSTR SKIP $400, $F800:$FFFF",
                                       "HISTORY SAVE  t.txt  COLLAPSE  LAST  SKIP  $400 ,$F800.$FFFF  COLUMNS  PC , INSTR" })
            {
                AppleWinParseResult  result = ParseOk (line);



                Assert::AreEqual (std::string ("t.txt"),    result.command.text);
                Assert::AreEqual (std::string ("PC,INSTR"), result.command.columns.FormatShown());
                Assert::IsTrue   (result.command.traceSkip.routines == routines);
                Assert::IsTrue   (result.command.isFromLastStop);
                Assert::IsTrue   (result.command.isCollapsed);
            }

            ParseFails ("HISTORY SAVE t.txt LAST MARKS",       ParseStatus::Invalid);
            ParseFails ("HISTORY SAVE t.txt 1:2 COUNT 5",      ParseStatus::Invalid);
            ParseFails ("HISTORY SAVE t.txt SKIP $400, LAST",  ParseStatus::Invalid);

            Assert::IsTrue  (ParseOk ("HISTORY SAVE t.txt CPU z80 LAST").command.traceSkip.processor  == DebugProcessor::Z80);
            Assert::IsTrue  (ParseOk ("HISTORY SAVE t.txt LAST CPU 6502").command.traceSkip.processor == DebugProcessor::M6502);
            Assert::IsFalse (ParseOk ("HISTORY SAVE t.txt LAST").command.traceSkip.processor.has_value());
            ParseFails ("HISTORY SAVE t.txt CPU",              ParseStatus::Invalid);
            ParseFails ("HISTORY SAVE t.txt CPU LAST",         ParseStatus::Invalid);
        }



        //  HISTORY SAVE's span is from:to in cycles, with either side left
        //  out, or LAST.
        TEST_METHOD (Engine_HistorySaveSpan)
        {
            AppleWinParseResult  both  = ParseOk ("HISTORY SAVE \"trace one.txt\" 100:2000");
            AppleWinParseResult  open  = ParseOk ("HISTORY SAVE trace.txt 100:");
            AppleWinParseResult  start = ParseOk ("HISTORY SAVE trace.txt :2000");
            AppleWinParseResult  last  = ParseOk ("HISTORY SAVE trace.txt last");
            AppleWinParseResult  name  = ParseOk ("HISTORY SAVE 100:200");



            Assert::AreEqual (std::string ("\"trace one.txt\""), both.command.text);
            Assert::AreEqual ((uint64_t) 100,                both.command.fromCycle.value());
            Assert::AreEqual ((uint64_t) 2000,               both.command.toCycle.value());

            Assert::AreEqual ((uint64_t) 100,                open.command.fromCycle.value());
            Assert::IsFalse  (open.command.toCycle.has_value());

            Assert::IsFalse  (start.command.fromCycle.has_value());
            Assert::AreEqual ((uint64_t) 2000,               start.command.toCycle.value());

            Assert::AreEqual (std::string ("trace.txt"),     last.command.text);
            Assert::IsTrue   (last.command.isFromLastStop);

            Assert::AreEqual (std::string ("100:200"),       name.command.text, L"one word is the file name");
            Assert::IsFalse  (name.command.fromCycle.has_value());
        }



        TEST_METHOD (Engine_HistorySaveSkip)
        {
            AppleWinParseResult  name = ParseOk ("HISTORY SAVE skip SKIP calls");



            Assert::AreEqual (std::string ("skip"), name.command.text, L"the first word is the file name");
            Assert::IsTrue   (name.command.traceSkip.areCallsSkipped);

            ParseFails ("HISTORY SAVE trace.txt SKIP NOSUCHNAME",   ParseStatus::Invalid);
            ParseFails ("HISTORY SAVE trace.txt SKIP $0400,",       ParseStatus::Invalid);
            ParseFails ("HISTORY SAVE trace.txt SKIP $0500.$0400",  ParseStatus::Invalid);
        }



        TEST_METHOD (Engine_HistorySaveColumns)
        {
            AppleWinParseResult  chosen  = ParseOk ("HISTORY SAVE \"my trace.txt\" LAST columns pc,Instr,a COLLAPSE IF X == 0");
            AppleWinParseResult  plain   = ParseOk ("HISTORY SAVE trace.txt");
            AppleWinParseResult  off     = ParseOk ("HISTORY SAVE trace.txt COLUMNS CYCLES,PC CYCLES OFF");
            AppleWinParseResult  name    = ParseOk ("HISTORY SAVE columns");



            Assert::AreEqual (std::string ("PC,INSTR,A"),    chosen.command.columns.FormatShown());
            Assert::AreEqual (std::string ("\"my trace.txt\""), chosen.command.text);
            Assert::IsTrue   (chosen.command.isFromLastStop);
            Assert::IsTrue   (chosen.command.isCollapsed);
            Assert::IsFalse  (chosen.command.expression.IsEmpty());

            Assert::IsTrue   (plain.command.columns == TraceColumns(), L"the default ones");
            Assert::AreEqual ((int) TraceCycleColumn::Off, (int) off.command.cycleColumn);

            Assert::AreEqual (std::string ("columns"), name.command.text, L"a lone word is the file name");

            ParseFails ("HISTORY SAVE trace.txt COLUMNS PC,Q", ParseStatus::Invalid);
            ParseFails ("HISTORY SAVE trace.txt COLUMNS PC,PC", ParseStatus::Invalid);
            ParseFails ("HISTORY SAVE trace.txt COLUMNS -PC,A", ParseStatus::Invalid);
            ParseFails ("HISTORY SAVE trace.txt COLUMNS PC,", ParseStatus::Invalid);
            ParseFails ("HISTORY SAVE trace.txt COLUMNS CYCLES CYCLES OFF", ParseStatus::Invalid);
        }



        TEST_METHOD (Engine_HistorySaveRangesAndCycleColumn)
        {
            AppleWinParseResult  hits      = ParseOk ("HISTORY SAVE \"trace one.txt\" HITS");
            AppleWinParseResult  hitsOf    = ParseOk ("HISTORY SAVE trace.txt hits 3");
            AppleWinParseResult  frames    = ParseOk ("HISTORY SAVE trace.txt FRAMES 5");
            AppleWinParseResult  count     = ParseOk ("HISTORY SAVE trace.txt count 1000");
            AppleWinParseResult  marks     = ParseOk ("HISTORY SAVE trace.txt MARKS");
            AppleWinParseResult  off       = ParseOk ("HISTORY SAVE trace.txt CYCLES OFF");
            AppleWinParseResult  from0     = ParseOk ("HISTORY SAVE trace.txt LAST CYCLES FROM0");
            AppleWinParseResult  both      = ParseOk ("HISTORY SAVE trace.txt MARKS cycles off");
            AppleWinParseResult  other     = ParseOk ("HISTORY SAVE trace.txt COUNT 20 CYCLES FROM0");
            AppleWinParseResult  name      = ParseOk ("HISTORY SAVE hits");
            AppleWinParseResult  cycles    = ParseOk ("HISTORY SAVE cycles CYCLES off");



            Assert::AreEqual ((int) HistoryRange::Hits,   (int) hits.command.historyRange);
            Assert::AreEqual (std::string ("\"trace one.txt\""), hits.command.text);
            Assert::IsFalse  (hits.command.rangeArgument.has_value());

            Assert::AreEqual ((int) HistoryRange::Hits,   (int) hitsOf.command.historyRange);
            Assert::AreEqual ((uint64_t) 3,               hitsOf.command.rangeArgument.value());
            Assert::AreEqual (std::string ("trace.txt"),  hitsOf.command.text);

            Assert::AreEqual ((int) HistoryRange::Frames, (int) frames.command.historyRange);
            Assert::AreEqual ((uint64_t) 5,               frames.command.rangeArgument.value());

            Assert::AreEqual ((int) HistoryRange::Count,  (int) count.command.historyRange);
            Assert::AreEqual ((uint64_t) 1000,            count.command.rangeArgument.value());

            Assert::AreEqual ((int) HistoryRange::Marks,  (int) marks.command.historyRange);
            Assert::AreEqual (std::string ("trace.txt"),  marks.command.text);

            Assert::AreEqual ((int) TraceCycleColumn::Off,           (int) off.command.cycleColumn);
            Assert::AreEqual ((int) HistoryRange::None,              (int) off.command.historyRange);
            Assert::AreEqual (std::string ("trace.txt"),             off.command.text);

            Assert::AreEqual ((int) TraceCycleColumn::FromFirstLine, (int) from0.command.cycleColumn);
            Assert::IsTrue   (from0.command.isFromLastStop,                  L"a cycle span still follows the column option");

            Assert::AreEqual ((int) HistoryRange::Marks,             (int) both.command.historyRange);
            Assert::AreEqual ((int) TraceCycleColumn::Off,           (int) both.command.cycleColumn);

            Assert::AreEqual ((int) HistoryRange::Count,             (int) other.command.historyRange);
            Assert::AreEqual ((int) TraceCycleColumn::FromFirstLine, (int) other.command.cycleColumn);

            Assert::AreEqual (std::string ("hits"),         name.command.text,   L"one word is the file name");
            Assert::AreEqual ((int) HistoryRange::None,     (int) name.command.historyRange);
            Assert::AreEqual (std::string ("cycles"),       cycles.command.text, L"the first word is the file name");
            Assert::AreEqual ((int) TraceCycleColumn::Off,  (int) cycles.command.cycleColumn);

            ParseFails ("HISTORY SAVE t FRAMES 0", ParseStatus::Invalid);
            ParseFails ("HISTORY SAVE t COUNT 0",  ParseStatus::Invalid);
        }



        TEST_METHOD (Engine_HistorySaveFilterAndCollapse)
        {
            AppleWinParseResult  both    = ParseOk ("HISTORY SAVE \"trace one.txt\" LAST COLLAPSE IF A == 0");
            AppleWinParseResult  only    = ParseOk ("HISTORY SAVE trace.txt collapse");
            AppleWinParseResult  name    = ParseOk ("HISTORY SAVE collapse");



            Assert::AreEqual (std::string ("\"trace one.txt\""), both.command.text);
            Assert::IsTrue   (both.command.isFromLastStop);
            Assert::IsTrue   (both.command.isCollapsed);
            Assert::IsFalse  (both.command.expression.IsEmpty(), L"the IF condition is parsed");

            Assert::AreEqual (std::string ("trace.txt"), only.command.text);
            Assert::IsTrue   (only.command.isCollapsed);
            Assert::IsTrue   (only.command.expression.IsEmpty());

            Assert::AreEqual (std::string ("collapse"), name.command.text, L"a lone word is the file name");
            Assert::IsFalse  (name.command.isCollapsed);

            ParseFails ("HISTORY SAVE trace.txt IF ",   ParseStatus::Invalid);
            ParseFails ("HISTORY SAVE trace.txt IF ((", ParseStatus::Invalid);
        }



        TEST_METHOD (Engine_HistoryMark)
        {
            AppleWinParseResult  start = ParseOk ("HISTORY MARK START");
            AppleWinParseResult  end   = ParseOk ("history mark end 1234");
            AppleWinParseResult  clear = ParseOk ("HISTORY MARK CLEAR");



            Assert::AreEqual ((int) DebugVerb::MarkHistory,  (int) start.command.verb);
            Assert::AreEqual ((int) HistoryMark::Start,      (int) start.command.historyMark);
            Assert::IsFalse  (start.command.fromCycle.has_value());

            Assert::AreEqual ((int) HistoryMark::End,        (int) end.command.historyMark);
            Assert::AreEqual ((uint64_t) 1234,               end.command.fromCycle.value());

            Assert::AreEqual ((int) HistoryMark::Clear,      (int) clear.command.historyMark);

            ParseFails ("HISTORY MARK",           ParseStatus::Invalid);
            ParseFails ("HISTORY MARK MIDDLE",    ParseStatus::Invalid);
            ParseFails ("HISTORY MARK START 1F",  ParseStatus::Invalid);
            ParseFails ("HISTORY MARK START 1 2", ParseStatus::Invalid);
            ParseFails ("HISTORY MARK CLEAR 1",   ParseStatus::Invalid);
        }



        TEST_METHOD (Engine_History)
        {
            AppleWinParseResult  bare   = ParseOk ("HISTORY");
            AppleWinParseResult  on     = ParseOk ("history on");
            AppleWinParseResult  off    = ParseOk ("HISTORY OFF");
            AppleWinParseResult  save   = ParseOk ("HISTORY SAVE trace.txt");
            AppleWinParseResult  window = ParseOk ("HISTORY 99990 25");
            AppleWinParseResult  from   = ParseOk ("HISTORY 100");



            Assert::AreEqual ((int) DebugVerb::ShowHistory, (int) bare.command.verb);
            Assert::IsFalse  (bare.command.fromCycle.has_value());
            Assert::AreEqual ((uint32_t) 0,                 bare.command.count);

            Assert::AreEqual ((int) DebugVerb::SetHistory,  (int) on.command.verb);
            Assert::AreEqual ((uint32_t) 1,                 on.command.count);
            Assert::AreEqual ((int) DebugVerb::SetHistory,  (int) off.command.verb);
            Assert::AreEqual ((uint32_t) 0,                 off.command.count);

            Assert::AreEqual ((int) DebugVerb::SaveHistory, (int) save.command.verb);
            Assert::AreEqual (std::string ("trace.txt"),    save.command.text);

            Assert::AreEqual ((int) DebugVerb::ShowHistory, (int) window.command.verb);
            Assert::AreEqual ((uint64_t) 99990,             window.command.fromCycle.value(), L"cycles are decimal and pass 16 bits");
            Assert::AreEqual ((uint32_t) 25,                window.command.count);
            Assert::AreEqual ((uint64_t) 100,               from.command.fromCycle.value());
            Assert::AreEqual ((uint32_t) 0,                 from.command.count);

            ParseFails ("HISTORY SAVE",       ParseStatus::Invalid);
            ParseFails ("HISTORY SAVE t 9:9", ParseStatus::Invalid);
            ParseFails ("HISTORY 1F",         ParseStatus::Invalid);
            ParseFails ("HISTORY 10 0",       ParseStatus::Invalid);
            ParseFails ("HISTORY 10 20 30",   ParseStatus::Invalid);
            ParseFails ("HISTORY ON NOW",     ParseStatus::Invalid);
        }



        TEST_METHOD (Engine_ModePauseBudget)
        {
            AppleWinParseResult  mode   = ParseOk ("MODE monitor");
            AppleWinParseResult  budget = ParseOk ("BUDGET 5000000");



            Assert::AreEqual ((int) DebugVerb::SetMode,     (int) mode.command.verb);
            Assert::AreEqual ((int) CommandMode::Monitor,   (int) mode.command.mode);
            Assert::AreEqual ((int) DebugVerb::ShowMode,    (int) ParseOk ("MODE").command.verb);
            Assert::AreEqual ((int) DebugVerb::Pause,       (int) ParseOk ("PAUSE").command.verb);
            Assert::AreEqual ((uint32_t) 5000000,           budget.command.count);
            Assert::AreEqual ((uint32_t) 0,                 ParseOk ("BUDGET 0").command.count);
            ParseFails ("MODE sideways", ParseStatus::Invalid);
            ParseFails ("BUDGET C000",   ParseStatus::Invalid);
        }



        TEST_METHOD (Engine_CallsAndCallsMode)
        {
            AppleWinParseResult  walk = ParseOk ("calls mode walk");



            Assert::AreEqual ((int) DebugVerb::ShowCallStack,    (int) ParseOk ("CALLS").command.verb);
            Assert::AreEqual ((int) DebugVerb::SetCallStackMode, (int) walk.command.verb);
            Assert::AreEqual (std::string ("WALK"),              walk.command.text);
            Assert::AreEqual (std::string ("RECORDED"),          ParseOk ("CALLS MODE RECORDED").command.text);
            Assert::AreEqual (std::string ("HYBRID"),            ParseOk ("CALLS MODE Hybrid").command.text);
            Assert::AreEqual ((int) DebugVerb::SetCallStackMode, (int) ParseOk ("CALLS MODE").command.verb);
            Assert::IsTrue   (ParseOk ("CALLS MODE").command.text.empty(), L"CALLS MODE alone only reports");
            ParseFails ("CALLS MODE GUESS",      ParseStatus::Invalid);
            ParseFails ("CALLS 300",             ParseStatus::Invalid);
            ParseFails ("CALLS MODE WALK EXTRA", ParseStatus::Invalid);
        }



        //  A number too large for its field is an error reply, never an
        //  exception out of the parser: nothing above it would catch one.
        //  A skip range of one address is that address alone; a range whose
        //  end is below its start is an error.
        //  The names are in capitals; the "and" joining them is not.
        TEST_METHOD (ModeAndOutput_ListTheNamesOnAnError)
        {
            Assert::AreEqual (std::string ("The modes are APPLEWIN, MONITOR, GSSQUARED, WINDBG, and CASSO."),
                              ParseFails ("MODE FROB", ParseStatus::Invalid).error);
            Assert::AreEqual (std::string ("The output formats are APPLEWIN, MONITOR, GSSQUARED, WINDBG, and CASSO."),
                              ParseFails ("OUTPUT FROB", ParseStatus::Invalid).error);
        }

        TEST_METHOD (Go_SkipRangeOfOneAddress)
        {
            DebugCommand  command = ParseOk ("G FFFF 300").command;



            Assert::IsTrue   (command.hasA2 && command.hasA3);
            Assert::AreEqual ((Word) 0x0300, command.a2);
            Assert::AreEqual ((Word) 0x0300, command.a3, L"the range ends where it starts");
            Assert::AreEqual ((Word) 0x03FF, ParseOk ("GG FFFF 300:3FF").command.a3);
            ParseFails ("G FFFF 400:300", ParseStatus::Invalid);
        }

        TEST_METHOD (NumbersTooLargeForTheirField_AreErrors)
        {
            MockExpressionContext  context;



            Assert::AreEqual ((uint32_t) 4294967295, ParseOk ("BUDGET 4294967295").command.count, L"the largest budget");
            ParseFails ("BUDGET 4294967296",         ParseStatus::Invalid);
            ParseFails ("BUDGET 99999999999999999999", ParseStatus::Invalid);
            Assert::AreEqual ((uint32_t) 4294967295, ParseOk ("BPC 4294967295").command.count, L"the largest id");
            ParseFails ("BPC 4294967296",             ParseStatus::Invalid);
            ParseFails ("BPD 99999999999999999999",   ParseStatus::Invalid);
            Assert::AreEqual ((uint32_t) 12, ParseOk ("BP main.s:12").command.count);
            Assert::AreNotEqual ((int) ParseStatus::Ok, (int) AppleWinParser::Parse ("BP main.s:99999999999", context).status, L"a source line past 32 bits");
        }

        //  A command missing its arguments says what it takes.
        TEST_METHOD (MissingArguments_SayWhatTheCommandTakes)
        {
            Assert::AreEqual (std::string ("ME needs an address and one or more values."),    ParseFails ("ME 300",    ParseStatus::Invalid).error);
            Assert::AreEqual (std::string ("MEB needs an address and one or more values."),   ParseFails ("MEB",       ParseStatus::Invalid).error);
            Assert::AreEqual (std::string ("MEW needs an address and one or more values."),   ParseFails ("mew 300",   ParseStatus::Invalid).error);
            Assert::AreEqual (std::string ("PATCH needs an address and one or more values."), ParseFails ("PATCH 300", ParseStatus::Invalid).error);
            Assert::AreEqual (std::string ("F needs a range and one or more values."),        ParseFails ("F 300:310", ParseStatus::Invalid).error);
            Assert::AreEqual (std::string ("OUT needs an address and one or more values."),   ParseFails ("OUT",       ParseStatus::Invalid).error);
            Assert::AreEqual (std::string ("SYM name = addr needs a name."),                  ParseFails ("SYM = 300", ParseStatus::Invalid).error);
            Assert::AreEqual (std::string ("SYM ! needs the name of the symbol to remove."),  ParseFails ("SYM !",     ParseStatus::Invalid).error);
        }

        //  F start end value takes an end at or after the start, so a value
        //  in the end's place is not read as a one-byte fill.
        TEST_METHOD (FillThreeArgumentForm_EndBeforeStartFails)
        {
            AppleWinParseResult  fill = ParseOk ("F 300 3FF EA");



            Assert::AreEqual ((int) 0x300, (int) fill.command.a1);
            Assert::AreEqual ((int) 0x3FF, (int) fill.command.a2);
            Assert::AreEqual (std::string ("F's end address $00AA is before its start $0300."), ParseFails ("F 300 AA BB", ParseStatus::Invalid).error);
        }

        TEST_METHOD (UnknownWindowOnlyAndNotAvailable)
        {
            MockExpressionContext  context;



            ParseFails ("FROB",  ParseStatus::Unknown);
            ParseFails ("HGR",   ParseStatus::WindowOnly);
            ParseFails ("SHR",   ParseStatus::NotAvailable);

            Assert::AreEqual (std::string ("HGR needs the debugger window."), AppleWinParser::Parse ("hgr", context).error);
            Assert::AreEqual ((int) ParseStatus::Empty, (int) AppleWinParser::Parse ("   ", context).status);
        }



        TEST_METHOD (TextArguments_KeepRestOfLine)
        {
            Assert::AreEqual (std::string ("hello,  world"), ParseOk ("ECHO hello,  world").command.text);
            Assert::AreEqual (std::string ("C:\\disks"),     ParseOk ("CD C:\\disks").command.text);
            Assert::AreEqual (std::string ("script.txt"),    ParseOk ("RUN script.txt").command.text);
            Assert::AreEqual (std::string ("Bp.txt"),        ParseOk ("BPSAVE Bp.txt").command.text);
            Assert::AreEqual (std::string ("ALL ON"),        ParseOk ("BRK all on").command.text);
        }



        //  A memory range that is reversed or wraps past $FFFF covers no
        //  bytes, so every command taking one reports it.
        TEST_METHOD (MemoryRange_ReversedOrWrappingIsAnError)
        {
            ParseFails ("D 310:300",           ParseStatus::Invalid);
            ParseFails ("D FFF0,20",           ParseStatus::Invalid);
            ParseFails ("U 310:300",           ParseStatus::Invalid);
            ParseFails ("F 310:300 0",         ParseStatus::Invalid);
            ParseFails ("S 310:300 41",        ParseStatus::Invalid);
            ParseFails ("BSAVE f.bin 310:300", ParseStatus::Invalid);
            Assert::AreEqual ((Word) 0xFFFF, ParseOk ("D FFF0,10").command.a2);
            Assert::AreEqual ((Word) 0x0300, ParseOk ("D 300:300").command.a2);
        }


        //  A reversed range, or a length that runs past $FFFF, could never
        //  match an access, so it is an error rather than a dead entry.
        TEST_METHOD (BreakpointRange_ReversedOrWrappingIsAnError)
        {
            ParseFails ("BP 400:300",   ParseStatus::Invalid);
            ParseFails ("BP FFF0,20",   ParseStatus::Invalid);
            ParseFails ("BPM 400:300",  ParseStatus::Invalid);
            ParseFails ("BPMW FFF0,20", ParseStatus::Invalid);
            Assert::AreEqual ((Word) 0xFFFF, ParseOk ("BP FFF0,10").command.a2);
        }


        //  Arguments past the ones a command reads are an error, not dropped.
        TEST_METHOD (BreakpointCommands_ExtraArgumentsAreAnError)
        {
            ParseFails ("BPA 300 400",     ParseStatus::Invalid);
            ParseFails ("BPA 300 IF A=1",  ParseStatus::Invalid);
            ParseFails ("BPA 300 BEFORE",  ParseStatus::Invalid);
            ParseFails ("BPC 1 2",         ParseStatus::Invalid);
            ParseFails ("BPD 1 2",         ParseStatus::Invalid);
            ParseFails ("BPE 1 2",         ParseStatus::Invalid);
            ParseFails ("BP 300 IF(A=41)", ParseStatus::Invalid);
            ParseFails ("BP 300 IFA=41",   ParseStatus::Invalid);
            ParseOk    ("BP 300 IF A=1");
            ParseOk    ("BPA 300");
        }


        //  BP with several addresses is one breakpoint; the first is a1.
        TEST_METHOD (Breakpoint_SeveralAddressesAreOneBreakpoint)
        {
            DebugCommand  command = ParseOk ("BP 300 400 500 IF A=1").command;



            Assert::AreEqual ((Word) 0x300, command.a1);
            Assert::AreEqual ((size_t) 2, command.moreAddresses.size());
            Assert::AreEqual ((Word) 0x500, command.moreAddresses[1]);
            ParseFails ("BP 300:310 400", ParseStatus::Invalid);
        }


        //  BPEDIT and BPCHANGE act on one entry; * would lose the definition.
        TEST_METHOD (EditAndChange_StarIsAnError)
        {
            ParseFails ("BPEDIT * BP 300", ParseStatus::Invalid);
            ParseFails ("BPCHANGE * e",    ParseStatus::Invalid);
            Assert::AreEqual (std::string ("BP 300"), ParseOk ("BPEDIT 1 BP 300").command.text);
        }


        //  BPR takes a register; any other word is an error.
        TEST_METHOD (RegisterBreakpoint_UnknownRegisterIsAnError)
        {
            ParseFails ("BPR Q=1", ParseStatus::Invalid);
            ParseFails ("BPR Q 1", ParseStatus::Invalid);
            Assert::AreEqual (std::string ("PC"), ParseOk ("BPR pc=300").command.text);
        }


        //  A comparison form reads its value to the end of the line, so IF is
        //  an error there, and the value's tokens keep their spaces.
        TEST_METHOD (ComparisonBreakpoints_IfIsAnErrorAndValueKeepsSpaces)
        {
            ParseFails ("BP < FA62 IF A=1", ParseStatus::Invalid);
            ParseFails ("BPR A=C0 IF X=1",  ParseStatus::Invalid);
            ParseFails ("BPR A = C0 X",     ParseStatus::Invalid);
        }


        //  NOP acts on the instruction at PC and takes no address, so an
        //  argument is an error rather than a write somewhere else.
        TEST_METHOD (Nop_ArgumentIsAnError)
        {
            ParseFails ("NOP 300", ParseStatus::Invalid);
            ParseFails ("ZAP 300", ParseStatus::Invalid);
            Assert::AreEqual ((int) DebugVerb::WriteNop, (int) ParseOk ("NOP").command.verb);
        }


        //  The value quoted in an out-of-range message is the value as typed,
        //  without the separator before it, and R with no register says so.
        TEST_METHOD (RegisterAndSymbolValues_ErrorQuotesTheValueAlone)
        {
            Assert::AreEqual (std::string ("10000 is outside $0000-$FFFF."), ParseFails ("R PC 10000",   ParseStatus::Invalid).error);
            Assert::AreEqual (std::string ("10000 is outside $0000-$FFFF."), ParseFails ("R PC = 10000", ParseStatus::Invalid).error);
            Assert::AreEqual (std::string ("10000 is outside $0000-$FFFF."), ParseFails ("SYM X = 10000", ParseStatus::Invalid).error);
            Assert::AreEqual (std::string ("R takes a register and a value. The registers are A, X, Y, P, S, and PC."), ParseFails ("R =41", ParseStatus::Invalid).error);
        }
    };
}
