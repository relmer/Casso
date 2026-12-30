#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../BlockDeviceTests/CardBootRig.h"
#include "../Floppy35Tests/BootPayloadRig.h"
#include "EmuTests/EventCacheRebuild.h"
#include "EmuTests/InlineWorkQueue.h"
#include "EmuTests/ReverseSessionRig.h"
#include "Assembler.h"
#include "Core/TextEncoding.h"
#include "Ui/Debugger/Panes/InterruptTimeline.h"
#include "Debugger/DeviceEventText.h"
#include "Debugger/RegisterChangeSpec.h"
#include "Debugger/Events/ICommEventSink.h"
#include "Debugger/Events/MachineEventFeed.h"
#include "Devices/Floppy35/Gcr35Track.h"
#include "Devices/Network/W5100Registers.h"
#include "Devices/Tape/ITapeDeckPort.h"
#include "Machines/Apple2/Common/AppleMouse.h"
#include "Machines/Apple2/Common/CassettePort.h"
#include "Machines/Apple2/Common/ThunderClockCard.h"
#include "Shell/DebugEventLogs.h"
#include "Ui/Debugger/Panes/DiskLogText.h"
#include "../TestHelpers.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DeviceEventLogsTests
{
    static constexpr uint64_t  kFrameCycles = 17030;

    using Entry     = DebugEventEntry<IoEvent>;
    using DiskEntry = DebugEventEntry<Disk2Event>;



    //  Calls substitutes for DOS 3.3 and ProDOS, each with the entry points,
    //  parameters and return of the real one and a wait long enough for a
    //  keyframe to be taken in the middle of a call. A Mockingboard timer
    //  interrupts it all, and between the calls it changes the memory map,
    //  prints a character and toggles the cassette output.
    static constexpr const char *  s_kpszCalls = R"(
        .org $03D6
        JMP $AAFD

        .org $0800
        SEI
        LDA #<irq
        STA $03FE
        LDA #>irq
        STA $03FF
        LDA #$40
        STA $C40B
        LDA #$C0
        STA $C40E
        LDA #$00
        STA $C404
        LDA #$30
        STA $C405
        CLI
loop:   SEI
        STA $C001
        STA $C055
        STA $C054
        STA $C000
        STA $C005
        STA $C004
        LDA $C08B
        LDA $C08B
        LDA $C082
        CLI
        STA $C020
        LDA #$C1
        STA $C090
        JSR $03D6
        LDY #<block
        LDA #>block
        JSR $BD00
        JSR $BF00
        .byte $C8
        .word open
        JMP loop

irq:    LDA $C404
        LDA $45
        RTI

wait:   LDX #6
wait1:  LDY #0
wait2:  DEY
        BNE wait2
        DEX
        BNE wait1
        RTS

block:  .byte $01,$60,$01,$00,$11,$0F,$00,$00,$00,$00,$00,$00,$01,$00
open:   .byte $03
        .word path
        .word $1000
        .byte $00
path:   .byte 5,"/HELP"
name:   .byte "HELLO                         "

        .org $AAFD
        JSR wait
        LDA #$06
        STA $B5C5
        SEC
        RTS

        .org $B5BB
        .byte $01,$00,$00,$00,$00,$01,$06,$00
        .word name

        .org $BD00
        STY $48
        STA $49
        JSR wait
        LDA #$40
        STA block+13
        SEC
        RTS

        .org $BF00
        JMP $BF20

        .org $BF20
        PLA
        CLC
        ADC #4
        STA $BF9C
        PLA
        ADC #0
        STA $BF9D
        LDA #$80
        STA $BF9B
        JSR wait
        LDA #$00
        STA $BF9B
        LDA $BF9D
        PHA
        LDA $BF9C
        PHA
        SEC
        PHP
        LDA #$46
        RTI
)";





    //  Waits for the vertical blanking, turns graphics on in it, and turns text
    //  on part way down the picture after a loop. Then it reads a display
    //  switch in a loop.
    static constexpr const char *  s_kpszSplit = R"(
        .org $0800
loop:   LDA $C019
        BPL loop
in:     LDA $C019
        BMI in
        STA $C050
        LDY #8
wait1:  LDX #0
wait2:  DEX
        BNE wait2
        DEY
        BNE wait1
        LDA $C051
        LDX #8
bus:    LDA $C051
        DEX
        BNE bus
        JMP loop
)";





    //  Substitutes for DOS 3.3 and ProDOS that read and write memory at $2000.
    //  Each read stores the next number through the page, and each write
    //  is of a page the program filled with the next number, so two of the
    //  same sector, block or range have different bytes. The file read
    //  changes its parameters as it goes, as DOS's does.
    static constexpr const char *  s_kpszTransfers = R"(
        .org $0800
loop:   JSR fill
        LDA #$02
        STA block+12
        LDY #<block
        LDA #>block
        JSR $BD00
        LDA #$01
        STA block+12
        LDY #<block
        LDA #>block
        JSR $BD00
        LDA #$00
        STA $B5C3
        STA $B5C2
        LDA #$20
        STA $B5C4
        LDA #$10
        STA $B5C1
        JSR $AB06
        JSR fill
        JSR $BF00
        .byte $81
        .word blockio
        JSR $BF00
        .byte $80
        .word blockio
        JSR $BF00
        .byte $CA
        .word fileio
        JMP loop

fill:   INC number
        LDA number
        LDY #0
fill1:  STA $2000,Y
        STA $2100,Y
        INY
        BNE fill1
        RTS

number: .byte $00
block:  .byte $01,$60,$01,$00,$11,$0F,$00,$00,$00,$20,$00,$00,$01,$00
blockio:.byte $03,$60
        .word $2000
        .word $0007
fileio: .byte $04,$01
        .word $2000
        .word $0100
        .word $0020

        .org $AB06
        JSR fill
        LDA #$10
        STA $B5C3
        LDA #$00
        STA $B5C1
        CLC
        RTS

        .org $B5BB
        .byte $03,$02,$00,$00,$00,$00,$10,$00,$00,$20

        .org $BD00
        STY $48
        STA $49
        LDA block+12
        CMP #$02
        BEQ done
        JSR fill
done:   CLC
        RTS

        .org $BF00
        JMP $BF20

        .org $BF20
        PLA
        CLC
        ADC #4
        STA $BF9C
        PLA
        ADC #0
        STA $BF9D
        LDA #$80
        STA $BF9B
        JSR fill
        LDA #$00
        STA $BF9B
        LDA $BF9D
        PHA
        LDA $BF9C
        PHA
        CLC
        PHP
        LDA #$00
        RTI
)";





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Session
    //
    //  A machine with history and the logs on.
    //
    ////////////////////////////////////////////////////////////////////////////////

    struct Session
    {
        explicit Session (TestMachine & target) :
            machine    (target),
            controller (target),
            logs       (std::make_unique<DebugEventLogs> (target))
        {
            HRESULT  hr = controller.Start (ReverseSessionRig::MakeSettings (1));



            AssertSucceeded (hr, L"Start");

            logs->SetWorkQueue (&queue);
            logs->Start (&controller);
        }

        ~Session()
        {
            logs->Stop();
        }

        void  Run (uint64_t cycles)
        {
            uint64_t  spent = 0;



            while (spent < cycles)
            {
                spent += machine.GetRunner().StepOne();
            }
        }

        //  The log's entries, once they match a rebuild of all of history.
        std::vector<Entry>  GetRebuilt (IoLogKind kind)
        {
            std::vector<Entry>  entries;
            size_t              count = 0;
            HRESULT             hr    = controller.GetKeyframes().WaitForPending();



            AssertSucceeded (hr, L"WaitForPending");

            EventCacheRebuild::AssertMatches<IoEvent> (machine, controller, logs->GetIoCache (kind), std::make_unique<IoEventProbe> (kind), count);

            logs->GetIoCache (kind).CopySpan (0, UINT64_MAX, entries);
            Assert::IsTrue (count > 0, L"history has some of the entries");

            return entries;
        }

        //  The same for the disk log.
        std::vector<DiskEntry>  GetRebuiltDisks()
        {
            std::vector<DiskEntry>  entries;
            size_t                  count = 0;
            HRESULT                 hr    = controller.GetKeyframes().WaitForPending();



            AssertSucceeded (hr, L"WaitForPending");

            EventCacheRebuild::AssertMatches<Disk2Event> (machine, controller, logs->GetDiskCache(), std::make_unique<DiskEventProbe>(), count);

            logs->GetDiskCache().CopySpan (0, UINT64_MAX, entries);
            Assert::IsTrue (count > 0, L"history has some of the entries");

            return entries;
        }

        TestMachine                      & machine;
        ReverseController                  controller;
        InlineWorkQueue                    queue;
        std::unique_ptr<DebugEventLogs>    logs;
    };


    //  Switches an Apple ///'s environment, zero page and bank registers,
    //  changes the DAC's level, starts the beeper and turns on color, again
    //  and again. Each VIA port's outputs are set before its pins are outputs.
    static constexpr const char *  s_kpszApple3 = R"(
        .org $0800
        SEI
        LDA #$77
        STA $FFDF
        LDA #$18
        STA $FFD0
        LDA #$02
        STA $FFEF
        LDA #$15
        STA $FFE0
        LDA #$FF
        STA $FFD3
        STA $FFD2
        LDA #$0F
        STA $FFE3
        LDA #$3F
        STA $FFE2
loop:   LDX #$01
        LDA #$15
        STA $FFE0
        STX $FFEF
        LDX #$02
        LDA #$2A
        STA $FFE0
        STX $FFEF
        LDA $C040
        LDA $C051
        LDA $C050
        LDX #$00
wait:   DEX
        BNE wait
        JMP loop
    )";


    //  Assembles a program, puts it in the machine's memory, and points the
    //  CPU at $0800.
    static void  LoadProgram (TestMachine & machine, const std::string & source)
    {
        TestCpu         cpu;
        AssemblyResult  result;
        size_t          i      = 0;



        cpu.InitForTest();

        Assembler  assembler (cpu.GetInstructionSet());

        result = assembler.Assemble (source);

        for (const AssemblyError & error : result.errors)
        {
            Logger::WriteMessage (std::format ("line {}: {}\n", error.lineNumber, error.message).c_str());
        }

        Assert::IsTrue (result.success, L"the program assembles");

        for (i = 0; i < result.bytes.size(); i++)
        {
            machine.GetMemoryBus().WriteByte (static_cast<Word> (result.startAddress + i), result.bytes[i]);
        }

        machine.GetCpu()->SetPC (0x0800);
    }


    static std::string  GetText (const Entry & entry)
    {
        std::span<const Byte>  bytes;



        if (entry.data != nullptr)
        {
            bytes = *entry.data;
        }

        return IoEventLog::FormatEvent (entry.event, bytes);
    }


    //  The disk that copies its block 0 to block 5: the read and the write have
    //  the same bytes, block 0's.
    static void  AssertCopiesBlock0 (const std::vector<DiskEntry> & entries)
    {
        constexpr size_t                          kBlock = 512;
        std::shared_ptr<const std::vector<Byte>>  read;
        std::shared_ptr<const std::vector<Byte>>  written;



        for (const DiskEntry & entry : entries)
        {
            const Disk2Event::BlockPayload  & block = entry.event.payload.block;



            if (entry.event.type != Disk2EventType::BlockDrive)
            {
                continue;
            }

            if (block.op == BlockDeviceOp::Read && block.block == 0)
            {
                read = entry.data;
            }

            if (block.op == BlockDeviceOp::Write && block.block == 5)
            {
                written = entry.data;
            }
        }

        Assert::IsTrue (read != nullptr && read->size() == kBlock, L"the read has block 0's bytes");
        Assert::IsTrue (written != nullptr && *written == *read, L"the write has the same bytes");
    }


    //  Whether an entry of the disk log has the drive, event and place.
    static void  AssertHasDisk (const std::vector<DiskEntry> & entries, const std::wstring & drive, const std::wstring & text)
    {
        constexpr size_t  kMaxText = 2000;
        std::wstring      all;
        std::wstring      line;



        for (const DiskEntry & entry : entries)
        {
            line = std::format (L"{}: {} {}", DiskLogText::GetDrive (entry.event), DiskLogText::GetEventLabel (entry.event), DiskLogText::GetLocation (entry.event));

            if (line == drive + L": " + text)
            {
                return;
            }

            if (all.size() < kMaxText)
            {
                all += line + L"\n";
            }
        }

        Assert::Fail (std::format (L"no \"{}: {}\" in:\n{}", drive, text, all).c_str());
    }


    //  Whether an entry has the source and text.
    static void  AssertHas (const std::vector<Entry> & entries, const std::string & source, const std::string & text)
    {
        std::string  all;



        for (const Entry & entry : entries)
        {
            if (DeviceEventText::GetSource (entry.event) == source && GetText (entry) == text)
            {
                return;
            }

            if (all.size() < 2000)
            {
                all += DeviceEventText::GetSource (entry.event) + ": " + GetText (entry) + "\n";
            }
        }

        Assert::Fail (std::format (L"no \"{}: {}\" in:\n{}", TextEncoding::NarrowToWide (source), TextEncoding::NarrowToWide (text), TextEncoding::NarrowToWide (all)).c_str());
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DeviceEventLogsTests
    //
    //  The drive, DOS, memory, interrupt and device logs: each has the
    //  entries its events make, and a rebuild from history makes the same.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (DeviceEventLogsTests)
    {
    public:

        //  The memory log has the Apple ///'s registers, and the sound log
        //  its DAC and beeper.
        TEST_METHOD (AnApple3sLogsMatchARebuild)
        {
            TestMachine         machine ("Apple3");
            std::vector<Entry>  entries;



            machine.PowerCycle();
            LoadProgram (machine, s_kpszApple3);

            Session  session (machine);

            session.Run (40 * kFrameCycles);

            entries = session.GetRebuilt (IoLogKind::Memory);
            AssertHas (entries, "", "Bank 2 to 1");
            AssertHas (entries, "", "Bank 1 to 2");

            entries = session.GetRebuilt (IoLogKind::Sound);
            AssertHas (entries, "", "DAC level $2A");
            AssertHas (entries, "", "Beeper started");

            entries = session.GetRebuilt (IoLogKind::Video);
            AssertHas (entries, "", "COLOR on");
            AssertHas (entries, "", "COLOR off");
        }


        TEST_METHOD (TheRegistersOfAnApple3HaveTheirTitles)
        {
            IoEvent  event;



            event.kind  = IoEventKind::Apple3Register;
            event.reg   = 0x74;
            event.value = 0xF4;
            event.chip  = static_cast<Byte> (ChangedRegister::Environment);
            Assert::AreEqual (std::string ("Environment $74 to $F4"), IoEventLog::FormatEvent (event));

            event.chip  = static_cast<Byte> (ChangedRegister::ZeroPage);
            Assert::AreEqual (std::string ("Zero page $74 to $F4"),   IoEventLog::FormatEvent (event));

            Assert::IsTrue   (IoEventLog::GetLog (event.kind) == IoLogKind::Memory);
        }


        //  A loop on the VBL switch, a change in the blanking and one part way
        //  down the picture, and a loop on the floating bus.
        TEST_METHOD (TheVideoLogHasTheInstructionTheModeAndTheTimingReads)
        {
            constexpr Word      kPollOut = 0x0800;
            constexpr Word      kPollIn  = 0x0805;
            constexpr Word      kGraphic = 0x080A;
            constexpr Word      kText    = 0x0817;
            constexpr Word      kBus     = 0x081C;
            constexpr Byte      kSta     = 0x8D;
            constexpr Byte      kLda     = 0xAD;
            TestMachine         machine ("Apple2e");
            std::vector<Entry>  entries;
            size_t              vbl      = 0;
            size_t              bus      = 0;
            size_t              graphic  = 0;
            size_t              text     = 0;



            machine.PowerCycle();
            LoadProgram (machine, s_kpszSplit);

            Session  session (machine);

            session.Run (40 * kFrameCycles);
            entries = session.GetRebuilt (IoLogKind::Video);

            for (const Entry & entry : entries)
            {
                const IoEvent  & event = entry.event;

                switch (event.kind)
                {
                case IoEventKind::VblRead:
                    Assert::AreEqual ((uint32_t) ((event.value & IoEventLog::kVblBit) != 0 ? kPollOut : kPollIn), event.block, L"the loop that read the change");
                    vbl++;
                    break;

                case IoEventKind::BusRead:
                    Assert::AreEqual ((uint32_t) kBus, event.block);
                    bus++;
                    break;

                case IoEventKind::VideoMode:
                    Assert::IsTrue (event.block == kGraphic || event.block == kText);
                    graphic += event.block == kGraphic ? 1 : 0;
                    text    += event.block == kText    ? 1 : 0;
                    Assert::AreEqual ((int) (event.block == kGraphic ? 1 : 0), (int) event.control, L"STA wrote and LDA read");
                    Assert::AreEqual (event.block == kGraphic ? kSta : kLda, event.code[0], L"the instruction's bytes");
                    Assert::AreEqual (event.block == kText, (event.length & IoEventLog::kText) != 0, L"the mode after it");
                    Assert::AreEqual (event.block == kGraphic, event.scanline >= 192, L"the change after the VBL loop is in the blanking");
                    break;

                default:
                    Assert::Fail (L"another kind in the video log");
                }
            }

            Assert::IsTrue (graphic > 20 && text > 20, L"both changes in each frame");
            Assert::IsTrue (vbl > 20, L"the VBL switch's changes");
            Assert::IsTrue (bus > 20 && bus < 60, L"one entry for a loop and not for each read");
        }


        //  Each interrupt goes through the ROM to the program's handler, which
        //  ends the request and returns to where it was called.
        static void  AssertInterruptsAreWhole (const std::vector<Entry> & entries)
        {
            constexpr uint64_t     kMostInRom = 200;
            std::vector<IoLogRow>  rows;
            InterruptTimeline      timeline;
            size_t                 whole      = 0;



            for (const Entry & entry : entries)
            {
                rows.push_back ({ .position = rows.size() + 1, .cycle = entry.event.cycle, .event = entry.event });
                (void) timeline.Add (rows, rows.size() - 1);
            }

            for (const InterruptRequest & request : timeline.GetRequests())
            {
                const InterruptService  * service = timeline.GetService (request);

                if (service == nullptr || !service->returned.has_value())
                {
                    continue;
                }

                whole++;
                Assert::IsTrue (*service->handler > service->entered + InterruptTimeline::kEntryCycles, L"the ROM has a part");
                Assert::IsTrue (*service->handler < service->entered + kMostInRom,                      L"and a short one");
                Assert::IsTrue (timeline.GetAcknowledged (request).has_value(),                         L"the handler ends the request");
                Assert::IsTrue (*timeline.GetAcknowledged (request) > 0,                                L"at the access, after the handler starts");
                Assert::IsTrue (*InterruptTimeline::GetHandlerTime (*service) > *timeline.GetAcknowledged (request));
                Assert::IsTrue (*service->returned >= *service->finished);
                Assert::IsTrue (*service->returned > *request.ended);
                Assert::IsTrue (service->stackBytes >= 3,                                               L"the CPU pushes three bytes");
                Assert::AreEqual ((int) 0, (int) service->warnings);
            }

            Assert::IsTrue (whole > 1, L"the program's interrupts return");
        }


        TEST_METHOD (TheLogsOfOneProgramMatchARebuild)
        {
            constexpr uint32_t  kLoop    = 0x0800;
            constexpr uint32_t  kLoopEnd = 0x0900;
            constexpr uint32_t  kRom     = 0xC100;
            TestMachine         machine ("Apple2e");
            std::vector<Entry>  entries;



            machine.PowerCycle();
            LoadProgram (machine, s_kpszCalls);

            Session  session (machine);

            session.Run (40 * kFrameCycles);

            entries = session.GetRebuilt (IoLogKind::Dos);
            AssertHas (entries, "DOS 3.3", "OPEN HELLO, drive 1");
            AssertHas (entries, "DOS 3.3", "OPEN failed: $06, file not found");
            AssertHas (entries, "RWTS",    "Read track 17, sector 15, drive 1");
            AssertHas (entries, "RWTS",    "Read failed: $40, drive error");
            AssertHas (entries, "ProDOS",  "OPEN /HELP");
            AssertHas (entries, "ProDOS",  "OPEN failed: $46, file not found");

            entries = session.GetRebuilt (IoLogKind::Memory);
            AssertHas (entries, "", "80STORE on");
            AssertHas (entries, "", "Auxiliary text page on");
            AssertHas (entries, "", "RAMWRT off");

            for (const Entry & entry : entries)
            {
                Assert::AreEqual ((int) entry.event.turnedOn, entry.event.length & entry.event.turnedOn, L"the map after it has what went on");
                Assert::AreEqual (0,                          entry.event.length & entry.event.turnedOff);
                Assert::IsTrue   (entry.event.block >= kLoop && entry.event.block < kLoopEnd, L"the program's instruction");
            }

            entries = session.GetRebuilt (IoLogKind::Interrupt);
            AssertHas (entries, "Mockingboard 6522 1", "Requested an interrupt");
            AssertHas (entries, "Mockingboard 6522 1", "Ended the request");
            Assert::IsTrue (std::ranges::any_of (entries, [] (const Entry & e) { return e.event.kind == IoEventKind::InterruptTaken; }), L"the CPU took one");

            for (const Entry & entry : entries)
            {
                Assert::IsTrue (entry.event.kind != IoEventKind::InterruptTaken || entry.event.turnedOn >= kRom,                                           L"the vector is to the ROM");
                Assert::IsTrue (entry.event.kind != IoEventKind::InterruptTaken || (entry.event.turnedOff >= kLoop && entry.event.turnedOff < kLoopEnd), L"the program's handler");
            }

            AssertInterruptsAreWhole (entries);

            entries = session.GetRebuilt (IoLogKind::Device);
            AssertHas (entries, "Printer",  "Wrote $C1, A");
            AssertHas (entries, "Cassette", "Output high");
            AssertHas (entries, "Cassette", "Output low");

            for (const Entry & entry : entries)
            {
                Assert::IsTrue (entry.event.block >= kLoop && entry.event.block < kLoopEnd, L"the program's instruction");
            }
        }


        //  BASIC.SYSTEM's page opens a file for a program at $0800. The call
        //  has the program's address, and its return the reference number.
        TEST_METHOD (ACallMadeForAProgramHasTheProgramsAddress)
        {
            static constexpr const char *  kpszProgram = R"(
        .org $0800
loop:   JSR $BE00
        JMP loop
open:   .byte $03
        .word path
        .word $1000
        .byte $00
path:   .byte 2,"/A"

        .org $BE00
        JSR $BF00
        .byte $C8
        .word open
        RTS

        .org $BF00
        JMP $BF20

        .org $BF20
        PLA
        CLC
        ADC #4
        STA $BF9C
        PLA
        ADC #0
        STA $BF9D
        LDA #$03
        STA open+5
        LDA $BF9D
        PHA
        LDA $BF9C
        PHA
        CLC
        PHP
        LDA #$00
        RTI
)";
            TestMachine         machine ("Apple2e");
            std::vector<Entry>  entries;
            size_t              returns = 0;



            machine.PowerCycle();
            LoadProgram (machine, kpszProgram);

            Session  session (machine);

            session.Run (6 * kFrameCycles);
            entries = session.GetRebuilt (IoLogKind::Dos);

            Assert::IsTrue (entries.size() > 4);

            for (const Entry & entry : entries)
            {
                Assert::AreEqual ((Word) 0xBE00, entry.event.address);

                if (entry.event.kind == IoEventKind::ProDosCall)
                {
                    Assert::AreEqual ((uint16_t) 0x0800, entry.event.turnedOn);
                    continue;
                }

                Assert::IsTrue   (entry.event.kind == IoEventKind::DosReturn);
                Assert::AreEqual ((Byte) 3, entry.event.reg, L"the reference number");
                Assert::AreEqual (std::string ("OPEN done"), IoEventLog::FormatEvent (entry.event));
                returns++;
            }

            Assert::IsTrue (returns > 1);
        }


        //  A CALL'S BYTES ARE THOSE OF THE TIME: a write's as it was called, a
        //  read's as it returned, each time around the loop with its next
        //  number, and the same again rebuilt from history.
        TEST_METHOD (TheDosLogHasEachCallsBytes)
        {
            TestMachine                       machine ("Apple2e");
            std::vector<Entry>                entries;
            std::map<std::string, std::vector<std::vector<Byte>>>  found;



            machine.PowerCycle();
            LoadProgram (machine, s_kpszTransfers);

            Session  session (machine);

            session.Run (6 * kFrameCycles);

            entries = session.GetRebuilt (IoLogKind::Dos);

            for (const Entry & entry : entries)
            {
                if (entry.event.kind == IoEventKind::DosData && entry.data != nullptr)
                {
                    found[std::format ("{}:{:02X}", (int) entry.event.control, entry.event.command)].push_back (*entry.data);
                }
            }

            for (const auto & [kind, call, size] : { std::tuple (IoEventKind::DosSectorCall, 0x02, 256), std::tuple (IoEventKind::DosSectorCall, 0x01, 256),
                                                     std::tuple (IoEventKind::DosFileCall,   0x03, 16),  std::tuple (IoEventKind::ProDosCall,    0x81, 512),
                                                     std::tuple (IoEventKind::ProDosCall,    0x80, 512), std::tuple (IoEventKind::ProDosCall,    0xCA, 32) })
            {
                std::string                             key  = std::format ("{}:{:02X}", (int) kind, call);
                const std::vector<std::vector<Byte>>  & all  = found[key];
                std::wstring                            what = TextEncoding::NarrowToWide (key);



                Assert::IsTrue (all.size() >= 2, (what + L" has entries").c_str());
                Assert::AreEqual ((size_t) size, all[0].size(), what.c_str());
                Assert::IsTrue (all[0] == std::vector<Byte> (all[0].size(), all[0][0]), (what + L" is all one number").c_str());
                Assert::IsTrue (all[1][0] != all[0][0], (what + L" has the next number the second time").c_str());
            }

            //  The program's first write is of 1, and the sector read after it
            //  is of 2.
            Assert::AreEqual ((Byte) 1, found[std::format ("{}:02", (int) IoEventKind::DosSectorCall)][0][0]);
            Assert::AreEqual ((Byte) 2, found[std::format ("{}:01", (int) IoEventKind::DosSectorCall)][0][0]);
            Assert::AreEqual ((Byte) 3, found[std::format ("{}:03", (int) IoEventKind::DosFileCall)][0][0]);
        }


        TEST_METHOD (ABootFromAScsiDiskIsInTheDiskLog)
        {
            FakeDiskFileIo          io;
            std::vector<DiskEntry>  entries;



            CardBootRig::AddDisk (io, CardBootRig::MakeSelfCopyingDisk());

            {
                TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { CardBootRig::MakeScsiCard (CardBootRig::kDiskPath, true) }, io);

                CardBootRig::PowerOn (machine);

                Session  session (machine);

                GuestRun::RunUntilPc (machine, CardBootRig::kSelfCopyLoop, CardBootRig::kBootCap, L"the disk boots and copies its block");

                entries = session.GetRebuiltDisks();
                AssertHasDisk (entries, L"SCSI ID 6", L"Block read Block 0");
                AssertHasDisk (entries, L"SCSI ID 6", L"Block write Block 5");
                AssertCopiesBlock0 (entries);
                Assert::AreEqual ((Byte) CardBootRig::kScsiSlot, entries.back().event.slot);
            }
        }


        TEST_METHOD (ABootFromAProFileIsInTheDiskLog)
        {
            FakeDiskFileIo          io;
            std::vector<DiskEntry>  entries;



            CardBootRig::AddDisk (io, CardBootRig::MakeSelfCopyingDisk());

            {
                TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { CardBootRig::MakeProFileCard (kpszProFile5Device) }, io);

                CardBootRig::PowerOn (machine);

                Session  session (machine);

                GuestRun::RunUntilPc (machine, CardBootRig::kSelfCopyLoop, CardBootRig::kBootCap, L"the disk boots and copies its block");

                entries = session.GetRebuiltDisks();
                AssertHasDisk (entries, L"ProFile", L"Block read Block 0");
                AssertHasDisk (entries, L"ProFile", L"Block write Block 5");
                AssertCopiesBlock0 (entries);
            }
        }


        TEST_METHOD (ABootFromAUniDiskIsInTheDiskLog)
        {
            BootPayloadRig          rig;
            std::string             path    = rig.AddDisk (BootPayloadRig::MakeMarkerDisk (BootPayloadRig::kBytes800K));
            TestMachine           & machine = rig.BuildWithCard ("Apple2eEnhanced", 5, kpszLironCardDevice, { BootPayloadRig::MakeDrive (kpszUniDisk35Device, path) });
            std::vector<DiskEntry>  entries;



            rig.PowerOn();

            Session  session (machine);

            rig.RunUntilDone (L"the UniDisk boots");

            entries = session.GetRebuiltDisks();
            AssertHasDisk (entries, L"3.5-inch drive 1", L"Motor on ");
            AssertHasDisk (entries, L"3.5-inch drive 1", L"Block read Block 0");
            Assert::IsTrue (std::ranges::all_of (entries, [] (const DiskEntry & e) { return e.event.type != Disk2EventType::Floppy35 || e.event.payload.floppy35.op != Floppy35Op::DataRead || (e.data != nullptr && e.data->size() == Gcr35Track::kDataBytes); }),
                            L"every sector read has its bytes");
        }


        //  The //c's mouse: the program turns movement interrupts on and the
        //  host moves the mouse. The program also changes the ROM bank.
        TEST_METHOD (ATwoCsMouseAndRomBankAreInTheirLogs)
        {
            static constexpr const char *  kpszProgram = R"(
        .org $0800
        SEI
        STA $C079
        STA $C059
loop:   STA $C048
        STA $C028
        STA $C028
        JMP loop
)";
            TestMachine         machine ("Apple2c");
            std::vector<Entry>  entries;
            int                 i       = 0;



            machine.PowerCycle();
            LoadProgram (machine, kpszProgram);

            Session  session (machine);

            for (i = 0; i < 10; i++)
            {
                machine.GetMouse()->MoveBy (+5, +3);
                session.Run (kFrameCycles);
            }

            entries = session.GetRebuilt (IoLogKind::Device);
            AssertHas (entries, "Mouse", "Movement interrupts on");
            AssertHas (entries, "Mouse", "Moved right");
            AssertHas (entries, "Mouse", "Moved down");

            entries = session.GetRebuilt (IoLogKind::Interrupt);
            AssertHas (entries, "Mouse movement", "Requested an interrupt, moved right and down");
            AssertHas (entries, "Mouse movement", "Ended the request");

            entries = session.GetRebuilt (IoLogKind::Memory);
            AssertHas (entries, "", "Alternate ROM bank on");
            AssertHas (entries, "", "Alternate ROM bank off");
        }


        //  A tape whose level changes every few reads: each change the program
        //  reads is an entry, and a replay, with no tape, makes the same.
        TEST_METHOD (TheTapesLevelIsInTheDeviceLog)
        {
            class Tape : public ITapeDeckPort
            {
            public:
                bool  ReadInputLevel (uint64_t) override { reads++; return (reads / 100) % 2 != 0; }
                void  OnOutputToggle (uint64_t) override {}

                int  reads = 0;
            };

            static constexpr const char *  kpszProgram = R"(
        .org $0800
        SEI
loop:   LDA $C060
        JMP loop
)";
            TestMachine         machine ("Apple2e");
            Tape                tape;
            std::vector<Entry>  entries;



            machine.PowerCycle();
            LoadProgram (machine, kpszProgram);
            machine.GetRefs().cassettePort->SetDeck (&tape);

            Session  session (machine);

            session.Run (5 * kFrameCycles);

            entries = session.GetRebuilt (IoLogKind::Device);
            AssertHas (entries, "Cassette", "Input high");
            AssertHas (entries, "Cassette", "Input low");
        }


        TEST_METHOD (AReadOfTheThunderClockHasItsTime)
        {
            class Recorder : public ICommEventSink
            {
            public:
                void  OnCommEvent (const IoEvent & event, std::span<const Byte> bytes) override
                {
                    source = DeviceEventText::GetSource (event);
                    text   = IoEventLog::FormatEvent (event, bytes);
                    slot   = event.slot;
                }

                std::string  source;
                std::string  text;
                Byte         slot = 0;
            };

            HostTime          time;
            Recorder          recorder;
            ThunderClockCard  card (4, [&time] { return time; });



            time.year   = 2026;
            time.month  = 12;
            time.day    = 26;
            time.hour   = 9;
            time.minute = 5;
            time.second = 7;

            card.SetCommEventSink (&recorder);
            card.Write (card.GetStart(), 0);

            Assert::AreEqual (std::string ("ThunderClock"),             recorder.source);
            Assert::AreEqual (std::string ("Read 2026-12-26 09:05:07"), recorder.text);
            Assert::AreEqual ((Byte) 4,                                 recorder.slot);
        }


        //  An error with no known meaning has its number alone.
        TEST_METHOD (AnEntrysTextHasTheErrorAndWhatItMeans)
        {
            IoEvent  event;



            event.kind    = IoEventKind::ProDosError;
            event.command = 0xCA;
            event.value   = 0x4C;
            Assert::AreEqual (std::string ("READ failed: $4C, end of file"), IoEventLog::FormatEvent (event));

            event.command = 0x99;
            event.value   = 0xEE;
            Assert::AreEqual (std::string ("Call $99 failed: $EE"), IoEventLog::FormatEvent (event));

            Assert::AreEqual (std::string ("S1_DIPR2"), DeviceEventText::GetNetworkRegister (W5100Registers::kSocketBase + W5100Registers::kSocketStride + W5100Registers::kSnDipr + 2));
            Assert::AreEqual (std::string ("MR"),       DeviceEventText::GetNetworkRegister (W5100Registers::kMr));

            event           = {};
            event.kind      = IoEventKind::MemorySwitch;
            event.turnedOn  = IoEventLog::kMapLcRead;
            event.turnedOff = IoEventLog::kMapIntCxRom | IoEventLog::kMapLcBank2;
            Assert::AreEqual (std::string ("INTCXROM off, language card RAM reads on, language card bank 2 off"), IoEventLog::FormatEvent (event));
        }
    };
}
