#include "Pch.h"

#include "Debugger/GSSquaredParser.h"
#include "MockExpressionContext.h"

#include "CppUnitTest.h"
#include "Core/TextEncoding.h"





using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  GSSquaredParserTests
    //
    //  Every row of contracts/gssquared-mode.md's command table: the command
    //  a line produces, not its effect. What each command does to a machine
    //  is the sweep in GSSquaredCommandSweepTests, against AppleWin mode.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (GSSquaredParserTests)
    {
    public:
        MockExpressionContext  context;



        GSSquaredParseResult Parse (const std::string & line)
        {
            return GSSquaredParser::Parse (line, context);
        }

        //  The one command the line produced.
        DebugCommand One (const std::string & line)
        {
            GSSquaredParseResult  result = Parse (line);



            Assert::IsTrue   (result.status == ParseStatus::Ok, Widen (line + ": " + result.error).c_str());
            Assert::AreEqual (size_t (1), result.commands.size(), Widen (line).c_str());

            return result.commands.front();
        }

        //  A line that fails, with nothing to run.
        GSSquaredParseResult Refused (const std::string & line, ParseStatus status)
        {
            GSSquaredParseResult  result = Parse (line);



            Assert::AreEqual ((int) status, (int) result.status, Widen (line + ": " + result.error).c_str());
            Assert::IsTrue   (result.commands.empty(), Widen (line).c_str());
            Assert::IsFalse  (result.error.empty(), Widen (line).c_str());

            return result;
        }

        static std::wstring Widen (const std::string & text)
        {
            return TextEncoding::NarrowToWide (text);
        }

        static void AssertVerb (DebugVerb expected, const DebugCommand & command, const std::string & line)
        {
            Assert::AreEqual ((int) expected, (int) command.verb, Widen (line).c_str());
        }

        static void AssertRange (Word first, Word last, const DebugCommand & command, const std::string & line)
        {
            Assert::IsTrue   (command.hasA1 && command.hasA2, Widen (line).c_str());
            Assert::AreEqual ((int) first, (int) command.a1, Widen (line).c_str());
            Assert::AreEqual ((int) last,  (int) command.a2, Widen (line).c_str());
        }



        //  Ids keep counting past four digits, so a five-digit id clears; a
        //  number too long for an id is an error reply, never an exception.
        TEST_METHOD (Nobp_AnIdTooLongIsAnError)
        {
            Assert::AreEqual ((uint32_t) 9999,  One ("nobp 9999").count);
            Assert::AreEqual ((uint32_t) 12345, One ("nobp 12345").count);
            Refused ("nobp 99999999999999999999", ParseStatus::Invalid);
        }


        //  GSSquared's bpd always takes an access, so bpd with one argument
        //  disables that id, as the window's toggle sends it.
        TEST_METHOD (Bpd_OneArgumentDisablesAnId)
        {
            DebugCommand  command = One ("BPD 1");



            Assert::AreEqual ((int) DebugVerb::DisableBreakpoint, (int) command.verb);
            Assert::AreEqual ((uint32_t) 1,                       command.count);
        }


        //  A source line has a colon, which no GSSquared address has.
        TEST_METHOD (Bp_SourceLineSetsASourceBreakpoint)
        {
            DebugCommand  command = One ("bp main.s:12");



            Assert::AreEqual ((int) AppleWinParser::Parse ("BP main.s:12", context).command.verb, (int) command.verb);
        }


        //  help takes one word, as ? does.
        TEST_METHOD (Help_TakesAWord)
        {
            DebugCommand  command = One ("help bp");



            AssertVerb (DebugVerb::Help, command, "help bp");
        }

        TEST_METHOD (Address_ExaminesOneByte)
        {
            DebugCommand  command = One ("300");



            AssertVerb  (DebugVerb::DumpMemory, command, "300");
            AssertRange (0x300, 0x300, command, "300");
            Assert::IsTrue (command.mode == CommandMode::GSSquared);
        }

        TEST_METHOD (Range_Dumps)
        {
            DebugCommand  command = One ("300.30F");



            AssertVerb  (DebugVerb::DumpMemory, command, "300.30F");
            AssertRange (0x300, 0x30F, command, "300.30F");
        }

        //  A range with no first address quotes what was typed.
        TEST_METHOD (Range_WithNoFirstAddressIsNotARange)
        {
            Assert::AreEqual (std::string (". is not a range. A range is first.last in hex."),    Refused (".",    ParseStatus::Invalid).error);
            Assert::AreEqual (std::string (".30F is not a range. A range is first.last in hex."), Refused (".30F", ParseStatus::Invalid).error);
        }

        TEST_METHOD (Deposit_ColonAndSet_WriteTheSameBytes)
        {
            for (const char * line : { "300: A9 41", "300:A9 41", "set 300 A9 41", "SET 300 a9 41" })
            {
                DebugCommand  command = One (line);



                AssertVerb (DebugVerb::EnterBytes, command, line);
                Assert::AreEqual (0x300, (int) command.a1, Widen (line).c_str());
                Assert::IsTrue   ((command.values == std::vector<Byte> { 0xA9, 0x41 }), Widen (line).c_str());
            }
        }

        //  A form with nothing before its `.` or `:` quotes what was typed,
        //  never an empty token.
        TEST_METHOD (AMissingAddress_IsQuotedAsTyped)
        {
            Assert::AreEqual (std::string (".300 is not a range. A range is first.last in hex."), Refused (".300", ParseStatus::Invalid).error);
            Assert::AreEqual (std::string (".l is not a range. A range is first.last in hex."),   Refused (".l",   ParseStatus::Invalid).error);
            Assert::AreEqual (std::string ("An address is missing. An address is one to four hex digits."), Refused (": 41", ParseStatus::Invalid).error);
        }

        TEST_METHOD (Deposit_TakesBytesOnly)
        {
            Refused ("300: 100",  ParseStatus::Invalid);
            Refused ("300:",      ParseStatus::Invalid);
            Refused ("set 300",   ParseStatus::Invalid);
            Refused ("set 300 G", ParseStatus::Invalid);
        }

        TEST_METHOD (Move_CopiesARange)
        {
            DebugCommand  command = One ("move 300.30F 400");



            AssertVerb  (DebugVerb::MoveMemory, command, "move");
            AssertRange (0x300, 0x30F, command, "move");
            Assert::AreEqual (0x400, (int) command.a3);
            Refused ("move 300 400",     ParseStatus::Invalid);
            Refused ("move 300.30F",     ParseStatus::Invalid);
        }

        TEST_METHOD (List_WithAndWithoutAnAddress)
        {
            DebugCommand  at   = One ("l 300");
            DebugCommand  more = One ("l");



            AssertVerb (DebugVerb::Disassemble, at,   "l 300");
            AssertVerb (DebugVerb::Disassemble, more, "l");
            Assert::IsTrue   (at.hasA1);
            Assert::AreEqual (0x300, (int) at.a1);
            Assert::IsFalse  (more.hasA1);
            AssertVerb (DebugVerb::Disassemble, One ("list 300"), "list 300");
        }

        //  GSSquared splits a token ending in `l` into `l` and an address.
        //  Casso does so only when the front is an address, so a word that
        //  happens to end in `l` is still that word.
        TEST_METHOD (AddressL_Lists_ButAWordEndingInL_IsNotSplit)
        {
            DebugCommand  command = One ("300l");



            AssertVerb (DebugVerb::Disassemble, command, "300l");
            Assert::AreEqual (0x300, (int) command.a1);
            AssertVerb (DebugVerb::Disassemble, One ("300L"), "300L");

            //  bpl is Casso's BPL, which GSSquared reaches by name, not bp and l.
            AssertVerb (DebugVerb::ListBreakpoints, One ("bpl"), "bpl");
        }

        TEST_METHOD (Bp_ListsSetsAndTakesARange)
        {
            DebugCommand  one   = One ("bp 300");
            DebugCommand  range = One ("bp C000.C0FF");



            AssertVerb (DebugVerb::ListBreakpoints, One ("bp"), "bp");
            AssertVerb (DebugVerb::SetBreakpoint,   one,        "bp 300");
            Assert::AreEqual (0x300, (int) one.a1);
            Assert::IsFalse  (one.hasA2);
            AssertVerb  (DebugVerb::SetBreakpoint, range, "bp C000.C0FF");
            AssertRange (0xC000, 0xC0FF, range, "bp C000.C0FF");
        }

        TEST_METHOD (Bp_TakesAnIfExpression)
        {
            DebugCommand  command = One ("bp 300 if X == 3");



            AssertVerb (DebugVerb::SetBreakpoint, command, "bp IF");
            Assert::IsFalse (command.expression.postfix.empty());
            Refused ("bp 300 400", ParseStatus::Invalid);
        }

        TEST_METHOD (Bpd_ReadWriteAndBoth)
        {
            AssertVerb (DebugVerb::SetReadWatchpoint,   One ("bpd C019 r"),  "r");
            AssertVerb (DebugVerb::SetWriteWatchpoint,  One ("bpd C019 w"),  "w");
            AssertVerb (DebugVerb::SetMemoryWatchpoint, One ("bpd C019 rw"), "rw");
            AssertRange (0x400, 0x40F, One ("bpd 400.40F w"), "bpd range");

            Refused ("bpd C019",   ParseStatus::Invalid);
            Refused ("bpd C019 x", ParseStatus::Invalid);
        }

        TEST_METHOD (Bpi_IsTheSameWatchpoint_OnTheIoPageOnly)
        {
            DebugCommand  command = One ("bpi C010 rw");



            AssertVerb (DebugVerb::SetMemoryWatchpoint, command, "bpi");
            Assert::AreEqual (0xC010, (int) command.a1);
            Refused ("bpi 300 rw", ParseStatus::Invalid);
        }

        //  Whether `nobp 3` means id 3 or address $0003 depends on the tables,
        //  so the parser carries both and the session decides.
        TEST_METHOD (Nobp_CarriesAnIdAndAnAddress)
        {
            GSSquaredParseResult  byNumber  = Parse ("nobp 3");
            GSSquaredParseResult  byAddress = Parse ("nobp C000");



            Assert::IsTrue   (byNumber.status == ParseStatus::Ok);
            Assert::IsTrue   (byNumber.isIdOrAddress);
            AssertVerb       (DebugVerb::ClearBreakpoint, byNumber.commands.front(), "nobp 3");
            Assert::AreEqual (3u, byNumber.commands.front().count);
            Assert::AreEqual (3,  (int) byNumber.commands.front().a1);

            Assert::IsTrue   (byAddress.status == ParseStatus::Ok);
            Assert::IsTrue   (byAddress.commands.front().hasA1);
            Assert::AreEqual (0xC000, (int) byAddress.commands.front().a1);

            Refused ("nobp",      ParseStatus::Invalid);
            Refused ("nobp zz",   ParseStatus::Invalid);
        }

        TEST_METHOD (Watch_AddsListsAndClears)
        {
            GSSquaredParseResult  range = Parse ("watch 6.7");



            AssertVerb (DebugVerb::ListWatches, One ("watch"),     "watch");
            AssertVerb (DebugVerb::AddWatch,    One ("watch 6"),   "watch 6");
            AssertVerb (DebugVerb::ClearWatch,  One ("nowatch 1"), "nowatch 1");
            Assert::AreEqual (1u, One ("nowatch 1").count);

            Assert::IsTrue   (range.status == ParseStatus::Ok);
            Assert::AreEqual (size_t (2), range.commands.size());
            Assert::AreEqual (6, (int) range.commands[0].a1);
            Assert::AreEqual (7, (int) range.commands[1].a1);

            Refused ("nowatch", ParseStatus::Invalid);
        }

        //  A quoted file name is one argument, spaces and all.
        TEST_METHOD (AQuotedFileNameWithSpacesIsOneArgument)
        {
            DebugCommand  load = One ("load \"C:\\Users\\John Smith\\prog.bin\" 2000");



            AssertVerb (DebugVerb::LoadBinary, load, "load");
            Assert::AreEqual (0x2000, (int) load.a1);
            Assert::AreEqual (std::string ("C:\\Users\\John Smith\\prog.bin"), load.text);
            Assert::IsTrue   (One ("sload \"my game.sym\"").text.find ("my game.sym") != std::string::npos);
        }



        TEST_METHOD (LoadAndSave_AreBloadAndBsave)
        {
            DebugCommand  load = One ("load \"prog.bin\" 300");
            DebugCommand  save = One ("save \"prog.bin\" 300.30F");



            AssertVerb (DebugVerb::LoadBinary, load, "load");
            Assert::AreEqual (0x300, (int) load.a1);
            Assert::IsTrue   (load.text.find ("prog.bin") != std::string::npos);

            AssertVerb  (DebugVerb::SaveBinary, save, "save");
            AssertRange (0x300, 0x30F, save, "save");

            Refused ("load \"prog.bin\"", ParseStatus::Invalid);
        }

        //  The User table travels as its own argument, so each command keeps
        //  the word as typed.
        TEST_METHOD (Symbols_LoadLookUpAndClear)
        {
            DebugCommand  load   = One ("sload \"labels.sym\"");
            DebugCommand  lookup = One ("slookup FDED");



            AssertVerb (DebugVerb::LoadSymbols,  load,              "sload");
            AssertVerb (DebugVerb::LookupSymbol, lookup,            "slookup");
            AssertVerb (DebugVerb::ClearSymbols, One ("sclear"),    "sclear");
            Assert::AreEqual (std::string ("sload"),   load.sourceName);
            Assert::AreEqual (std::string ("slookup"), lookup.sourceName);
            Assert::AreEqual (std::string ("sclear"),  One ("sclear").sourceName);
            Assert::IsTrue   (lookup.text.find ("FDED") != std::string::npos);
        }

        TEST_METHOD (Stepping_AndResuming)
        {
            AssertVerb (DebugVerb::StepInto, One ("s"), "s");
            AssertVerb (DebugVerb::StepOver, One ("o"), "o");
            AssertVerb (DebugVerb::StepOut,  One ("r"), "r");
            AssertVerb (DebugVerb::Go,       One ("g"), "g");
            AssertVerb (DebugVerb::StepOver, One ("O"), "O");

            Refused ("o 3", ParseStatus::Invalid);
        }

        TEST_METHOD (EmptyLine_IsNothing)
        {
            Assert::IsTrue (Parse ("").status    == ParseStatus::Empty);
            Assert::IsTrue (Parse ("   ").status == ParseStatus::Empty);
            Assert::IsTrue (Parse ("").commands.empty());
        }

        TEST_METHOD (Debug_AndNoDebug_ArePanelCommands)
        {
            DebugCommand  open  = One ("debug \"disk\"");
            DebugCommand  close = One ("NODEBUG disk");



            AssertVerb (DebugVerb::ListPanels, One ("debug"), "debug");
            AssertVerb (DebugVerb::OpenPanel,  open,          "debug \"disk\"");
            AssertVerb (DebugVerb::ClosePanel, close,         "NODEBUG disk");
            Assert::AreEqual (std::string ("disk"), open.text);
            Assert::AreEqual (std::string ("disk"), close.text);

            Refused ("nodebug",            ParseStatus::Invalid);
            Refused ("debug disk video",   ParseStatus::Invalid);
        }

        TEST_METHOD (TheIIgsCommands_AreNotAvailable_WithTheirReason)
        {
            for (const char * line : { "m 8", "x 16", "video hgr1", "novideo 1", "verify" })
            {
                GSSquaredParseResult  result = Refused (line, ParseStatus::NotAvailable);



                Assert::IsTrue (result.error.find ("not a command") == std::string::npos, Widen (line).c_str());
            }

            Assert::IsTrue (Parse ("m").error.find   ("IIgs")  != std::string::npos);
            Assert::IsTrue (Parse ("video").error.find ("screen") != std::string::npos);
        }

        //  FR-022b: bank 00 is the address; any other bank does not exist here.
        TEST_METHOD (Bank00_IsTheAddress_OtherBanksAreRefused)
        {
            GSSquaredParseResult  e1 = Refused ("e1/300", ParseStatus::NotAvailable);



            AssertRange (0x300, 0x300, One ("00/300"), "00/300");
            AssertRange (0x300, 0x30F, One ("00/300.30F"), "00/300.30F");
            Assert::AreEqual (0x300, (int) One ("bp 00/300").a1);
            Assert::IsTrue   (e1.error.find ("E1") != std::string::npos);
            Assert::IsTrue   (e1.error.find ("Only bank 00 exists on this machine") != std::string::npos);
            Refused ("bp E1/300", ParseStatus::NotAvailable);
        }

        //  FR-135: a command is built here, not rewritten into AppleWin text,
        //  so an error quotes the GSSquared word and never an AppleWin one.
        TEST_METHOD (Errors_QuoteTheGSSquaredWord)
        {
            GSSquaredParseResult  close = Refused ("debug close", ParseStatus::Invalid);



            Assert::AreEqual (std::string ("debug takes a panel name or nothing. Use nodebug name to close a panel."), close.error);
            Assert::AreEqual (std::string ("nodebug takes a panel name."),              Refused ("nodebug",   ParseStatus::Invalid).error);
            Assert::AreEqual (std::string ("sload takes a file name."),                 Refused ("sload",     ParseStatus::Invalid).error);
            Assert::AreEqual (std::string ("slookup takes an address."),                Refused ("slookup",   ParseStatus::Invalid).error);
            Assert::AreEqual (std::string ("bpi takes an address in the I/O page, $C000-$C0FF."), Refused ("bpi 300 r", ParseStatus::Invalid).error);
            Assert::AreEqual (std::string ("debug"), One ("debug \"list\"").sourceName);
            AssertVerb (DebugVerb::ListPanels, One ("debug \"list\""), "debug \"list\"");
        }

        TEST_METHOD (Names_IgnoreCase)
        {
            AssertVerb (DebugVerb::SetBreakpoint, One ("BP 300"),   "BP");
            AssertVerb (DebugVerb::AddWatch,      One ("Watch 6"),  "Watch");
            AssertVerb (DebugVerb::LoadSymbols,   One ("SLOAD x"),  "SLOAD");
        }

        TEST_METHOD (Sload_TakesNoOffset)
        {
            Refused ("sload f,1000",   ParseStatus::Invalid);
            Refused ("sload \"f\",1000", ParseStatus::Invalid);
            AssertVerb (DebugVerb::LoadSymbols, One ("sload \"a,b.sym\""), "a comma inside the quotes is part of the name");
        }

        //  R-037: engine commands are bare names here; `/` is GSSquared's bank
        //  separator and never a marker.
        TEST_METHOD (EngineCommands_AreBareNames_AndSlashIsNoMarker)
        {
            DebugCommand  mode = One ("mode applewin");



            AssertVerb (DebugVerb::ShowSwitches, One ("switches"), "switches");
            AssertVerb (DebugVerb::SetMode,      mode,             "mode applewin");
            Assert::IsTrue (mode.mode == CommandMode::AppleWin);
            AssertVerb (DebugVerb::SetOutputFormat, One ("output applewin"), "output");

            Refused ("/switches", ParseStatus::Unknown);
            Refused ("/bpl",      ParseStatus::Unknown);
        }

        TEST_METHOD (MalformedLines_ProduceAnErrorAndNoCommand)
        {
            Refused ("frob",        ParseStatus::Unknown);
            Refused ("bp zz",       ParseStatus::Invalid);
            Refused ("300.2FF",     ParseStatus::Invalid);
            Refused ("300 400",     ParseStatus::Invalid);
            Refused ("12345",       ParseStatus::Invalid);
            Refused ("300.30F 400", ParseStatus::Invalid);
            Refused ("l 300 400",   ParseStatus::Invalid);
        }

        //  The list the sweep walks is GSSquared's own table plus the four
        //  additions, and nothing is in it twice.
        TEST_METHOD (CommandTable_IsGSSquaredsWithTheAdditions)
        {
            std::set<std::string>  names;



            for (const GSSquaredCommand & command : GSSquaredParser::GetCommands())
            {
                Assert::IsTrue (names.insert (command.name).second, Widen (command.name).c_str());
            }

            for (const char * name : { "set", "load", "save", "move", "verify", "watch", "nowatch", "help", "bp", "bpd", "bpi",
                                       "nobp", "list", "l", "debug", "nodebug", "sload", "sclear", "slookup", "m", "x",
                                       "video", "novideo", "s", "o", "r", "g" })
            {
                Assert::IsTrue (names.contains (name), Widen (name).c_str());
            }

            Assert::AreEqual (size_t (27), names.size());
        }
    };
}
