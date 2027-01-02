#include "Pch.h"

#include "Apple3SyncPair.h"
#include "Assembler.h"
#include "Shell/MachineConnectors.h"
#include "../HResultAssert.h"
#include "../TestHelpers.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3DeferredSyncTests
//
//  A slice joins the syncs of the Apple ///'s devices until one is due. A
//  machine run that way has the same state after every slice as one whose
//  devices are synced after each instruction.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple3DeferredSyncTests)
{
public:

    static constexpr Word      kTimer1Latch = 0x0010;
    static constexpr Word      kTimer2Latch = 0x0012;
    static constexpr Word      kEnableE     = 0x0014;
    static constexpr Word      kEnableD     = 0x0015;
    static constexpr Word      kEnvironment = 0x0016;
    static constexpr Word      kInterrupts  = 0x0020;
    static constexpr Byte      kEnvBase     = Apple3Mmu::kEnvPrimaryStack | Apple3Mmu::kEnvIoEnable;
    static constexpr int       kSlices      = 40;

    //  Timer 1 of the E VIA runs continuously and timer 2 of the D VIA is
    //  started again by each of its interrupts. Vertical blank is on the E
    //  VIA's CB1 and the keyboard on its CA2. Each interrupt adds its flags
    //  and both timers to a table, so a late or early one changes the RAM. The
    //  main loop has runs with no device access, then turns the floppy motor
    //  on and off, reads the disk register and sends a byte to the 6551.
    static constexpr const char *  s_kpszProgram = R"(
        .org $0800
        SEI
        LDA $16
        STA $FFDF
        LDA #$FF
        STA $FFD3
        LDA #<irq
        STA $FFFE
        LDA #>irq
        STA $FFFF
        LDA #$40
        STA $FFEB
        LDA #$10
        STA $FFEC
        LDA #$1E
        STA $C0F3
        LDA #$0B
        STA $C0F2
        LDA $10
        STA $FFE4
        LDA $11
        STA $FFE5
        LDA $12
        STA $FFD8
        LDA $13
        STA $FFD9
        LDA $14
        STA $FFEE
        LDA $15
        STA $FFDE
        CLI
loop:   LDX #$30
wait:   INC $30
        DEX
        BNE wait
        LDA $C0E9
        LDA $C0EC
        STA $31
        LDX #$05
some:   DEX
        BNE some
        LDA $C0E8
        LDA $30
        STA $C0F0
        LDA $FFE8
        STA $32
        LDA $FFE0
        STA $35
        LDX #$00
long:   INC $33
        DEX
        BNE long
        LDA $C0F1
        STA $34
        JMP loop

irq:    PHA
        TXA
        PHA
        INC $20
        LDX $21
        LDA $FFED
        STA $0600,X
        STA $FFED
        INX
        LDA $FFE4
        STA $0600,X
        INX
        LDA $FFDD
        STA $0600,X
        AND #$20
        BEQ done
        LDA $13
        STA $FFD9
done:   INX
        LDA $FFD8
        STA $0600,X
        INX
        LDA $C000
        LDA $C010
        STX $21
        PLA
        TAX
        PLA
        RTI
    )";


    struct Setup
    {
        const wchar_t  * name        = L"";
        Word             timer1      = 0;
        Word             timer2      = 0;
        Byte             enableE     = 0;
        Byte             enableD     = 0;
        Byte             environment = 0;
        bool             hasLoopback = false;
        bool             hasClock    = false;
    };


    //  The comparison ignores a latch nibble of $C or more, so each
    //  millisecond matches. The read ends the interrupt before it.
    static void MatchAnyTime (TestMachine & machine)
    {
        Mm58167  & clock = machine.GetApple3()->GetClock();



        for (int i = 0; i < Mm58167::kCounterCount; i++)
        {
            clock.Write ((Byte) (Mm58167::kFirstLatch + i), 0xFF);
        }

        (void) clock.Read (Mm58167::kInterruptStatus);
    }


    static void LoadProgram (TestMachine & machine, const Setup & setup)
    {
        TestCpu         cpu;
        AssemblyResult  result;
        EmuCpu        & guest = *machine.GetCpu();
        HRESULT         hr    = S_OK;



        cpu.InitForTest();

        Assembler  assembler (cpu.GetInstructionSet());

        result = assembler.Assemble (s_kpszProgram);
        Assert::IsTrue (result.success, L"the program assembles");

        for (size_t i = 0; i < result.bytes.size(); i++)
        {
            guest.WriteByte ((Word) (result.startAddress + i), result.bytes[i]);
        }

        guest.WriteByte (kTimer1Latch,     (Byte) setup.timer1);
        guest.WriteByte (kTimer1Latch + 1, (Byte) (setup.timer1 >> 8));
        guest.WriteByte (kTimer2Latch,     (Byte) setup.timer2);
        guest.WriteByte (kTimer2Latch + 1, (Byte) (setup.timer2 >> 8));
        guest.WriteByte (kEnableE,         setup.enableE);
        guest.WriteByte (kEnableD,         setup.enableD);
        guest.WriteByte (kEnvironment,     setup.environment);
        guest.WriteByte (kInterrupts,      0);
        guest.SetPC     (result.startAddress);

        if (setup.hasClock)
        {
            machine.GetApple3()->GetClock().Write (Mm58167::kInterruptControl, Mm58167::kIrqCompare);
            MatchAnyTime (machine);
        }

        if (setup.hasLoopback)
        {
            hr = machine.GetConnectors().ConnectSerialPort (1, kpszSerialLoopback);
            AssertSucceeded (hr, L"the loopback plug is connected");
        }
    }


    //  Slices of lengths with no common factor with the machine's periods,
    //  and a key pressed between some of them.
    static void Check (const Setup & setup)
    {
        TestMachine     deferred ("Apple3");
        TestMachine     stepped  ("Apple3");
        Apple3SyncPair  pair     { deferred, stepped };



        pair.PinClocks();
        pair.ForEach ([&] (TestMachine & machine) { LoadProgram (machine, setup); });

        pair.CheckStates (std::format (L"{}, before the first slice", setup.name));

        for (int slice = 0; slice < kSlices; slice++)
        {
            pair.RunSlice ((uint64_t) (1 + slice * 397 % 7919));

            if (slice % 7 == 3)
            {
                pair.ForEach ([&] (TestMachine & machine) { machine.GetApple3()->GetKeyboard().PressKey ((Byte) ('A' + slice % 26)); });
            }

            if (setup.hasClock)
            {
                pair.ForEach ([] (TestMachine & machine) { MatchAnyTime (machine); });
            }

            pair.CheckStates (std::format (L"{}, slice {}", setup.name, slice));
        }

        Assert::IsTrue (setup.enableE == 0 || deferred.GetCpu()->ReadByte (kInterrupts) != 0, std::format (L"{}: the program was interrupted", setup.name).c_str());
    }


    TEST_METHOD (TimerInterrupts_ComeAtTheSameInstruction)
    {
        Check ({ .name = L"timers", .timer1 = 0x0123, .timer2 = 0x0207, .enableE = 0xC0, .enableD = 0xA0, .environment = kEnvBase });
    }


    TEST_METHOD (WithTheScreenOn_EveryInterruptComesAtTheSameInstruction)
    {
        Check ({ .name = L"all, screen on", .timer1 = 0x04F1, .timer2 = 0x0353, .enableE = 0xD1, .enableD = 0xA0, .environment = kEnvBase | Apple3Mmu::kEnvScreen });
    }


    TEST_METHOD (At1Mhz_WithTheLoopbackPlug_TheStatesMatch)
    {
        Check ({ .name        = L"all, 1 MHz, serial",
                 .timer1      = 0x0A2B,
                 .timer2      = 0x0119,
                 .enableE     = 0xD1,
                 .enableD     = 0xA0,
                 .environment = kEnvBase | Apple3Mmu::kEnvScreen | Apple3Mmu::kEnvSlowClock,
                 .hasLoopback = true });
    }


    //  The clock chip's interrupt is on the E VIA's CA1.
    TEST_METHOD (ClockInterrupts_ComeAtTheSameInstruction)
    {
        Check ({ .name = L"clock", .timer1 = 0x0003, .timer2 = 0x0100, .enableE = 0x82, .environment = kEnvBase | Apple3Mmu::kEnvScreen, .hasClock = true });
    }


    //  Nothing is due but vertical blank and the floppy motor's stop, so the
    //  syncs are the furthest apart.
    TEST_METHOD (WithNoInterruptEnabled_TheStatesMatch)
    {
        Check ({ .name = L"none", .timer1 = 0x0003, .timer2 = 0x0100, .environment = kEnvBase | Apple3Mmu::kEnvScreen });
    }
};
