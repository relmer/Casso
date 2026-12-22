#include "Pch.h"

#include "Debugger/CDebug/Cc65Notice.h"
#include "Debugger/Handlers/SymbolHandlers.h"
#include "Debugger/ReplyJson.h"
#include "HandlerTestRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlersTests
//
//  SYM and the SYM<table> forms over the session's symbol table, which
//  starts with the machine's ROM symbols.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (SymbolHandlersTests)
    {
    public:

        using Rig = HandlerRig<SymbolHandlers>;



        TEST_METHOD (SYM_LookupByNameAndAddress_AcrossEnabledTables)
        {
            Rig  rig;



            Assert::AreEqual (std::string ("$FDED COUT (main)"),    rig.RunOk ("SYM cout").text.at (0), L"case does not matter");
            Assert::AreEqual (std::string ("$FC58 HOME (main)"),    rig.RunOk ("SYM FC58").text.at (0), L"an address finds its name");
            Assert::AreEqual (std::string ("$00B1 CHRGET (basic)"), rig.RunOk ("SYM CHRGET").text.at (0));
            Assert::AreEqual (std::string ("$FDED COUT (main)"),    rig.RunOk ("SYMMAIN COUT").text.at (0));
            rig.RunFails ("SYMBASIC COUT", "symbol not found");
            rig.RunFails ("SYM NOSUCH",    "symbol not found");
            rig.RunFails ("SYM MLI",       "symbol not found");
            Assert::AreEqual (std::string ("$BF00 MLI (prodos)"),   rig.RunOk ("SYMPRODOS MLI").text.at (0), L"a table answers whether or not it is on");
            Assert::AreEqual (std::string ("$BF00 MLI (prodos)"),   rig.RunOk ("SYMPRO MLI").text.at (0));
        }



        TEST_METHOD (SYM_Info_CountsAndState)
        {
            Rig                       rig;
            std::vector<std::string>  lines = rig.RunOk ("SYM").text;



            Assert::AreEqual ((size_t) 9, lines.size());
            Assert::IsTrue   (lines[0].starts_with ("main "),  L"main first");
            Assert::IsTrue   (lines[0].ends_with (" symbols, on"));
            Assert::IsTrue   (lines[3].starts_with ("user "));
            Assert::IsTrue   (lines[8].starts_with ("prodos ") && lines[8].ends_with (" symbols, off"));
            Assert::IsTrue   (rig.RunOk ("SYMINFO").text == lines);
        }



        TEST_METHOD (SYM_AddRemove_OnOff_Clear)
        {
            Rig   rig;
            Word  address = 0;



            Assert::AreEqual (std::string ("$0300 LIFE (user)"), rig.RunOk ("SYM LIFE = 300").text.at (0));
            Assert::IsTrue   (rig.session.TryResolveSymbol ("life", address), L"a user symbol resolves in expressions");
            Assert::AreEqual ((Word) 0x0300, address);
            Assert::AreEqual (std::string ("$0300 LIFE (user)"), rig.RunOk ("SYM 300").text.at (0));

            Assert::AreEqual (std::string ("user: off"), rig.RunOk ("SYMUSER OFF").text.at (0));
            Assert::IsFalse  (rig.session.TryResolveSymbol ("LIFE", address), L"a table that is off does not resolve");
            rig.RunOk ("SYMUSER ON");
            Assert::IsTrue   (rig.session.TryResolveSymbol ("LIFE", address));

            Assert::AreEqual (std::string ("$0400 TWO (user2)"), rig.RunOk ("SYMUSER2 TWO = 400").text.at (0));
            Assert::AreEqual (std::string ("Removed LIFE from user."), rig.RunOk ("SYM ! LIFE").text.at (0));
            rig.RunFails ("SYM ~ LIFE", "symbol not found");
            Assert::AreEqual (std::string ("Cleared user2."), rig.RunOk ("SYMUSER2 CLEAR").text.at (0));
            Assert::AreEqual ((size_t) 0, rig.session.GetSymbols().GetCount (SymbolTableId::User2));

            Assert::AreEqual (std::string ("Cleared main."), rig.RunOk ("SYMMAIN CLEAR").text.at (0));
            rig.RunFails ("SYM COUT", "symbol not found");
        }



        //  FADD, FAC and ACC are symbols first in every expression a command
        //  takes and in SYM, and numbers after a $.
        TEST_METHOD (SymbolsThatAreHexNumbers_AreSymbolsFirst)
        {
            struct Case
            {
                const char  * name;
                Word          symbol;
                Word          number;
            };

            Rig          rig;
            int32_t      value = 0;
            std::string  error;



            for (const Case & each : { Case { "FADD", 0xE7BE, 0xFADD }, Case { "FAC", 0x009D, 0x0FAC }, Case { "ACC", 0x0045, 0x0ACC } })
            {
                Assert::IsTrue   (rig.RunOk (std::string ("SYM ") + each.name).text.at (0).starts_with (std::format ("${:04X} {} ", each.symbol, each.name)));

                Assert::AreEqual (S_OK, DebugExpressionEvaluator::ParseAndEvaluate (each.name, rig.session, value, error));
                Assert::AreEqual ((int32_t) each.symbol, value);
                Assert::AreEqual (S_OK, DebugExpressionEvaluator::ParseAndEvaluate (std::string ("$") + each.name, rig.session, value, error));
                Assert::AreEqual ((int32_t) each.number, value);
            }

            rig.RunFails ("SYM $FADD", "symbol not found");
        }



        //  GSSquared's symbol commands act on the User table, which travels
        //  with the command rather than in the word typed.
        TEST_METHOD (GSSquared_SymbolCommands_ActOnTheUserTable)
        {
            Rig    rig;
            Reply  clear;



            rig.RunOk ("SYM LIFE = 300");
            rig.RunOk ("MODE GSSQUARED");

            Assert::IsTrue   (rig.RunOk ("slookup 300").text.at (0).find ("LIFE") != std::string::npos);
            clear = rig.RunOk ("sclear");
            Assert::AreEqual (std::string ("sclear"), clear.command);
            Assert::AreEqual ((size_t) 0, rig.session.GetSymbols().GetCount (SymbolTableId::User));
            Assert::IsTrue   (rig.session.GetSymbols().GetCount (SymbolTableId::Main) > 0, L"the ROM symbols stay");
        }



        //  The src table is off until a load: loading symbols into it turns
        //  it on, so its names resolve in commands.
        TEST_METHOD (SYMSRC_Load_TurnsTheTableOn)
        {
            Rig   rig;
            Word  address = 0;



            rig.files.WriteAllText (L"C:\\Work\\prog.sym", "6053 WAIT_TICK\n");
            Assert::IsFalse  (rig.session.GetSymbols().IsEnabled (SymbolTableId::Src), L"off before a load");

            rig.RunOk ("SYMSRC LOAD prog.sym");

            Assert::IsTrue   (rig.session.GetSymbols().IsEnabled (SymbolTableId::Src), L"on after it");
            Assert::IsTrue   (rig.session.TryResolveSymbol ("wait_tick", address), L"the name resolves in commands");
            Assert::AreEqual ((Word) 0x6053, address);
        }



        TEST_METHOD (SYM_Load_Cc65DebugFile_GivesLinesAndSymbols)
        {
            Rig  rig;



            rig.files.WriteAllText (L"C:\\Work\\prog.dbg",
                "version\tmajor=2,minor=0\n"
                "file\tid=0,name=\"prog.a65\",size=10,mtime=0,mod=0\n"
                "seg\tid=0,name=\"CODE\",start=0x0300,size=3,addrsize=absolute,type=rw\n"
                "span\tid=0,seg=0,start=0,size=3\n"
                "line\tid=0,file=0,line=4,span=0\n"
                "sym\tid=0,name=\"start\",addrsize=absolute,scope=0,val=0x0300,seg=0,type=lab\n"
                "scope\tid=0,name=\"\",mod=0\n");

            Assert::AreEqual (std::string ("Loaded 1 symbol into user and 1 source line from C:\\Work\\prog.dbg."),
                              rig.RunOk ("SYMUSER LOAD \"prog.dbg\"").text.at (0));
            Assert::IsTrue   (rig.session.GetFiles().HasDebugFile());
            Assert::AreEqual (4, rig.session.GetFiles().GetLineTable().GetPositionsAt (0x0302).at (0).line);
            Assert::AreEqual (std::string ("$0300 start (user)"), rig.RunOk ("SYM start").text.at (0));

            rig.RunOk ("SYMUSER LOAD \"prog.dbg\",1000");
            Assert::AreEqual (4, rig.session.GetFiles().GetLineTable().GetPositionsAt (0x1302).at (0).line, L"the offset moves the lines too");
            Assert::IsTrue   (rig.session.GetFiles().GetLineTable().GetPositionsAt (0x0302).empty());
            Assert::AreEqual ((uint32_t) 0x1300, rig.session.GetFiles().GetDebugFile().symbols.at (0).value,
                              L"the offset moves the file's labels, which the call stack reads, too");
        }



        static constexpr const char *  kpszDebugFileWithCSymbols =
            "version\tmajor=2,minor=0\n"
            "file\tid=0,name=\"prog.c\",size=10,mtime=0,mod=0\n"
            "seg\tid=0,name=\"CODE\",start=0x0300,size=3,addrsize=absolute,type=rw\n"
            "span\tid=0,seg=0,start=0,size=3\n"
            "line\tid=0,file=0,line=4,span=0\n"
            "sym\tid=0,name=\"start\",addrsize=absolute,scope=0,val=0x0300,seg=0,type=lab\n"
            "csym\tid=0,name=\"x\",scope=0,type=0,sc=auto,offs=0\n"
            "scope\tid=0,name=\"\",mod=0\n";



        //  The notice is the last line of the reply to a load, every time the
        //  file loads, with the file's name and no folders.
        TEST_METHOD (SYM_Load_Cc65DebugFileWithCSymbols_ReplyEndsWithTheNotice)
        {
            Rig                       rig;
            std::vector<std::string>  first;
            std::vector<std::string>  second;



            rig.files.WriteAllText (L"C:\\Work\\prog.dbg", kpszDebugFileWithCSymbols);

            first  = rig.RunOk ("SYMUSER LOAD \"prog.dbg\"").text;
            second = rig.RunOk ("SYMUSER LOAD \"prog.dbg\"").text;

            Assert::AreEqual ((size_t) 2, first.size());
            Assert::AreEqual (std::string ("Loaded 1 symbol into user and 1 source line from C:\\Work\\prog.dbg."), first.at (0));
            Assert::AreEqual (Cc65Notice::GetText ("prog.dbg"), first.at (1));
            Assert::IsTrue (first == second, L"the notice comes with every load");
        }



        TEST_METHOD (SYM_Load_Cc65DebugFileWithoutCSymbols_ReplyHasNoNotice)
        {
            Rig                       rig;
            std::vector<std::string>  lines;



            rig.files.WriteAllText (L"C:\\Work\\prog.dbg",
                "version\tmajor=2,minor=0\n"
                "file\tid=0,name=\"prog.a65\",size=10,mtime=0,mod=0\n"
                "seg\tid=0,name=\"CODE\",start=0x0300,size=3,addrsize=absolute,type=rw\n"
                "span\tid=0,seg=0,start=0,size=3\n"
                "line\tid=0,file=0,line=4,span=0\n"
                "scope\tid=0,name=\"\",mod=0\n");

            lines = rig.RunOk ("SYMUSER LOAD \"prog.dbg\"").text;

            Assert::AreEqual ((size_t) 1, lines.size());
            Assert::IsTrue   (lines.at (0).starts_with ("Loaded "));
        }



        //  A plain symbol file loaded into the debug file's table replaces
        //  the debug file too: its lines are a program no longer loaded.
        //  A BASIC program isn't a symbol file. Read as one, `10 HOME` was the
        //  symbol HOME at $0010, and a listing filled the User table with
        //  its keywords.
        TEST_METHOD (SYM_Load_ABasicProgramIsNotASymbolFile)
        {
            Rig  rig;



            rig.files.WriteAllText (L"C:\\Work\\game.bas", "10 HOME\n20 VTAB 5: HTAB 3\n30 PRINT \"HI\"\n");
            rig.files.WriteAllText (L"C:\\Work\\game.txt", "10 HOME\n20 VTAB 5: HTAB 3\n30 PRINT \"HI\"\n");

            rig.RunFails ("SYMUSER LOAD \"game.bas\"", "not a symbol file");
            rig.RunFails ("SYMUSER LOAD \"game.txt\"", "not a symbol file");
            Assert::AreEqual ((size_t) 0, rig.session.GetSymbols().GetCount (SymbolTableId::User), L"nothing is loaded");

            Assert::IsTrue  (SymbolHandlers::IsBasicListing ("C:\\Work\\GAME.BAS", ""), L"by its name");
            Assert::IsFalse (SymbolHandlers::IsBasicListing ("labels.sym", "0300 START\n0310 LOOP\n"), L"a symbol file's symbols aren't keywords");
            Assert::IsFalse (SymbolHandlers::IsBasicListing ("labels.sym", "C000 KBD\n"), L"nor its hex addresses line numbers");
            Assert::IsFalse (SymbolHandlers::IsBasicListing ("mixed.sym", "10 HOME\n0310 LOOP\n"), L"every line must be BASIC");
            Assert::IsFalse (SymbolHandlers::IsBasicListing ("prog.sym", "0900 PRINTIT\n"), L"a name that starts with a keyword");
            Assert::IsFalse (SymbolHandlers::IsBasicListing ("zero.sym", "0900 PRINTIT\n0910 PRINTAT\n0920 ENDIT\n"), L"a line number has no leading zero");
        }


        TEST_METHOD (SYM_Load_SymbolFileOverTheDebugFilesTable_DropsTheDebugFile)
        {
            Rig  rig;



            rig.files.WriteAllText (L"C:\\Work\\prog.dbg",
                "version\tmajor=2,minor=0\n"
                "file\tid=0,name=\"prog.a65\",size=10,mtime=0,mod=0\n"
                "seg\tid=0,name=\"CODE\",start=0x0300,size=3,addrsize=absolute,type=rw\n"
                "span\tid=0,seg=0,start=0,size=3\n"
                "line\tid=0,file=0,line=4,span=0\n"
                "sym\tid=0,name=\"start\",addrsize=absolute,scope=0,val=0x0300,seg=0,type=lab\n"
                "scope\tid=0,name=\"\",mod=0\n");
            rig.files.WriteAllText (L"C:\\Work\\other.sym", "0900 OTHER\n");

            rig.RunOk ("SYMUSER LOAD \"prog.dbg\"");
            rig.RunOk ("SYMUSER2 LOAD \"other.sym\"");
            Assert::IsTrue (rig.session.GetFiles().HasDebugFile(), L"another table leaves the debug file");

            rig.RunOk ("SYMUSER LOAD \"other.sym\"");
            Assert::IsFalse (rig.session.GetFiles().HasDebugFile(), L"its own table drops it");
            Assert::IsTrue  (rig.session.GetFiles().GetLineTable().GetPositionsAt (0x0302).empty(), L"and its lines");
        }



        TEST_METHOD (SYM_Load_Cc65DebugFile_BadRecordIsAnError)
        {
            Rig  rig;



            rig.files.WriteAllText (L"C:\\Work\\bad.dbg", "version\tmajor=2,minor=0\nline\tid=0,file=5,line=1,span=0\n");
            rig.RunFails ("SYMUSER LOAD \"bad.dbg\"", "not a debug file");
            Assert::IsFalse (rig.session.GetFiles().HasDebugFile());
        }


        TEST_METHOD (SYM_Load_MerlinListing_IsItsOwnSource)
        {
            Rig  rig;



            rig.files.WriteAllText (L"C:\\Work\\prog.lst",
                "8000: A9 41     3  START    LDA   #$41\n"
                "8002: 60        4           RTS\n"
                "\n"
                "--End assembly, 3 bytes, Errors: 0\n"
                "\n"
                "Symbol table - alphabetical order:\n"
                "\n"
                "   START   =$8000\n");

            rig.RunOk ("SYMUSER LOAD \"prog.lst\"");
            Assert::IsTrue   (rig.session.GetFiles().HasDebugFile(), L"a listing with bytes is a debug file");
            Assert::AreEqual (std::string ("prog.lst"), rig.session.GetFiles().GetDebugFile().files.at (0).name);
            Assert::AreEqual (1, rig.session.GetFiles().GetLineTable().GetPositionsAt (0x8000).at (0).line);
            Assert::AreEqual (std::string ("$8000 START (user)"), rig.RunOk ("SYM START").text.at (0));
        }


        TEST_METHOD (SYM_LoadAndSave_Files)
        {
            Rig                       rig;
            std::vector<std::string>  lines;



            rig.files.WriteAllText (L"C:\\Work\\prog.dbg", "; by address\nstart=$0300\nloop=$0310\n");
            rig.files.WriteAllText (L"C:\\Work\\labels.sym", "0300 START\n0310 LOOP\n");
            rig.files.WriteAllText (L"C:\\Work\\bad.txt",    "nothing here\n");

            Assert::AreEqual (std::string ("Loaded 2 symbols into user from C:\\Work\\prog.dbg."), rig.RunOk ("SYMUSER LOAD \"prog.dbg\"").text.at (0));
            Assert::AreEqual (std::string ("$0310 loop (user)"), rig.RunOk ("SYM loop").text.at (0));

            Assert::AreEqual (std::string ("Loaded 2 symbols into src from C:\\Work\\labels.sym."), rig.RunOk ("SYMSRC LOAD labels.sym,1000").text.at (0));
            Assert::AreEqual (std::string ("$1300 START (src)"), rig.RunOk ("SYMSRC START").text.at (0), L"the offset moved every address");

            lines = rig.RunOk ("SYMLIST src").text;
            Assert::AreEqual ((size_t) 2, lines.size());
            Assert::AreEqual (std::string ("$1300 START (src)"), lines[0]);

            Assert::AreEqual (std::string ("Saved 2 symbols from src to C:\\Work\\out.dbg."), rig.RunOk ("SYMSRC SAVE out.dbg").text.at (0));
            Assert::AreEqual (std::string ("; by address\nSTART=$1300\nLOOP=$1310\n"), rig.files.PeekContent (L"C:\\Work\\out.dbg"));

            rig.RunFails ("SYMUSER LOAD bad.txt",     "not a symbol file");
            rig.RunFails ("SYMUSER LOAD missing.dbg", "file not found");
            rig.RunFails ("SYMUSER LOAD prog.dbg,zz", "invalid arguments");
            rig.RunFails ("SYMLIST bogus",            "invalid arguments");
            Assert::AreEqual ((int) CommandStatus::Error, (int) rig.Run ("SYMUSER LOAD").status);
        }



        TEST_METHOD (SYM_Load_ReportsSymbolsWithRegisterNames)
        {
            Rig                       rig;
            std::vector<std::string>  lines;



            rig.files.WriteAllText (L"C:\\Work\\one.dbg",  "x=$0300\nloop=$0310\n");
            rig.files.WriteAllText (L"C:\\Work\\many.dbg", "A=$0300\nPC=$0310\nS=$0320\n");
            rig.files.WriteAllText (L"C:\\Work\\none.dbg", "loop=$0310\n");

            lines = rig.RunOk ("SYMUSER LOAD one.dbg").text;
            Assert::AreEqual (std::string ("The file defines X, a register's name. X is now the symbol; @X is the register."), lines.at (1));

            lines = rig.RunOk ("SYMUSER2 LOAD many.dbg").text;
            Assert::AreEqual (std::string ("The file defines A, S and PC, the names of registers. Each is now the symbol; @A, @S and @PC are the registers."), lines.at (1));

            lines = rig.RunOk ("SYMSRC LOAD none.dbg").text;
            Assert::AreEqual ((size_t) 1, lines.size(), L"no register names, no note");
        }



        //  A cc65 debug file with one label and one equate. WIDTH is 40, the
        //  width of the text screen, and never an address.
        static constexpr const char * kEquateDebugFile =
            "version\tmajor=2,minor=0\n"
            "file\tid=0,name=\"prog.a65\",size=10,mtime=0,mod=0\n"
            "seg\tid=0,name=\"CODE\",start=0x0300,size=3,addrsize=absolute,type=rw\n"
            "span\tid=0,seg=0,start=0,size=3\n"
            "line\tid=0,file=0,line=4,span=0\n"
            "sym\tid=0,name=\"start\",addrsize=absolute,scope=0,val=0x0300,seg=0,type=lab\n"
            "sym\tid=1,name=\"WIDTH\",addrsize=zeropage,scope=0,val=0x0028,type=equ\n"
            "scope\tid=0,name=\"\",mod=0\n";



        TEST_METHOD (SYM_Load_Cc65Equates_AreConstants)
        {
            Rig                       rig;
            std::vector<std::string>  lines;
            Word                      value = 0;
            std::string               json;



            rig.files.WriteAllText (L"C:\\Work\\prog.dbg", kEquateDebugFile);
            rig.RunOk ("SYMUSER LOAD \"prog.dbg\"");

            Assert::AreEqual (std::string ("$0028 WIDTH (user, constant)"), rig.RunOk ("SYM WIDTH").text.at (0), L"marked as a constant");
            Assert::AreEqual (std::string ("$0300 start (user)"),           rig.RunOk ("SYM start").text.at (0), L"a label is not");
            Assert::IsTrue   (rig.session.TryResolveSymbol ("width", value), L"a constant resolves in expressions");
            Assert::AreEqual ((Word) 0x0028, value);
            rig.RunFails     ("SYMUSER 28", "symbol not found");

            json = ReplyJson::WriteReply (rig.RunOk ("SYM WIDTH"), std::nullopt);
            Assert::IsTrue   (json.find ("\"constant\":true") != std::string::npos, L"the channel marks it too");
            json = ReplyJson::WriteReply (rig.RunOk ("SYM start"), std::nullopt);
            Assert::IsTrue   (json.find ("\"constant\":false") != std::string::npos);

            lines = rig.RunOk ("SYMLIST user").text;
            Assert::AreEqual ((size_t) 2, lines.size());
            Assert::AreEqual (std::string ("$0028 WIDTH (user, constant)"), lines[0]);
            Assert::AreEqual (std::string ("$0300 start (user)"),           lines[1]);
        }



        TEST_METHOD (SYM_Load_Offset_MovesLabelsButNotConstants)
        {
            Rig  rig;



            rig.files.WriteAllText (L"C:\\Work\\prog.dbg", kEquateDebugFile);
            rig.RunOk ("SYMUSER LOAD \"prog.dbg\",1000");

            Assert::AreEqual (std::string ("$1300 start (user)"),           rig.RunOk ("SYM start").text.at (0), L"a label moves");
            Assert::AreEqual (std::string ("$0028 WIDTH (user, constant)"), rig.RunOk ("SYM WIDTH").text.at (0), L"a constant does not");
        }



        TEST_METHOD (SYM_SaveAndLoad_KeepsConstants)
        {
            Rig  rig;



            rig.files.WriteAllText (L"C:\\Work\\prog.dbg", kEquateDebugFile);
            rig.RunOk ("SYMUSER LOAD \"prog.dbg\"");
            rig.RunOk ("SYMUSER SAVE out.sym");
            Assert::AreEqual (std::string ("; by address\nstart=$0300\n; constants\nWIDTH=$0028\n"), rig.files.PeekContent (L"C:\\Work\\out.sym"));

            rig.RunOk ("SYMUSER2 LOAD out.sym,1000");
            Assert::AreEqual (std::string ("$1300 start (user2)"),           rig.RunOk ("SYMUSER2 start").text.at (0));
            Assert::AreEqual (std::string ("$0028 WIDTH (user2, constant)"), rig.RunOk ("SYMUSER2 WIDTH").text.at (0), L"still a constant, and still not moved");
        }



        TEST_METHOD (SYM_Save_OffsetIsAnError)
        {
            Rig  rig;



            rig.RunOk ("SYM START = 300");

            rig.RunFails ("SYMUSER SAVE out.sym,1000", "invalid arguments");
            Assert::IsFalse (rig.files.Exists (L"C:\\Work\\out.sym"), L"nothing written");
        }



        TEST_METHOD (SYM_Clear_OfTheDebugFilesTable_DropsItsLines)
        {
            Rig  rig;



            rig.files.WriteAllText (L"C:\\Work\\prog.dbg",
                "version\tmajor=2,minor=0\n"
                "file\tid=0,name=\"prog.a65\",size=10,mtime=0,mod=0\n"
                "seg\tid=0,name=\"CODE\",start=0x0300,size=3,addrsize=absolute,type=rw\n"
                "span\tid=0,seg=0,start=0,size=3\n"
                "line\tid=0,file=0,line=4,span=0\n"
                "sym\tid=0,name=\"start\",addrsize=absolute,scope=0,val=0x0300,seg=0,type=lab\n"
                "scope\tid=0,name=\"\",mod=0\n");

            rig.RunOk ("SYMSRC LOAD \"prog.dbg\"");

            rig.RunOk ("SYMUSER CLEAR");
            Assert::IsTrue (rig.session.GetFiles().HasDebugFile(), L"another table's clear leaves the file");

            rig.RunOk ("SYMSRC CLEAR");
            Assert::IsFalse (rig.session.GetFiles().HasDebugFile());
            Assert::IsTrue  (rig.session.GetFiles().GetLineTable().GetPositionsAt (0x0302).empty());
        }



        TEST_METHOD (SYM_Load_Cc65DebugFile_SegmentPast64KIsDropped)
        {
            Rig  rig;



            rig.files.WriteAllText (L"C:\\Work\\far.dbg",
                "version\tmajor=2,minor=0\n"
                "file\tid=0,name=\"far.a65\",size=10,mtime=0,mod=0\n"
                "seg\tid=0,name=\"CODE\",start=0x0300,size=3,addrsize=absolute,type=rw\n"
                "seg\tid=1,name=\"FAR\",start=0x010300,size=3,addrsize=far,type=rw\n"
                "span\tid=0,seg=0,start=0,size=3\n"
                "span\tid=1,seg=1,start=0,size=3\n"
                "line\tid=0,file=0,line=4,span=0\n"
                "line\tid=1,file=0,line=9,span=1\n"
                "scope\tid=0,name=\"\",mod=0\n");

            rig.RunOk ("SYMUSER LOAD \"far.dbg\"");
            Assert::AreEqual ((size_t) 1, rig.session.GetFiles().GetLineTable().GetPositionsAt (0x0300).size(), L"the far segment does not fold into bank 0");

            rig.RunOk ("SYMUSER LOAD \"far.dbg\",1000");
            Assert::AreEqual ((size_t) 1, rig.session.GetFiles().GetLineTable().GetPositionsAt (0x1300).size());
        }



        TEST_METHOD (SYM_Load_Offset_LeavesConstantsAlone)
        {
            Rig   rig;
            Word  address = 0;



            rig.files.WriteAllText (L"C:\\Work\\prog.dbg",
                "version\tmajor=2,minor=0\n"
                "file\tid=0,name=\"prog.a65\",size=10,mtime=0,mod=0\n"
                "seg\tid=0,name=\"CODE\",start=0x0300,size=3,addrsize=absolute,type=rw\n"
                "sym\tid=0,name=\"start\",addrsize=absolute,scope=0,val=0x0300,seg=0,type=lab\n"
                "sym\tid=1,name=\"count\",addrsize=zeropage,scope=0,val=0x0003,type=equ\n"
                "scope\tid=0,name=\"\",mod=0\n");

            rig.RunOk ("SYMUSER LOAD \"prog.dbg\",1000");
            Assert::IsTrue   (rig.session.TryResolveSymbol ("start", address));
            Assert::AreEqual ((Word) 0x1300, address, L"a label moves");
            Assert::IsTrue   (rig.session.TryResolveSymbol ("count", address));
            Assert::AreEqual ((Word) 0x0003, address, L"a constant does not");
        }



        TEST_METHOD (SYM_AssignToAKeyword_AddsTheSymbol)
        {
            Rig  rig;



            Assert::AreEqual (std::string ("$0300 CLEAR (user)"), rig.RunOk ("SYM CLEAR = 300").text.at (0));
            Assert::AreEqual (std::string ("$0301 ON (user)"),    rig.RunOk ("SYM ON = 301").text.at (0));
            Assert::AreEqual (std::string ("$0302 LOAD (user)"),  rig.RunOk ("SYM LOAD = 302").text.at (0));
            Assert::AreEqual ((size_t) 3, rig.session.GetSymbols().GetCount (SymbolTableId::User));
        }



        TEST_METHOD (SYM_LoadAndSave_QuotedNameKeepsItsSpacing)
        {
            Rig  rig;



            rig.files.WriteAllText (L"C:\\Work\\my  labels.sym", "0300 START\n");
            rig.RunOk ("SYMUSER LOAD \"my  labels.sym\"");
            rig.RunOk ("SYMUSER SAVE \"out\ttab.sym\"");
            Assert::IsTrue (rig.files.Exists (L"C:\\Work\\out\ttab.sym"), L"a tab stays a tab");
        }
    };
}
