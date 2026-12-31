#include "Pch.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "TestMachine.h"
#include "TextScreenScraper.h"
#include "FixtureProvider.h"
#include "Devices/Acia6551.h"
#include "Devices/AciaEndpoints.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Seams/InProcessByteStream.h"
#include "Seams/IProcessProbe.h"
#include "CassoLink/RunningCassoRegistry.h"
#include "../EhmTestHelper.h"
#include "../UiTests/InMemoryFileSystem.h"
#include "../NetworkTests/FakeHostNetwork.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cBootTests
//
//  These exercise the Apple //c wiring against the real ROM 4.
//
//  The //c now cold-boots its firmware end-to-end (ColdBootsToCheckDiskDrive):
//  with no disk it clears the screen, shows the "Apple //c" banner, and reaches
//  the correct "Check Disk Drive." no-disk state. The bring-up chain that got
//  here, in boot order:
//
//    1. Rockwell bit ops (RMB/SMB/BBR/BBS): Cpu65C02 models the Rockwell R65C02
//       (ROM 4 runs BBS0 at $D010).
//    2. //c $C100-$CFFF routing: the //c has no card slots, so the whole window
//       (incl. the $C800 expansion space) always reads internal firmware --
//       CxxxRomRouter::SetNoExternalSlots(true).
//    3. $C028 ROM-bank toggle: the Apple2eKeyboard front device owns $C000-$C063
//       and forwards sub-ranges to its siblings; it now forwards $C028 to the
//       soft-switch bank (which drives the ROM-bank flip-flop). Paired with the
//       CPU store no longer pre-reading its target (a dummy read + the write
//       would double-toggle the flip-flop back).
//    4. Slot-6 IWM: the //c's built-in drive is an Integrated Woz Machine, so
//       Disk2Controller gains an IWM mode/status register (SetIwmMode) that the
//       reset firmware writes then reads back to confirm the drive is present.
//
//  Booting actual software still needs a bootable disk image (the //c has no
//  cassette / BASIC-on-cold-boot; "Check Disk Drive." is its terminal no-disk
//  state). The ROM fixture is copyrighted + uncommitted; tests skip when it is
//  absent so CI never needs a machine ROM.
//
////////////////////////////////////////////////////////////////////////////////



TEST_CLASS (Apple2cBootTests)
{
public:

    static constexpr size_t  kRomSize      = 0x8000;   // 32K, two 16K banks
    static constexpr Word    kMonitorReset = 0xFA62;   // ROM 4 RESET vector target
    static constexpr Byte    kCommandOn    = Acia6551::kCommandDtr | Acia6551::kCommandRxIrqDisable | Acia6551::kCommandTicTxIrqOff;   // $0B

    // The //c cold-boots its firmware end-to-end. With no disk inserted it
    // clears the screen, prints the "Apple //c" banner, probes the built-in IWM
    // drive, and -- finding no bootable disk -- displays "Check Disk Drive.",
    // the correct no-disk terminal state on real hardware. This exercises the
    // whole bring-up chain: the Rockwell 65C02, the $C028 ROM-bank switch, the
    // no-slots $Cxxx routing, and the slot-6 IWM mode/status register.
    TEST_METHOD (ColdBootsToCheckDiskDrive)
    {
        std::string screen;



        TestMachine machine ("Apple2c");
        machine.PowerCycle();
        machine.GetRunner().RunCycles (15'000'000);

        for (const auto & row : TextScreenScraper::Scrape (machine))
        {
            screen += row;
            screen += '\n';
        }

        Assert::IsTrue (screen.find ("Apple //c") != std::string::npos,
            L"boot screen must show the Apple //c banner");
        Assert::IsTrue (screen.find ("Check Disk Drive") != std::string::npos,
            L"no-disk boot must reach the Check Disk Drive prompt");
    }

    // Regression for the $C028 ROM-bank flip-flop end-to-end through the CPU
    // and the full bus dispatch. Guards two fixes that must hold together:
    //   (a) Apple2eKeyboard (the $C000-$C063 front device) forwards $C028 to
    //       the soft-switch bank that drives the flip-flop, and
    //   (b) a CPU store no longer pre-reads its target -- a dummy read plus the
    //       store's write would toggle the flop twice (net no switch).
    // If either regresses, the bank stays on 0 and this fails.
    TEST_METHOD (StaC028TogglesRomBankExactlyOnce)
    {
        TestMachine machine ("Apple2c");
        machine.PowerCycle();

        Assert::AreEqual (0, machine.GetApple2cRomBank()->GetCurrentBank(), L"reset selects bank 0");

        auto execAt = [&] (Word at, std::initializer_list<Byte> bytes)
        {
            Word a = at;
            for (Byte b : bytes) machine.GetCpu()->WriteByte (a++, b);
            machine.GetCpu()->SetPC (at);
            machine.GetCpu()->StepOne();
        };

        execAt (0x0300, { 0x8D, 0x28, 0xC0 });   // STA $C028
        Assert::AreEqual (1, machine.GetApple2cRomBank()->GetCurrentBank(), L"STA $C028 toggles once");

        execAt (0x0300, { 0x8D, 0x28, 0xC0 });   // STA $C028 again
        Assert::AreEqual (0, machine.GetApple2cRomBank()->GetCurrentBank(), L"second STA toggles back");

        execAt (0x0300, { 0xAD, 0x28, 0xC0 });   // LDA $C028 (any access flips it)
        Assert::AreEqual (1, machine.GetApple2cRomBank()->GetCurrentBank(), L"LDA $C028 toggles once");
    }

    // The //c boots from its built-in slot-6 drive through
    // the IWM. This is the real disk-read path (Q6L/Q7L RDDATA on the same
    // Disk2Controller the //e uses -- IWM mode only added the MODE/STATUS
    // registers, not a fork), so a mounted bootable disk must feed nibbles to
    // the boot ROM. We stamp a 100%-in-house 18-byte boot sector into track 0
    // sector 0 that writes the marker "IWM" to $0300 and self-loops; on a real
    // cold boot the //c reads T0S0 into $0800, JMPs $0801, and runs it. If the
    // IWM read path is broken the //c instead reaches "Check Disk Drive." and
    // the marker never lands.
    TEST_METHOD (BootsFromInternalDriveViaIwm)
    {
        DiskImage * img = nullptr;



        // 18-byte boot sector assembled by hand (only base-6502 opcodes so it
        // runs on the //e/][/][+ too). Loaded by the boot ROM at $0801:
        //   $0801  A9 49     LDA #$49  ; 'I'
        //   $0803  8D 00 03  STA $0300
        //   $0806  A9 57     LDA #$57  ; 'W'
        //   $0808  8D 01 03  STA $0301
        //   $080B  A9 4D     LDA #$4D  ; 'M'
        //   $080D  8D 02 03  STA $0302
        //   $0810  4C 10 08  JMP $0810 ; halt (self-loop)
        static const Byte kBootSector[] = {
            0xA9, 0x49, 0x8D, 0x00, 0x03,
            0xA9, 0x57, 0x8D, 0x01, 0x03,
            0xA9, 0x4D, 0x8D, 0x02, 0x03,
            0x4C, 0x10, 0x08
        };

        // Raw DOS-order .dsk; boot ROM reads T0S0 (256 bytes) into $0800 and
        // JMPs $0801, so the code sits at file offset 1 (byte $0800 is unused).
        std::vector<Byte>  raw (NibbleFormat::kImageByteSize, 0);
        for (size_t i = 0; i < sizeof (kBootSector); i++)
        {
            raw[1 + i] = kBootSector[i];
        }

        TestMachine machine ("Apple2c");

        // PowerCycle first (it re-seeds DRAM + rebinds the drive to its empty
        // internal disk), THEN mount -- matching the production ordering.
        machine.PowerCycle();

        HRESULT hrMount = machine.GetDiskStore().MountFromBytes (6, 0, "iwm-boot.dsk",
                                                          DiskFormat::Dsk, raw);
        AssertSucceeded (hrMount, L"MountFromBytes must succeed");

        img = machine.GetDiskStore().GetImage (6, 0);
        Assert::IsNotNull (img, L"mounted image must be retrievable");

        // Cold-boot: memory test (~14M cycles) then the IWM boot read. 20M is
        // ample -- ColdBootsToCheckDiskDrive reaches the post-read state in 15M.
        machine.GetRunner().RunCycles (20'000'000);

        Assert::AreEqual<Byte> (0x49, machine.GetCpu()->ReadByte (0x0300),
            L"boot sector must run and write 'I' to $0300 (IWM read failed?)");
        Assert::AreEqual<Byte> (0x57, machine.GetCpu()->ReadByte (0x0301),
            L"boot sector must write 'W' to $0301");
        Assert::AreEqual<Byte> (0x4D, machine.GetCpu()->ReadByte (0x0302),
            L"boot sector must write 'M' to $0302");
        Assert::AreEqual<Word> (0x0810, machine.GetCpu()->GetPC(),
            L"CPU must be spinning in the booted sector's halt loop, not the "
            L"ROM's Check-Disk-Drive self-loop");
    }

    // The //c's external (second) drive is drive 2 of the
    // same slot-6 IWM. A disk mounted there must be reachable by selecting
    // drive 2 ($C0EB) and reading the data register ($C0EC). Driven the same
    // way DiskReadbackTests exercises drive 1: detach the CPU cycle source,
    // select-drive-then-motor-on into read mode, drain the spin-up window, then
    // Tick the nibble engine and sample $C0EC -- a valid disk nibble (MSB set)
    // proves the external drive engine streams data. If drive 2 were unwired we
    // would only ever read the empty-drive floating bus.
    TEST_METHOD (ExternalDriveIsReadableViaDriveSelect)
    {
        DiskImage  * img            = nullptr;
        bool         sawValidNibble = false;



        // Any non-blank disk works -- the nibblizer frames every track with
        // sync + address marks, so even a mostly-zero image streams valid bytes.
        std::vector<Byte>  raw (NibbleFormat::kImageByteSize, 0);
        raw[1] = 0xEA;

        TestMachine machine ("Apple2c");
        machine.PowerCycle();

        HRESULT hrMount = machine.GetDiskStore().MountFromBytes (6, 1, "ext.dsk",
                                                          DiskFormat::Dsk, raw);
        AssertSucceeded (hrMount, L"external MountFromBytes must succeed");
        img = machine.GetDiskStore().GetImage (6, 1);
        Assert::IsNotNull (img, L"external image must be retrievable");

        // Pump the engine via Tick(N) rather than CPU cycles (the read path's
        // catch-up needs a live, advancing CPU counter we are not providing).
        machine.GetRefs().diskController->SetCpuCycleSource (nullptr);

        machine.GetMemoryBus().ReadByte (0xC0EB);   // select drive 2 (external)
        machine.GetMemoryBus().ReadByte (0xC0E9);   // motor on -> drive 2's engine spins
        machine.GetMemoryBus().ReadByte (0xC0ED);   // Q6 high first
        machine.GetMemoryBus().ReadByte (0xC0EC);   // Q6 low
        machine.GetMemoryBus().ReadByte (0xC0EE);   // Q7 low -> read mode
        machine.GetRefs().diskController->Tick (Disk2CardSequencer::kMotorSpinupCycles);

        for (int i = 0; i < 4000 && !sawValidNibble; i++)
        {
            if (machine.GetMemoryBus().ReadByte (0xC0EC) & 0x80)
            {
                sawValidNibble = true;
            }

            machine.GetRefs().diskController->Tick (8);   // advance ~one disk bit-time
        }

        Assert::IsTrue (sawValidNibble,
            L"drive 2 must stream a valid disk nibble (MSB set) once selected");
    }

    // Verifies the parts of the //c that ARE working end-to-end: the 65C02 +
    // 32K two-bank firmware wire up, and a cold reset lands on the monitor
    // entry with the ROM correctly mapped through the language card.
    TEST_METHOD (BuildsAndResetsToMonitorEntry)
    {
        TestMachine   machine ("Apple2c");



        Assert::IsTrue ((machine.GetCpu() != nullptr && machine.GetMmu() != nullptr),
            L"//c wiring (65C02 + MMU) must be complete");

        // Reset vector (read through the bus -> language card ROM, bank 0)
        // must point at the ROM 4 monitor entry.
        Word resetVec = static_cast<Word> (machine.GetCpu()->ReadByte (0xFFFC)) |
                        (static_cast<Word> (machine.GetCpu()->ReadByte (0xFFFD)) << 8);
        Assert::AreEqual<Word> (kMonitorReset, resetVec,
            L"RESET vector must select the bank-0 monitor entry $FA62");

        // $FA62 must decode as CLD ($D8): the classic monitor reset preamble,
        // i.e. the LC is serving bank-0 ROM at $D000-$FFFF.
        Assert::AreEqual<Byte> (0xD8, machine.GetCpu()->ReadByte (0xFA62),
            L"$FA62 must read CLD from the mapped monitor ROM");

        // The CPU powers on at the reset entry.
        machine.PowerCycle();
        Assert::AreEqual<Word> (kMonitorReset, machine.GetCpu()->GetPC(),
            L"Cold reset must enter the monitor at $FA62");
    }


    // The slotless //c serves every built-in peripheral
    // at its fixed phantom-slot firmware page through the live bus (no-slots
    // $Cxxx routing). Signatures verified against the ROM 4 image: the
    // Pascal firmware ID bytes ($Cn05=$38/$Cn07=$18) at serial 1/2, 80-col,
    // and mouse (slot 7 on ROM 4); the classic Disk II boot prologue
    // (LDX #$20 / LDY #$00) at $C600; live 6551 status registers at the
    // slot-1/2 I/O pages; and the $C800 expansion space always reading
    // internal firmware.
    TEST_METHOD (PhantomSlotsServeBuiltInPeripherals)
    {
        FixtureProvider       fp;
        std::vector<uint8_t>  rom;
        TestMachine          machine ("Apple2c");
        // Pascal firmware ID at each phantom firmware page.
        const Word            pages[] = { 0xC100, 0xC200, 0xC300, 0xC700 };



        AssertSucceeded (fp.OpenFixture ("Apple2c.rom", rom));

        machine.PowerCycle();

        for (Word base : pages)
        {
            Assert::AreEqual<Byte> (0x38, machine.GetMemoryBus().ReadByte ((Word) (base + 0x05)),
                L"$Cn05 Pascal ID present");
            Assert::AreEqual<Byte> (0x18, machine.GetMemoryBus().ReadByte ((Word) (base + 0x07)),
                L"$Cn07 Pascal ID present");
        }

        // Disk boot firmware at slot 6: LDX #$20 / LDY #$00 prologue.
        Assert::AreEqual<Byte> (0xA2, machine.GetMemoryBus().ReadByte (0xC600), L"$C600 LDX");
        Assert::AreEqual<Byte> (0x20, machine.GetMemoryBus().ReadByte (0xC601), L"$C601 #$20");
        Assert::AreEqual<Byte> (0xA0, machine.GetMemoryBus().ReadByte (0xC602), L"$C602 LDY");

        // Live 6551 ACIAs behind the slot-1/2 I/O pages (TxEmpty after reset).
        Assert::IsTrue ((machine.GetMemoryBus().ReadByte (0xC099) & 0x10) != 0, L"port 1 ACIA status");
        Assert::IsTrue ((machine.GetMemoryBus().ReadByte (0xC0A9) & 0x10) != 0, L"port 2 ACIA status");

        // No user-insertable slots: the $C800 expansion space always reads
        // the internal firmware image (bank 0), never a card ROM.
        Assert::AreEqual<Byte> ((Byte) rom[0x0800], machine.GetMemoryBus().ReadByte (0xC800),
            L"$C800 serves internal firmware");
        Assert::AreEqual<Byte> ((Byte) rom[0x0FFF], machine.GetMemoryBus().ReadByte (0xCFFF),
            L"$CFFF serves internal firmware");
    }


    // A probe of the empty slot 4 reads the floating bus: the byte the video
    // scanner is fetching, here a space on the text screen. Reading the 0 it
    // had just written instead hung ProDOS 2.4.2 on ADTPro's client disk.
    TEST_METHOD (AnEmptySlotReadsTheVideoScannersByte)
    {
        TestMachine  machine ("Apple2c");
        Byte         value = 0;



        machine.PowerCycle();

        for (Word address = 0x0400; address < 0x0800; address++)
        {
            machine.GetMemoryBus().WriteByte (address, 0xA0);
        }

        machine.GetMemoryBus().WriteByte (0xC0C0, 0x00);
        machine.GetMemoryBus().WriteByte (0xC0C3, 0x00);
        value = machine.GetMemoryBus().ReadByte (0xC0C1);

        Assert::AreEqual<Byte> (0xA0, value);
    }


    // The //c ships two built-in 6551 ACIA serial ports at the
    // phantom-slot addresses -- port 1 ($C098), port 2 ($C0A8). Each has a
    // loopback plug attached, so a byte written to the data register comes
    // back into the receiver: one character time to shift out, one to shift
    // back in. Proves both ACIAs are mapped at the right addresses, are ticked
    // with the machine, and transmit and receive end to end.
    TEST_METHOD (SerialPortsLoopBackViaBuiltInAcia)
    {
        constexpr Byte  kCmdPolled  = 0x0B;      // DTR, receiver IRQ off, RTS on
        constexpr Byte  kCtrl19200  = 0x1F;      // 19,200 baud, 8N1
        constexpr int   kCharTimes  = 3;         // out, back in, and margin
        TestMachine     machine ("Apple2c", TestMachine::PlugInSerialLoopbacks);
        const Word      dataAddrs[] = { 0xC098, 0xC0A8 };   // port 1 / port 2 data



        machine.PowerCycle();
        Assert::AreEqual<size_t> (2, machine.GetRefs().serialChips.size(), L"both ports are ticked");

        for (Word data : dataAddrs)
        {
            Word      status   = static_cast<Word> (data + Acia6551::kRegStatus);
            Word      command  = static_cast<Word> (data + Acia6551::kRegCommand);
            Word      control  = static_cast<Word> (data + Acia6551::kRegControl);
            uint32_t  charTime = 0;

            Assert::IsTrue ((machine.GetMemoryBus().ReadByte (status) & Acia6551::kStatusRxFull) == 0,
                L"receiver must start empty");

            machine.GetMemoryBus().WriteByte (control, kCtrl19200);
            machine.GetMemoryBus().WriteByte (command, kCmdPolled);
            charTime = static_cast<uint32_t> (ceil (machine.GetRefs().serialChips.front()->GetTransmitCharacterCycles()));

            for (ISerialChannel * acia : machine.GetRefs().serialChips)
            {
                acia->Tick (1);     // CTS follows RTS through the plug
            }

            machine.GetMemoryBus().WriteByte (data, 0x5A);            // transmit -> loopback

            for (ISerialChannel * acia : machine.GetRefs().serialChips)
            {
                acia->Tick (charTime);
                acia->Tick (charTime * (kCharTimes - 1));
            }

            Assert::IsTrue ((machine.GetMemoryBus().ReadByte (status) & Acia6551::kStatusRxFull) != 0,
                L"loopback must latch RxFull after transmit");
            Assert::AreEqual<Byte> (0x5A, machine.GetMemoryBus().ReadByte (data),
                L"received byte must equal the transmitted byte");
            Assert::IsTrue ((machine.GetMemoryBus().ReadByte (status) & Acia6551::kStatusRxFull) == 0,
                L"reading the data register must clear RxFull");
        }
    }


    // A stream attached to port 2 replaces its loopback with a line that runs
    // on the machine's clock: what the guest writes arrives at the other end of
    // the stream once the CPU has run a character time, and what that end
    // sends arrives at the guest's receiver the same way.
    TEST_METHOD (SerialPortBridgedToAStreamExchangesBytesAtLineSpeed)
    {
        TestMachine                           machine ("Apple2c");
        std::shared_ptr<InProcessByteStream>  machineEnd;
        std::shared_ptr<InProcessByteStream>  pcEnd;
        AciaBridgeEndpoint                  * bridge  = nullptr;
        const Word                            data    = 0xC0A8;
        const Word                            status  = static_cast<Word> (data + Acia6551::kRegStatus);
        const Word                            command = static_cast<Word> (data + Acia6551::kRegCommand);
        const Byte                            fromPc  = 0xA5;
        Byte                                  got[4]  = {};
        size_t                                count   = 0;



        machine.PowerCycle();
        machine.GetRunner().RunCycles (20000);

        InProcessByteStream::CreateVirtualPair (machineEnd, pcEnd);
        Assert::AreEqual (S_OK, machine.GetConnectors().AttachSerialStream (2, machineEnd, &bridge));
        Assert::IsNotNull (bridge);

        //  DTR on and the transmitter on, as a program using the port sets them.
        machine.GetMemoryBus().WriteByte (command, kCommandOn);
        machine.GetMemoryBus().WriteByte (data, 0x5A);
        Assert::AreEqual<size_t> (0, pcEnd->GetReadableCount(), L"nothing is sent before a character time");

        machine.GetRunner().RunCycles (20000);
        Assert::AreEqual (S_OK, pcEnd->Read (got, std::size (got), 0, count));
        Assert::AreEqual<size_t> (1, count);
        Assert::AreEqual<Byte> (0x5A, got[0]);

        Assert::AreEqual (S_OK, pcEnd->Write (&fromPc, 1));
        machine.GetRunner().RunCycles (20000);

        Assert::IsTrue ((machine.GetMemoryBus().ReadByte (status) & Acia6551::kStatusRxFull) != 0, L"the byte arrived at the receiver");
        Assert::AreEqual<Byte> (fromPc, machine.GetMemoryBus().ReadByte (data));
    }


    // A port's device changes while the machine runs, as a cable is unplugged
    // and another plugged in: the old stream is closed, with an empty device
    // the port has nothing on it, and a new stream takes its place, all
    // without a reset.
    TEST_METHOD (SerialPortDeviceChangesWhileTheMachineRuns)
    {
        TestMachine                           machine ("Apple2c");
        std::shared_ptr<InProcessByteStream>  firstMachineEnd;
        std::shared_ptr<InProcessByteStream>  firstPcEnd;
        std::shared_ptr<InProcessByteStream>  secondMachineEnd;
        std::shared_ptr<InProcessByteStream>  secondPcEnd;
        HRESULT                               hr      = S_OK;
        const Word                            data    = 0xC0A8;
        const Word                            status  = static_cast<Word> (data + Acia6551::kRegStatus);
        const Word                            command = static_cast<Word> (data + Acia6551::kRegCommand);
        Byte                                  got[4]  = {};
        size_t                                count   = 0;



        machine.PowerCycle();
        machine.GetRunner().RunCycles (20000);

        InProcessByteStream::CreateVirtualPair (firstMachineEnd, firstPcEnd);
        Assert::AreEqual (S_OK, machine.GetConnectors().AttachSerialStream (2, firstMachineEnd));

        Assert::AreEqual (S_OK, machine.GetConnectors().ConnectSerialPort (2, ""));
        Assert::IsTrue (firstPcEnd->IsClosed(), L"the old device's stream is closed");

        //  DTR on and the transmitter on, as a program using the port sets them.
        machine.GetMemoryBus().WriteByte (command, kCommandOn);
        machine.GetMemoryBus().WriteByte (data, 0x3C);
        machine.GetRunner().RunCycles (20000);
        Assert::IsTrue ((machine.GetMemoryBus().ReadByte (status) & Acia6551::kStatusRxFull) == 0, L"an empty device is nothing, so the byte does not come back");

        InProcessByteStream::CreateVirtualPair (secondMachineEnd, secondPcEnd);
        Assert::AreEqual (S_OK, machine.GetConnectors().AttachSerialStream (2, secondMachineEnd));

        machine.GetMemoryBus().WriteByte (data, 0x7E);
        machine.GetRunner().RunCycles (20000);
        Assert::AreEqual (S_OK, secondPcEnd->Read (got, std::size (got), 0, count));
        Assert::AreEqual<size_t> (1, count);
        Assert::AreEqual<Byte> (0x7E, got[0]);

        hr = machine.GetConnectors().ConnectSerialPort (2, "tcp:6502:0");
        Assert::IsTrue (FAILED (hr), L"a device that doesn't parse fails");
        Assert::IsTrue (secondPcEnd->IsClosed(), L"and the old device's stream is closed");
        machine.GetMemoryBus().WriteByte (data, 0x11);
        machine.GetRunner().RunCycles (20000);
        Assert::IsTrue ((machine.GetMemoryBus().ReadByte (status) & Acia6551::kStatusRxFull) == 0, L"after a device fails, the port is empty");
    }

    //  A port on TCP is written where Casso Explorer finds it, and deleted
    //  when the port is connected elsewhere and when the machine's ports are
    //  detached.
    TEST_METHOD (APortOnTcp_IsRecordedForCassoExplorer_UntilItIsNot)
    {
        struct Probe : IProcessProbe
        {
            bool  TryGetStartTime (DWORD, uint64_t & outStarted) override { outStarted = 77; return true; }
        };

        FakeHostNetwork            network;
        TestMachine                machine  ("Apple2c", TestMachine::Slots::AsShipped, [&network] (MachineConfig &, MachineBuildServices & services)
        {
            services.hostNetwork = &network;
        });
        InMemoryFileSystem         fs;
        Probe                      probe;
        RunningCassoRegistry       registry (fs, probe, L"C:\\Links");
        std::vector<RunningCasso>  running;



        machine.PowerCycle();
        machine.GetConnectors().SetRunningRegistry (&registry);

        Assert::AreEqual (S_OK, machine.GetConnectors().ConnectSerialPort (2, "tcp:6502"));
        AssertSucceeded (registry.Enumerate (running));
        Assert::AreEqual ((size_t) 1, running.size());
        Assert::AreEqual (2, running[0].serialPort);
        Assert::AreEqual (std::string ("127.0.0.1:6502"), running[0].address);
        Assert::AreEqual (machine.GetConfig().name, running[0].machine);
        Assert::AreEqual (2, machine.GetConnectors().GetSerialPortOnTcp (6502), L"port 2 has TCP port 6502");
        Assert::IsFalse  (machine.GetConnectors().IsSerialPortOnCard (2), L"a //c's built-in port");
        Assert::IsNotNull (network.FindBound (HostSocketKind::Tcp, 6502).get(), L"the port listens");

        Assert::AreEqual (S_OK, machine.GetConnectors().ConnectSerialPort (2, ""));
        AssertSucceeded (registry.Enumerate (running));
        Assert::IsTrue (running.empty(), L"connected elsewhere");
        Assert::AreEqual (0, machine.GetConnectors().GetSerialPortOnTcp (6502), L"and no port has TCP port 6502");

        Assert::AreEqual (S_OK, machine.GetConnectors().ConnectSerialPort (2, "tcp:6502"));
        machine.DetachSerialPorts();
        AssertSucceeded (registry.Enumerate (running));
        Assert::IsTrue (running.empty(), L"detached");

        machine.GetConnectors().SetRunningRegistry (nullptr);
    }

    TEST_METHOD (APortListeningAtOneAddress_IsRecordedAtThatAddress)
    {
        struct Probe : IProcessProbe
        {
            bool  TryGetStartTime (DWORD, uint64_t & outStarted) override { outStarted = 77; return true; }
        };

        FakeHostNetwork            network;
        TestMachine                machine  ("Apple2c", TestMachine::Slots::AsShipped, [&network] (MachineConfig &, MachineBuildServices & services)
        {
            services.hostNetwork = &network;
        });
        InMemoryFileSystem         fs;
        Probe                      probe;
        RunningCassoRegistry       registry (fs, probe, L"C:\\Links");
        std::vector<RunningCasso>  running;



        machine.GetConnectors().SetRunningRegistry (&registry);

        Assert::AreEqual (S_OK, machine.GetConnectors().ConnectSerialPort (2, "tcp:listen:192.168.1.20:6502"));
        AssertSucceeded (registry.Enumerate (running));
        Assert::AreEqual ((size_t) 1, running.size());
        Assert::AreEqual (std::string ("192.168.1.20:6502"), running[0].address);

        machine.GetConnectors().SetRunningRegistry (nullptr);
    }

    // The TCP port in use may be another Casso's, so listing it would connect
    // Casso Explorer to the wrong machine.
    TEST_METHOD (APortThatCannotListen_IsNotRecorded)
    {
        struct Probe : IProcessProbe
        {
            bool  TryGetStartTime (DWORD, uint64_t & outStarted) override { outStarted = 77; return true; }
        };

        FakeHostNetwork            network;
        TestMachine                machine  ("Apple2c", TestMachine::Slots::AsShipped, [&network] (MachineConfig &, MachineBuildServices & services)
        {
            services.hostNetwork = &network;
        });
        InMemoryFileSystem         fs;
        Probe                      probe;
        RunningCassoRegistry       registry (fs, probe, L"C:\\Links");
        std::vector<RunningCasso>  running;



        network.OccupyPort (HostSocketKind::Tcp, 6502);
        machine.GetConnectors().SetRunningRegistry (&registry);

        Assert::AreEqual (S_OK, machine.GetConnectors().ConnectSerialPort (2, "tcp:6502"));
        AssertSucceeded (registry.Enumerate (running));
        Assert::IsTrue   (running.empty());
        Assert::AreEqual (0, machine.GetConnectors().GetSerialPortOnTcp (6502));
        Assert::AreEqual ((size_t) 1, machine.GetSerialLinkReports().GetReports().size(), L"and the problem is reported");

        machine.GetConnectors().SetRunningRegistry (nullptr);
    }

    // The //c 80/40 case switch is a SOFTWARE-read switch: it only sets bit 7
    // of $C060 (RD80SW); a booting disk (PR#3) or an app reads it to pick the
    // width. The bare no-disk ROM screen never consults it, so "Check Disk
    // Drive." stays 40 columns either way. This boots the real ROM 4 with the
    // switch both in and out and proves (a) the no-disk screen is unchanged and
    // (b) $C060 reads back through the assembled //c bus with the documented
    // polarity: switch in (down) => bit 7 set (80), switch out (up) => clear (40).
    TEST_METHOD (EightyFortySwitchDrivesC060ButNotTheNoDiskScreen)
    {
        size_t  inCols  = 0;
        size_t  outCols = 0;
        Byte    inC060  = 0;
        Byte    outC060 = 0;



        auto  bootWithSwitch = [] (bool switchIn, size_t & outCols, Byte & outC060)
        {
            TestMachine machine ("Apple2c");

            machine.GetRefs().iieKeyboard->SetEightyColumnSwitchIn (switchIn);
            machine.PowerCycle();
            machine.GetRunner().RunCycles (15'000'000);

            auto  rows = TextScreenScraper::Scrape (machine);
            Assert::IsFalse (rows.empty(), L"scrape must yield rows");
            outCols = rows.front().size();
            outC060 = machine.GetMemoryBus().ReadByte (0xC060);
        };


        bootWithSwitch (true,  inCols,  inC060);
        bootWithSwitch (false, outCols, outC060);

        // (a) The no-disk screen is 40 columns regardless of the switch.
        Assert::AreEqual<size_t> (TextScreenScraper::kCols40, inCols,
            L"no-disk boot stays 40 cols even with the 80/40 switch in");
        Assert::AreEqual<size_t> (TextScreenScraper::kCols40, outCols,
            L"no-disk boot stays 40 cols with the 80/40 switch out");

        // (b) $C060 reads back live through the bus with the right polarity.
        Assert::AreEqual<Byte> (0x80, static_cast<Byte> (inC060 & 0x80),
            L"switch in (down) must set $C060 bit 7 (80-col select) through the bus");
        Assert::AreEqual<Byte> (0x00, static_cast<Byte> (outC060 & 0x80),
            L"switch out (up) must clear $C060 bit 7 (40-col select) through the bus");
    }
};

