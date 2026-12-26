#include "Pch.h"

#include "Debugger/AppleWinFormatter.h"
#include "Debugger/DebugHandlerSet.h"
#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/ReplyJson.h"
#include "HandlerTestRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  StopTextTests
//
//  A stop's text has the breakpoint, its name, and what it was set on.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (StopTextTests)
    {
    public:

        struct Rig
        {
            HandlerRig<BreakpointHandlers>  rig;
            DebugHandlerSet                 handlers;



            Rig()
            {
                handlers.Attach (rig.session);
                rig.files.WriteAllText (L"C:\\Work\\prog.sym", "1205 DRAWSPR\n0412 SCORE\n");
                rig.RunOk ("SYMUSER LOAD prog.sym");
            }


            void Run (std::initializer_list<const char *> lines)
            {
                for (const char * line : lines)
                {
                    rig.RunOk (line);
                }
            }


            StopEvent StopAt (Word pc)
            {
                rig.target.registers.pc = pc;
                Assert::IsTrue (rig.session.ShouldStopBefore (pc), L"the machine stops");
                rig.target.Stop (StopEvent { StopReason::Breakpoint, pc });
                return rig.sink.stops.back();
            }


            StopEvent StopOnAccess (Word address, Byte value, BusAccess access, std::optional<Byte> previous)
            {
                rig.session.OnInstruction (0x1203);
                rig.session.GetWatchpoints().OnWatchedAccess (address, value, access, previous);
                Assert::IsTrue (rig.session.HasPendingStop(), L"the access stops the machine");
                rig.target.Stop (StopEvent { StopReason::Watchpoint, 0x1206 });
                return rig.sink.stops.back();
            }
        };


        static void AssertText (const char * expected, const StopEvent & stop)
        {
            Assert::AreEqual (std::string (expected), AppleWinFormatter::FormatStop (stop));
        }


        TEST_METHOD (AnAddressHasItsNameSymbolAndCondition)
        {
            std::unique_ptr<Rig>  rig = std::make_unique<Rig>();



            rig->Run ({ "BP 1205", "BPNAME 0 \"draw loop\"" });
            AssertText ("Breakpoint #0 \"draw loop\" at $1205 (DRAWSPR)", rig->StopAt (0x1205));

            rig->rig.target.registers.x = 6;
            rig->Run ({ "BPC *", "BP 1205 IF X > 5" });
            AssertText ("Breakpoint #0 at $1205 (DRAWSPR) if X > 5", rig->StopAt (0x1205));

            rig->Run ({ "BPC *", "BP 1300:130F" });
            AssertText ("Breakpoint #0 at $1303 in $1300-$130F", rig->StopAt (0x1303));
        }


        TEST_METHOD (ASourceLineIsAfterTheAddress)
        {
            StopEvent  stop;



            stop.reason              = StopReason::Breakpoint;
            stop.pc                  = 0x1205;
            stop.breakpointId        = 4;
            stop.breakpoint          = BreakpointInfo();
            stop.breakpoint->id      = 4;
            stop.breakpoint->address = 0x1205;
            stop.sourceFile          = "game.c";
            stop.sourceLine          = 42;
            AssertText ("Breakpoint #4 at $1205, game.c line 42", stop);

            stop.breakpoint->condition = "n > 5";
            stop.condition             = "n > 5";
            stop.conditionError        = "'n' isn't in scope here.";
            stop.breakpoint->temporary = true;
            stop.sourceLine            = 0;
            AssertText ("Breakpoint #4 at $1205 if n > 5, which can't be evaluated: 'n' isn't in scope here. Breakpoint removed.", stop);
        }


        TEST_METHOD (AnOpcodeARegisterABrkAndAnInterruptHaveTheAddress)
        {
            std::unique_ptr<Rig>  rig  = std::make_unique<Rig>();
            StopEvent             stop;



            rig->rig.target.registers.a = 0x41;
            rig->Run   ({ "BPR A=41" });
            AssertText ("Breakpoint #0 when A=41, at $1205", rig->StopAt (0x1205));

            stop.reason           = StopReason::InvalidOpcode;
            stop.pc               = 0x0302;
            stop.breakpoint       = BreakpointInfo();
            stop.breakpoint->id   = 1;
            stop.breakpoint->kind = BreakpointKind::Opcode;
            stop.breakpoint->opcode = 0x6C;
            AssertText ("Breakpoint #1 on opcode $6C, at $0302", stop);

            stop.reason           = StopReason::Brk;
            stop.breakpoint->kind = BreakpointKind::Brk;
            AssertText ("Breakpoint #1 on BRK, at $0302", stop);

            stop.reason           = StopReason::Breakpoint;
            stop.breakpoint->kind = BreakpointKind::Interrupt;
            AssertText ("Breakpoint #1 on interrupt, at $0302", stop);
        }


        TEST_METHOD (ADataBreakpointHasItsRangeAndTheAccess)
        {
            std::unique_ptr<Rig>  rig = std::make_unique<Rig>();



            rig->Run   ({ "BPMW 400:4FF", "BPNAME 0 \"score\"" });
            AssertText ("Data breakpoint #0 \"score\" on write of $0400-$04FF: wrote $05 to $0412, by $1203", rig->StopOnAccess (0x0412, 5, BusAccess::Write, std::nullopt));

            rig->Run   ({ "BPC *", "BPMR 412" });
            AssertText ("Data breakpoint #0 on read of $0412 (SCORE): read $80, by $1203", rig->StopOnAccess (0x0412, 0x80, BusAccess::Read, std::nullopt));

            rig->Run   ({ "BPC *", "BPMV 6 7" });
            AssertText ("Data breakpoint #0 when $0006 becomes $07: wrote $07 (was $06), by $1203", rig->StopOnAccess (0x0006, 7, BusAccess::Write, (Byte) 6));
        }


        TEST_METHOD (ABeforeBreakpointHasNoValue)
        {
            StopEvent  stop;
            WatchHit   hit;



            hit.id       = 3;
            hit.address  = 0xC030;
            hit.accessPc = 0x0810;
            hit.access   = WatchAccess::Write;
            hit.mode     = WatchMode::Before;

            stop.reason              = StopReason::Watchpoint;
            stop.watch               = hit;
            stop.breakpoint          = BreakpointInfo();
            stop.breakpoint->id      = 3;
            stop.breakpoint->kind    = BreakpointKind::Memory;
            stop.breakpoint->mode    = WatchMode::Before;
            stop.breakpoint->access  = WatchAccess::ReadWrite;
            stop.breakpoint->address = 0xC030;
            stop.breakpoint->last    = 0xC030;
            AssertText ("Data breakpoint #3 on read or write of $C030, before the access: write, by $0810", stop);

            stop.breakpoint->last = 0xC03F;
            AssertText ("Data breakpoint #3 on read or write of $C030-$C03F, before the access: write of $C030, by $0810", stop);
        }


        TEST_METHOD (ADiskReportKeepsItsOtherLines)
        {
            StopEvent    stop;
            std::string  text;
            std::string  plain;



            stop.reason              = StopReason::Disk;
            stop.breakpointId        = 3;
            stop.disk                = DiskReport();
            stop.disk->breakpointId  = 3;
            stop.disk->event         = DiskEvent::SectorRead;
            stop.disk->field         = DiskFieldEvent();
            plain                    = AppleWinFormatter::FormatStop (stop);

            stop.breakpoint          = BreakpointInfo();
            stop.breakpoint->id      = 3;
            stop.breakpoint->name    = "boot";
            stop.breakpoint->kind    = BreakpointKind::Disk;
            stop.breakpoint->disk    = DiskBreakSpec();
            stop.breakpoint->disk->event = DiskEvent::SectorRead;
            text                     = AppleWinFormatter::FormatStop (stop);

            Assert::IsTrue   (text.starts_with ("Disk breakpoint #3 \"boot\" on sector read, any track any sector: sector read, track $00"), TextEncoding::NarrowToWide (text).c_str());
            Assert::AreEqual (plain.substr (plain.find ('\n')), text.substr (text.find ('\n')), L"the lines after the first");
        }


        //  A temporary breakpoint is gone by the time the stop is reported.
        TEST_METHOD (ATemporaryBreakpointIsDescribedAndRemoved)
        {
            std::unique_ptr<Rig>  rig  = std::make_unique<Rig>();
            StopEvent             stop;



            rig->Run   ({ "BP 1205", "BPCHANGE 0 T" });
            stop = rig->StopAt (0x1205);

            AssertText     ("Breakpoint #0 at $1205 (DRAWSPR). Breakpoint removed.", stop);
            Assert::IsTrue (rig->rig.session.GetBreakpoints().GetAll().empty());
            Assert::AreEqual (AppleWinFormatter::FormatStop (stop), rig->rig.session.GetLastStopText(), L"the status bar's text");
        }


        TEST_METHOD (AScanlineABeamPositionAndAFrameHaveThePlace)
        {
            std::unique_ptr<Rig>  rig  = std::make_unique<Rig>();
            StopEvent             stop;
            std::string           json;



            rig->rig.target.videoPosition = { 0x10, 0 };
            rig->Run ({ "BPBEAM 54 30" });
            rig->rig.target.videoPosition = { 0x54, 0x32 };
            stop = rig->StopAt (0x1205);
            json = ReplyJson::WriteStopped (stop, std::nullopt);
            AssertText     ("Beam position, scanline $54, cycle $30, at $1205. Breakpoint removed.", stop);
            Assert::IsTrue (json.find ("\"beam\":{\"kind\":\"position\",\"scanline\":84,\"cycle\":48}") != std::string::npos, TextEncoding::NarrowToWide (json).c_str());
            Assert::IsTrue (json.find ("\"reason\":\"breakpoint\"") != std::string::npos, TextEncoding::NarrowToWide (json).c_str());

            rig->Run ({ "BPV 60" });
            rig->rig.target.videoPosition = { 0x60, 1 };
            AssertText ("Scanline $60, at $1205. Breakpoint removed.", rig->StopAt (0x1205));

            rig->Run ({ "BPV 70:7F" });
            rig->rig.target.videoPosition = { 0x70, 1 };
            AssertText ("Scanlines $70-$7F, at $1205. Breakpoint removed.", rig->StopAt (0x1205));

            rig->rig.session.SetBeamBreak (0x80 * 65, 1, true);
            rig->rig.target.videoPosition = { 0x80, 1 };
            AssertText ("Frame complete, at $1205", rig->StopAt (0x1205));
        }


        TEST_METHOD (TheStopsJsonHasTheBreakpoint)
        {
            std::unique_ptr<Rig>  rig  = std::make_unique<Rig>();
            std::string           json;



            rig->Run ({ "BP 1205", "BPNAME 0 \"draw loop\"" });
            json = ReplyJson::WriteStopped (rig->StopAt (0x1205), std::nullopt);

            Assert::IsTrue (json.find ("\"breakpointId\":0") != std::string::npos, TextEncoding::NarrowToWide (json).c_str());
            Assert::IsTrue (json.find ("\"breakpoint\":{\"id\":0") != std::string::npos, TextEncoding::NarrowToWide (json).c_str());
            Assert::IsTrue (json.find ("\"name\":\"draw loop\"") != std::string::npos, TextEncoding::NarrowToWide (json).c_str());
        }
    };
}
