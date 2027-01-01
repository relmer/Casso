#include "Pch.h"

#include "Debugger/CpmSymbols.h"
#include "Debugger/Handlers/DataDirectiveHandlers.h"
#include "Debugger/Project/DebugProject.h"
#include "Ui/Debugger/DebuggerViewState.h"
#include "Ui/Debugger/GoToAddressText.h"
#include "Ui/Debugger/SymbolActions.h"
#include "Ui/Debugger/Panes/DisassemblySymbols.h"
#include "Ui/Debugger/Panes/ToolPanes.h"
#include "Z80MachineRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Z80SymbolTests
//
//  The Z80's symbols: CP/M's, a program file's, and where
//  each processor's are used.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (Z80SymbolTests)
    {
    public:

        using Card = Z80MachineRig::Card;

        static constexpr const char  * kpszSymFile = "0004 STORE\t0006 AGAIN\t0009 NEXT\t2000 CELL\r\n";
        static constexpr Word          kBios       = 0x9A00;



        struct Rig : Z80MachineRig
        {
            explicit Rig (Card which = Card::SoftCard) : Z80MachineRig (which)
            {
                Start();
                Assert::AreEqual (S_OK, files.WriteAllText (L"C:\\Work\\prog.sym", kpszSymFile));
            }

            //  CP/M's jumps in page zero.
            void PutBios (Word bios)
            {
                Word  warm = (Word) (bios + 3);



                PutZ80 (0x0000, { 0xC3, (Byte) (warm & 0xFF), (Byte) (warm >> 8) });
                PutZ80 (0x0005, { 0xC3, 0x06, 0x90 });
            }

            Word Resolve (const std::string & name, DebugProcessor processor = DebugProcessor::Z80)
            {
                Word  address = 0;



                return session.TryResolveSymbol (processor, name, address) ? address : (Word) 0xFFFF;
            }
        };



        static std::wstring  Wide (const std::string & text) { return TextEncoding::NarrowToWide (text); }

        static std::string  Join (const Reply & reply)
        {
            std::string  text;



            for (const std::string & line : reply.text)
            {
                text += line + "\n";
            }

            return text;
        }

        static bool  Has (const std::string & text, const std::string & part) { return text.find (part) != std::string::npos; }



        TEST_METHOD (PageZerosNamesAreBuiltIn)
        {
            for (Card card : { Card::SoftCard, Card::ZRam, Card::Premium })
            {
                Rig  rig (card);



                Assert::AreEqual ((Word) 0x0000, rig.Resolve ("WBOOT"));
                Assert::AreEqual ((Word) 0x0005, rig.Resolve ("BDOS"));
                Assert::AreEqual ((Word) 0x005C, rig.Resolve ("fcb"));
                Assert::AreEqual ((Word) 0x0080, rig.Resolve ("DBUFF"));
                Assert::AreEqual ((Word) 0x0100, rig.Resolve ("TPA"));
                Assert::AreEqual ((Word) 0xFFFF, rig.Resolve ("CONOUT"), L"there is no BIOS yet");
                Assert::AreEqual ((Word) 0xFFFF, rig.Resolve ("BDOS", DebugProcessor::M6502), L"not the 6502's");
            }
        }



        TEST_METHOD (TheBiosEntriesFollowTheJumpAtZero)
        {
            Rig  rig;



            rig.PutBios (kBios);
            rig.RunOk ("SYM BDOS");
            Assert::AreEqual (kBios,                  rig.Resolve ("BOOT"));
            Assert::AreEqual ((Word) (kBios + 0x03),  rig.Resolve ("WBOOTE"));
            Assert::AreEqual ((Word) (kBios + 0x0C),  rig.Resolve ("CONOUT"));
            Assert::AreEqual ((Word) (kBios + 0x30),  rig.Resolve ("SECTRAN"));
            Assert::AreEqual ((Word) 0x0000,          rig.Resolve ("WBOOT"));

            rig.PutBios (0xA600);
            rig.RunOk ("SYM BDOS");
            Assert::AreEqual ((Word) 0xA60C, rig.Resolve ("CONOUT"), L"CP/M in another place");

            //  A jump that isn't to a table's second entry, and then none at 0005.
            rig.PutZ80 (0x0001, { 0x04 });
            rig.RunOk ("SYM BDOS");
            Assert::AreEqual ((Word) 0xFFFF, rig.Resolve ("CONOUT"));

            rig.PutZ80 (0x0001, { 0x03 });
            rig.RunOk ("SYM BDOS");
            Assert::AreEqual ((Word) 0xA60C, rig.Resolve ("CONOUT"));
            rig.PutZ80 (0x0005, { 0x00 });
            rig.RunOk ("SYM BDOS");
            Assert::AreEqual ((Word) 0xFFFF, rig.Resolve ("CONOUT"));
            Assert::AreEqual ((Word) 0x0005, rig.Resolve ("BDOS"));
        }



        //  A program often has a label for CONOUT, START, or BDOS.
        TEST_METHOD (AProgramsNameIsAheadOfABuiltInOne)
        {
            Rig                   rig;
            DebuggerViewState     view;
            DebuggerViewSnapshot  snapshot;
            std::string           name;
            SymbolTableId         table = SymbolTableId::Main;



            rig.PutBios (kBios);
            rig.RunOk ("SYM CONOUT = 0123");
            rig.RunOk ("SYM START = 0100");
            Assert::AreEqual ((Word) 0x0123, rig.Resolve ("CONOUT"));
            Assert::IsTrue   (rig.session.GetSymbols().TryFindName (0x0100, name, table));
            Assert::AreEqual (std::string ("START"), name);
            Assert::AreEqual ((Word) (kBios + 0x09), rig.Resolve ("CONIN"));

            snapshot = view.Build (rig.session);
            Assert::AreEqual ((Word) 0x0123, GoToAddressText::FindSymbol ("CONOUT", &snapshot, DebugProcessor::Z80).value_or (0));
        }



        TEST_METHOD (AFileLoadedWithTheZ80CurrentIsTheZ80s)
        {
            Rig      rig;
            Reply    reply;
            size_t   ours = rig.session.GetSymbols (DebugProcessor::M6502).GetCount (SymbolTableId::User);



            rig.RunOk ("SYM LOAD prog.sym");
            Assert::AreEqual ((Word) 0x0009, rig.Resolve ("NEXT"));
            Assert::AreEqual ((Word) 0xFFFF, rig.Resolve ("NEXT", DebugProcessor::M6502));
            Assert::AreEqual (ours,          rig.session.GetSymbols (DebugProcessor::M6502).GetCount (SymbolTableId::User));

            //  The other processor's with a prefix.
            rig.RunOk ("CPU 6502");
            rig.RunFails ("SYM NEXT", "symbol not found");
            Assert::IsTrue   (Has (Join (rig.RunOk ("Z80:SYM NEXT")), "0009"));
            rig.RunOk ("Z80:SYM EXTRA = 1234");
            rig.RunOk ("SYM MINE = 0300");
            Assert::AreEqual ((Word) 0x1234, rig.Resolve ("EXTRA"));
            Assert::AreEqual ((Word) 0xFFFF, rig.Resolve ("EXTRA", DebugProcessor::M6502));
            Assert::AreEqual ((Word) 0x0300, rig.Resolve ("MINE",  DebugProcessor::M6502));
            Assert::AreEqual ((Word) 0xFFFF, rig.Resolve ("MINE"));

            rig.RunOk ("Z80:SYMUSER CLEAR");
            Assert::AreEqual ((Word) 0xFFFF, rig.Resolve ("NEXT"));
            Assert::AreEqual ((Word) 0x0300, rig.Resolve ("MINE",  DebugProcessor::M6502));
        }



        //  A debug file is for a 6502 program whichever processor is current.
        TEST_METHOD (ADebugFileIsThe6502s)
        {
            Rig  rig;



            Assert::AreEqual (S_OK, rig.files.WriteAllText (L"C:\\Work\\prog.dbg",
                                                            "version\tmajor=2,minor=0\n"
                                                            "file\tid=0,name=\"main.a65\",size=10,mtime=0,mod=0\n"
                                                            "mod\tid=0,name=\"main\",file=0\n"
                                                            "seg\tid=0,name=\"CODE\",start=0x0300,size=4,addrsize=absolute,type=rw\n"
                                                            "scope\tid=0,name=\"\",mod=0\n"
                                                            "sym\tid=0,name=\"start\",addrsize=absolute,scope=0,val=0x0300,seg=0,type=lab\n"));
            rig.RunOk ("SYM LOAD prog.dbg");
            Assert::AreEqual ((Word) 0x0300, rig.Resolve ("start", DebugProcessor::M6502));
            Assert::AreEqual ((Word) 0xFFFF, rig.Resolve ("start"));
            Assert::IsTrue   (rig.session.GetProcessor() == DebugProcessor::Z80);
        }



        TEST_METHOD (TheListingHasTheZ80sNames)
        {
            Rig          rig;
            std::string  text;



            rig.RunOk ("SYM LOAD prog.sym");
            text = Join (rig.RunOk ("U 0002"));
            Assert::IsTrue (Has (text, "(CELL),A"), Wide (text).c_str());

            //  STORE is inside an instruction in page zero, where a file's
            //  symbols are mostly equates, so it does not cut the line.
            Assert::IsTrue (Has (text, "32 00 20"), Wide (text).c_str());

            text = Join (rig.RunOk ("M6502:U 0300"));
            Assert::IsFalse (Has (text, "CELL"), Wide (text).c_str());
        }



        TEST_METHOD (AnInstructionStopsShortOfALabel)
        {
            std::vector<Byte>  code    = { 0x32, 0x3E, 0x01, 0xC9 };      // the first byte hides LD A,1
            SymbolTable        symbols;
            Rig                rig;
            DisassemblyData    data;



            rig.PutZ80 (0x0200, { code[0], code[1], code[2], code[3] });
            (void) DataDirectiveHandlers::DisassembleZ80 (rig.target, &symbols, 0x0200, std::nullopt, 2, data);
            Assert::AreEqual ((size_t) 3, data.lines[0].instruction.bytes.size());

            symbols.Add (SymbolTableId::User, "ENTRY", 0x0201);
            data = DisassemblyData();
            (void) DataDirectiveHandlers::DisassembleZ80 (rig.target, &symbols, 0x0200, std::nullopt, 2, data);
            Assert::AreEqual ((size_t) 1,            data.lines[0].instruction.bytes.size());
            Assert::AreEqual (std::string ("ENTRY"), data.lines[1].label);
            Assert::AreEqual (std::string ("LD"),    data.lines[1].instruction.mnemonic);
        }



        //  With CP/M in memory, the jump at 0005 starts a line whatever the
        //  bytes before it are.
        TEST_METHOD (TheJumpAtBdosStartsALine)
        {
            Rig              rig;
            DisassemblyData  data;



            rig.PutZ80 (0x0004, { 0x01, 0xC3, 0x06, 0x90 });
            (void) DataDirectiveHandlers::DisassembleZ80 (rig.target, &rig.session.GetSymbols(), 0x0004, std::nullopt, 2, data);
            Assert::AreEqual ((size_t) 3, data.lines[0].instruction.bytes.size());

            rig.PutBios (kBios);
            rig.RunOk ("SYM BDOS");
            data = DisassemblyData();
            (void) DataDirectiveHandlers::DisassembleZ80 (rig.target, &rig.session.GetSymbols(), 0x0004, std::nullopt, 2, data);
            Assert::AreEqual (std::string ("CDISK"), data.lines[0].label);
            Assert::AreEqual (std::string ("BDOS"),  data.lines[1].label);
            Assert::AreEqual (std::string ("JP"),    data.lines[1].instruction.mnemonic);
        }



        //  The file's symbols are hidden while another program is in the
        //  Z80's memory.
        TEST_METHOD (AnotherProgramHidesAFilesSymbols)
        {
            Rig                rig;
            std::string        name;
            SymbolTableId      table = SymbolTableId::Main;
            std::vector<Byte>  code  = { 0x3C, 0x3D, 0x3E, 0x07, 0x18, 0xFA };         // 0300  INC A, DEC A, LD A,7, JR $0300



            Assert::AreEqual (S_OK, rig.files.WriteAllText (L"C:\\Work\\three.sym", "0300 FIRST\n0301 SECOND\n0302 THIRD\n"));
            rig.PutZ80 (0x0300, { code[0], code[1], code[2], code[3], code[4], code[5] });
            rig.RunOk ("SYM LOAD three.sym");
            rig.RunOk ("R PC = 0300");
            rig.RunOk ("BP 0302");
            rig.CheckStop (StopReason::Breakpoint, DebugProcessor::Z80, 0x0302, "in the program");
            Assert::IsTrue   (rig.session.GetSymbols().TryFindName (0x0301, name, table));

            rig.PutZ80 (0x0300, { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x18, 0xF8 });
            rig.CheckStop (StopReason::Breakpoint, DebugProcessor::Z80, 0x0302, "in another program");
            Assert::IsFalse  (rig.session.GetSymbols().TryFindName (0x0301, name, table));
            Assert::AreEqual ((size_t) 1,    rig.session.GetFiles (DebugProcessor::Z80).GetStaleFileNames().size());

            rig.PutZ80 (0x0300, { code[0], code[1], code[2], code[3], code[4], code[5] });
            rig.CheckStop (StopReason::Breakpoint, DebugProcessor::Z80, 0x0302, "in the first again");
            Assert::IsTrue   (rig.session.GetSymbols().TryFindName (0x0301, name, table));
        }



        //  A condition uses the symbols of the breakpoint's processor, whichever
        //  processor is current.
        TEST_METHOD (AConditionUsesTheBreakpointsProcessorsNames)
        {
            Rig                   rig;
            DebuggerViewState     view;
            DebuggerViewSnapshot  snapshot;
            Word                  address = 0;



            rig.RunOk ("SYM LOAD prog.sym");
            rig.RunOk ("CPU 6502");
            rig.RunOk ("SYM NEXT = 0303");
            rig.RunOk ("Z80:BP NEXT");
            Assert::AreEqual ((Word) 0x0009, rig.session.GetBreakpoints().GetAll().back().first);

            rig.RunOk ("Z80:BP 000C IF PC == NEXT + 3");
            rig.RunOk ("BPC 0");
            rig.CheckStop (StopReason::Breakpoint, DebugProcessor::Z80, 0x000C, "a condition with a name");

            snapshot = view.Build (rig.session);
            Assert::AreEqual ((Word) 0x0009, GoToAddressText::FindSymbol ("next", &snapshot, DebugProcessor::Z80).value_or (0));
            Assert::AreEqual ((Word) 0x0303, GoToAddressText::FindSymbol ("next", &snapshot, DebugProcessor::M6502).value_or (0));
            Assert::IsTrue   (GoToAddressText::TryParseGoTo (L"NEXT", &snapshot, address));
            Assert::AreEqual ((Word) 0x0009, address, L"the Z80 is current after its stop");
        }



        TEST_METHOD (AStopAndABreakpointHaveTheZ80sName)
        {
            Rig                   rig;
            DebuggerViewState     view;
            DebuggerViewSnapshot  snapshot;



            rig.RunOk ("SYM LOAD prog.sym");
            rig.RunOk ("BP 0009");
            rig.CheckStop (StopReason::Breakpoint, DebugProcessor::Z80, 0x0009, "at a name");
            Assert::AreEqual (std::string ("NEXT"), rig.sink.stops.back().breakpoint.value().symbol);

            snapshot = view.Build (rig.session);
            Assert::AreEqual (std::string ("NEXT"), snapshot.breakpoints.at (0).label);
        }



        TEST_METHOD (TheTraceHasTheZ80sNames)
        {
            for (Card card : { Card::SoftCard, Card::Premium })
            {
                Rig          rig  (card);
                std::string  text;



                rig.RunOk ("SYM LOAD prog.sym");
                rig.RunOk ("HISTORY ON");

                for (int i = 0; i < 40; i++)
                {
                    (void) rig.machine.GetRunner().StepOne();
                }

                text = Join (rig.RunOk ("HISTORY LAST 40"));
                Assert::IsTrue  (Has (text, "LD (CELL),A"), Wide (text).c_str());
                Assert::IsFalse (Has (text, "LD ($2000),A"), Wide (text).c_str());
            }
        }



        //  The Z80's symbols and files in a project, and the same project on a
        //  machine without a Z80.
        TEST_METHOD (AProjectHasEachProcessorsSymbols)
        {
            std::unique_ptr<Rig>      first    = std::make_unique<Rig>();     // on the heap, for the stack limit of the code analysis (C6262)
            DebugProject              project;
            DebugProject              read;
            std::string               text;
            std::string               error;
            std::vector<std::string>  failures;



            first->RunOk ("SYM LOAD prog.sym");
            first->RunOk ("SYM EXTRA = 1234");
            first->RunOk ("SYMBASIC OFF");
            first->RunOk ("M6502:SYM MINE = 0300");
            project.CaptureItems    (first->session);
            project.CaptureSettings (first->session);
            text = project.ToJson (L"C:\\Work");
            Assert::IsTrue   (Has (text, "\"cpu\""), Wide (text).c_str());
            Assert::IsTrue   (DebugProject::TryParse (text, L"C:\\Work", read, error), Wide (error).c_str());
            Assert::IsTrue   (read.symbolFiles == project.symbolFiles);
            Assert::IsTrue   (read.symbols     == project.symbols);

            for (const char * current : { "CPU 6502", "CPU Z80" })
            {
                std::unique_ptr<Rig>  second = std::make_unique<Rig>();



                second->RunOk (current);
                failures.clear();
                read.ApplyItems    (second->session, failures);
                read.ApplySettings (second->session, failures);
                Assert::AreEqual ((size_t) 0,    failures.size(), Wide (failures.empty() ? "" : failures[0]).c_str());
                Assert::AreEqual ((Word) 0x0009, second->Resolve ("NEXT"));
                Assert::AreEqual ((Word) 0x1234, second->Resolve ("EXTRA"));
                Assert::AreEqual ((Word) 0xFFFF, second->Resolve ("NEXT",  DebugProcessor::M6502));
                Assert::AreEqual ((Word) 0x0300, second->Resolve ("MINE",  DebugProcessor::M6502));
                Assert::IsFalse  (second->session.GetSymbols (DebugProcessor::Z80).IsEnabled   (SymbolTableId::Basic));
                Assert::IsTrue   (second->session.GetSymbols (DebugProcessor::M6502).IsEnabled (SymbolTableId::Basic));

                DebugProject::RemoveItems (second->session, read.GetLevel(), failures);
                Assert::AreEqual ((Word) 0xFFFF, second->Resolve ("NEXT"));
                Assert::AreEqual ((Word) 0xFFFF, second->Resolve ("EXTRA"));
                Assert::AreEqual ((Word) 0xFFFF, second->Resolve ("MINE",  DebugProcessor::M6502));
            }
        }



        TEST_METHOD (WithNoZ80_TheZ80sSettingsAreSkipped)
        {
            HandlerRig<RegisterHandlers>  rig;
            DebugHandlerSet               all;
            DebugProject                  project;
            std::vector<std::string>      failures;



            all.Attach (rig.session);
            project.settings = { "SYMBASIC OFF", "Z80:SYMMAIN OFF" };
            project.ApplySettings (rig.session, failures);
            Assert::AreEqual ((size_t) 0, failures.size());
            Assert::IsFalse  (rig.session.GetSymbols().IsEnabled (SymbolTableId::Basic));

            project.CaptureSettings (rig.session);
            Assert::IsTrue   (std::ranges::none_of (project.settings, [] (const std::string & line) { return line.starts_with ("Z80:"); }));
        }



        TEST_METHOD (TheSnapshotHasBothProcessorsSymbols)
        {
            Rig                         rig;
            DebuggerViewState           view;
            DebuggerViewSnapshot        snapshot;
            std::string                 name;
            Word                        address = 0;



            rig.RunOk ("SYM LOAD prog.sym");
            view.GetCodeViews().SetCodeAddress (0x0000, 0);
            snapshot = view.Build (rig.session);

            Assert::IsTrue   (snapshot.symbols    != nullptr);
            Assert::IsTrue   (snapshot.symbolsZ80 != nullptr);
            Assert::IsTrue   (std::ranges::find (snapshot.symbolsZ80->symbols, "CELL", &SymbolInfo::name) != snapshot.symbolsZ80->symbols.end());
            Assert::IsTrue   (std::ranges::find (snapshot.symbols->symbols,    "CELL", &SymbolInfo::name) == snapshot.symbols->symbols.end());

            auto  line = std::ranges::find_if (snapshot.code, [] (const DebuggerViewSnapshot::CodeLine & each) { return each.z80Operand.has_value(); });
            Assert::IsTrue   (line != snapshot.code.end());
            Assert::AreEqual (std::string ("LD (CELL),A"), line->instruction);

            DisassemblySymbols::GetLineSymbol (*line, (int) DisassemblyCells::kInstructionColumn, name, address);
            Assert::AreEqual (std::string ("CELL"), name);
            Assert::AreEqual ((Word) 0x2000,        address);
            Assert::AreEqual (std::string ("LD ($2000),A"), DisassemblyOptions::GetInstructionText (*line, false));
        }



        TEST_METHOD (ThePaneHasBothProcessorsTables)
        {
            auto                                  ours  = std::make_shared<DebuggerViewSnapshot::SymbolsState>();
            auto                                  z80   = std::make_shared<DebuggerViewSnapshot::SymbolsState>();
            SymbolsPane::Contents                 contents;
            std::vector<DxuiListView::Group>      groups;
            std::vector<DebuggerViewSnapshot::SymbolFileRow>  files = { { SymbolTableId::User, L"C:\\Work\\prog.sym", ProjectLevel::Disk, DebugProcessor::Z80 } };



            ours->tables  = { { "user", 1, true, SymbolTableId::User } };
            ours->symbols = { { "LOOP", 0x0300, SymbolTableId::User } };
            z80->tables   = { { "user", 1, true, SymbolTableId::User, { "prog.sym" }, DebugProcessor::Z80 }, { "src", 0, true, SymbolTableId::Src, {}, DebugProcessor::Z80 } };
            z80->symbols  = { { "LOOP", 0x0106, SymbolTableId::User } };

            contents = SymbolsPane::GetContents (*ours, SymbolsPane::Kind::User, SymbolsPane::Sort::Name, false, z80.get());
            Assert::AreEqual ((size_t) 2,     contents.tables.size());
            Assert::AreEqual ((size_t) 2,     contents.rows.size());
            Assert::AreEqual ((Word) 0x0106,  contents.rows[1].address);
            Assert::IsTrue   (contents.rows[1].processor == DebugProcessor::Z80);

            auto  cells = SymbolsPane::GetCells (contents.rows, "65C02");
            Assert::AreEqual (std::wstring (L"65C02"), cells[0][3].text);
            Assert::AreEqual (std::wstring (L"Z80"),   cells[1][3].text);

            groups = SymbolsPane::GetGroups (*ours, contents.tables, files, z80.get());
            Assert::AreEqual (std::wstring (L"user (1)"),                          groups[0].label);
            Assert::AreEqual (std::wstring (L"Z80 prog.sym (1), kept for this disk"), groups[1].label);
            Assert::IsTrue   (groups[0].key != groups[1].key);
        }



        TEST_METHOD (AnActionIsForItsProcessor)
        {
            Rig                rig;
            DebuggerViewState  view;



            rig.RunOk ("SYM LOAD prog.sym");
            rig.RunOk ("CPU 6502");
            rig.RunOk ("SYM NEXT = 0303");
            (void) view.GetCommands().ExecuteAction (rig.session, SymbolActions::GetRemoveSymbol ("USER", "NEXT", CommandMode::AppleWin, DebugProcessor::Z80));
            Assert::AreEqual ((Word) 0xFFFF, rig.Resolve ("NEXT"));
            Assert::AreEqual ((Word) 0x0303, rig.Resolve ("NEXT", DebugProcessor::M6502));

            (void) view.GetCommands().ExecuteAction (rig.session, SymbolActions::GetAddSymbol ("HERE", 0x0009, CommandMode::AppleWin, DebugProcessor::Z80));
            (void) view.GetCommands().ExecuteAction (rig.session, SymbolActions::GetEnableSymbols ("MAIN", false, CommandMode::AppleWin, DebugProcessor::Z80));
            Assert::AreEqual ((Word) 0x0009, rig.Resolve ("HERE"));
            Assert::IsFalse  (rig.session.GetSymbols (DebugProcessor::Z80).IsEnabled   (SymbolTableId::Main));
            Assert::IsTrue   (rig.session.GetSymbols (DebugProcessor::M6502).IsEnabled (SymbolTableId::Main));

            (void) view.GetCommands().ExecuteAction (rig.session, SymbolActions::GetClearSymbols ("USER", CommandMode::AppleWin, DebugProcessor::Z80));
            Assert::AreEqual ((Word) 0xFFFF, rig.Resolve ("HERE"));
            Assert::AreEqual ((Word) 0x0303, rig.Resolve ("NEXT", DebugProcessor::M6502));
        }
    };
}
