#include "Pch.h"
#include "TestMachine.h"
#include "FixtureProvider.h"
#include "KeystrokeInjector.h"
#include "MachineIdle.h"
#include "TextScreenScraper.h"
#include "Machines/Apple2/Common/AppleMouse.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Core/InterruptController.h"
#include "Devices/RamDevice.h"
#include "Machines/Apple2/Common/VideoTiming.h"
#include "HResultAssert.h"
#include "Debugger/Reverse/InputJournal.h"


using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  AppleMouseTests
//
//  Two tiers. The device tier drives the IOU mouse hardware directly:
//  movement-interrupt latching across acknowledge (the "neither starve nor
//  double-fire" edge case), direction-line polarity, VBL latching, button
//  polarity, and the IOU access gate. The firmware tier is the oracle: it
//  boots the real //c ROM 4 and calls the mouse firmware's own protocol
//  entry points (phantom slot 7 on ROM 4 — $C712-$C719 table) against the
//  hardware model, proving the register contract end to end. The ROM comes
//  from scripts/FetchRoms.ps1 -Fixtures, and its absence fails the build
//  step by name rather than skipping anything.
//
////////////////////////////////////////////////////////////////////////////////

// Shared by both TEST_CLASSes below, so these live at file scope rather than
// on either one. `static` supplies the internal linkage the anonymous
// namespace was there for.





////////////////////////////////////////////////////////////////////////////////
//
//  DiagWritableDiskPath
//
//  A writable, bootable DOS 3.3 disk in the emulator's own cache, which the
//  three Diag_ cases below boot and (two of them) write to.
//
//  RESOLVED FROM THE ENVIRONMENT, not hard-coded. All three carried an
//  absolute path containing one developer's user name until 2026-09-02, so
//  they could not run for anybody else however the disk was provisioned --
//  the skip was structural rather than a property of the machine. Same cache
//  the emulator writes into and GuestSession reads from.
//
//  Not provisioned by anything: it is a disk a developer saved from a running
//  emulator, so these stay skip-when-absent rather than becoming a gate on a
//  file no script produces.
//
////////////////////////////////////////////////////////////////////////////////

static std::string DiagWritableDiskPath()
{
    wchar_t *  cacheRoot = nullptr;
    size_t     len       = 0;
    bool       hasCache  = _wdupenv_s (&cacheRoot, &len, L"LOCALAPPDATA") == 0
                           && cacheRoot != nullptr;
    std::string  path;



    if (hasCache)
    {
        path = (std::filesystem::path (cacheRoot) / L"Casso" / L"Disks" /
                L"DOS 3.3 Writable.woz").string();
        free (cacheRoot);
    }

    return path;
}

// IOU switch addresses ($C058-$C05F while access is enabled).
static constexpr Word  s_kDisXy  = 0xC058;
static constexpr Word  s_kEnbXy  = 0xC059;
static constexpr Word  s_kDisVbl = 0xC05A;
static constexpr Word  s_kEnbVbl = 0xC05B;





////////////////////////////////////////////////////////////////////////////////
//
//  EnableXyInterrupts
//
//  Enable movement interrupts through the front door: IOU access on,
//  ENBXY, IOU access off (the same bracket the firmware uses).
//
////////////////////////////////////////////////////////////////////////////////

static void EnableXyInterrupts (AppleMouse & mouse)
{
    mouse.WriteIouAccess (true);
    mouse.AccessIouSwitch (s_kEnbXy);
    mouse.WriteIouAccess (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleMouseDeviceTests
//
//  The //c's IOU mouse as a DEVICE: position latching, the button, and the two
//  interrupt sources.
//
//  Position is latched on the VBL EDGE rather than read live, which is the
//  behavior these pin -- guest software reads a coherent pair of coordinates
//  from one instant, and a live read would let X and Y come from different
//  moments mid-move.
//
//  The two interrupt sources are asserted independently, since VBL and movement
//  are separately enabled and a handler distinguishes them from the status
//  byte -- conflating them makes a mouse that moves generate phantom VBL
//  interrupts.
//
//  The mouse is ticked from the per-instruction cycle fan-out, so the tests
//  advance cycles rather than frames; that is what keeps interrupt pacing
//  locked to CPU progress.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (AppleMouseDeviceTests)
{
public:

    // One interrupt per movement unit: the line asserts when a unit latches,
    // HOLDS until the $C048 acknowledge (no starvation), and never re-fires
    // for the same unit (no double-fire). The next unit loads only after the
    // ack, re-asserting the line exactly once per unit.
    TEST_METHOD (MovementLatch_HoldsUntilAck_NeverDoubleFires)
    {
        InterruptController  ic;         // no CPU: observe via IsAnyAsserted
        AppleMouse           mouse;

        AssertSucceeded (mouse.AttachInterruptController (&ic));
        EnableXyInterrupts (mouse);

        mouse.MoveBy (2, 0);
        mouse.Tick (AppleMouse::kSampleQuantum);
        Assert::IsTrue  (ic.IsAnyAsserted(), L"first unit must assert the line");
        Assert::AreEqual<Byte> (0x80, mouse.ReadXInterruptStatus(), L"$C015 bit 7 pending");

        // Level-held, not pulsed: many ticks later it is still asserted and
        // still the SAME single unit (no second latch before the ack).
        for (int i = 0; i < 100; ++i) { mouse.Tick (1); }
        Assert::IsTrue (ic.IsAnyAsserted(), L"line must hold until acknowledged");

        mouse.AccessRstXY();
        Assert::IsFalse (ic.IsAnyAsserted(),          L"$C048 ack must drop the line");
        Assert::AreEqual<Byte> (0x00, mouse.ReadXInterruptStatus(), L"ack clears the pending flag");

        mouse.Tick (AppleMouse::kSampleQuantum);
        Assert::IsTrue (ic.IsAnyAsserted(), L"second queued unit re-asserts after ack");

        mouse.AccessRstXY();
        mouse.Tick (AppleMouse::kSampleQuantum);
        Assert::IsFalse (ic.IsAnyAsserted(), L"queue drained: no third interrupt");
    }


    // $C015/$C017 are STATUS, not acknowledges, despite being named RSTXINT
    // and RSTYINT (and despite MAME lowering its mouse IRQ on these reads).
    // The real ROM 4 firmware polls them inside its service loop and acks with
    // $C048; making the read clear the latch cost it movement units -- the
    // firmware oracle below tracked 2 of 5. Repeated reads must therefore be
    // idempotent, and only $C048 may drop the line.
    TEST_METHOD (ReadingStatusRegisters_DoesNotAcknowledge_OnlyRstxyDoes)
    {
        InterruptController  ic;
        AppleMouse           mouse;

        AssertSucceeded (mouse.AttachInterruptController (&ic));
        EnableXyInterrupts (mouse);

        mouse.MoveBy (1, 1);
        mouse.Tick (AppleMouse::kSampleQuantum);
        Assert::IsTrue (ic.IsAnyAsserted(), L"movement must assert the line");

        for (int i = 0; i < 3; ++i)
        {
            Assert::AreEqual<Byte> (0x80, mouse.ReadXInterruptStatus(), L"$C015 keeps reporting X");
            Assert::AreEqual<Byte> (0x80, mouse.ReadYInterruptStatus(), L"$C017 keeps reporting Y");
        }

        Assert::IsTrue (ic.IsAnyAsserted(), L"polling status must not acknowledge");

        mouse.AccessRstXY();
        Assert::AreEqual<Byte> (0x00, mouse.ReadXInterruptStatus(), L"$C048 clears X");
        Assert::AreEqual<Byte> (0x00, mouse.ReadYInterruptStatus(), L"$C048 clears Y");
        Assert::IsFalse        (ic.IsAnyAsserted(),                 L"and drops the line");
    }


    // $C019 is NOT part of the read-to-acknowledge family, which is the whole
    // reason it gets its own case: on the //c it flags "a VBL IRQ fired" and
    // survives its own read, clearing only on a $C07X access (Apple //c
    // Technical Note #9). An I/O reference calling it "RSTVBL ... remains set
    // until software reads this location" prompted exactly that mistake here.
    TEST_METHOD (ReadingVblFlag_DoesNotAcknowledgeIt_OnlyPtrigDoes)
    {
        InterruptController  ic;
        AppleMouse           mouse;
        VideoTiming          vt;
        auto                 advance = [&] (uint32_t cyc) { vt.Tick (cyc); mouse.Tick (cyc); };

        AssertSucceeded (mouse.AttachInterruptController (&ic));
        mouse.SetVideoTiming (&vt);

        mouse.WriteIouAccess  (true);
        mouse.AccessIouSwitch (s_kEnbVbl);
        mouse.WriteIouAccess  (false);

        advance (VideoTiming::kVblankStartCycle + 1);
        Assert::IsTrue (ic.IsAnyAsserted(), L"VBL onset must assert the line");

        // Reading it twice must report the flag twice: the read has no side
        // effect, so a firmware poll cannot accidentally acknowledge.
        Assert::AreEqual<Byte> (0x80, mouse.ReadVblInterrupt(), L"$C019 reports the flag");
        Assert::AreEqual<Byte> (0x80, mouse.ReadVblInterrupt(), L"and still reports it after a read");
        Assert::IsTrue         (ic.IsAnyAsserted(),            L"the line survives the read");

        mouse.AccessPtrig();
        Assert::AreEqual<Byte> (0x00, mouse.ReadVblInterrupt(), L"$C07X is what clears it");
        Assert::IsFalse        (ic.IsAnyAsserted(),            L"and drops the line");
    }


    // $C066/$C067 direction-line polarity, exactly as the firmware's service
    // loop consumes them: MOUX1 bit 7 = 1 -> X increments; MOUY1 is inverted
    // by the firmware (EOR #$80), so bit 7 = 0 -> Y increments.
    TEST_METHOD (DirectionLines_MatchFirmwarePolarity)
    {
        InterruptController  ic;
        AppleMouse           mouse;

        AssertSucceeded (mouse.AttachInterruptController (&ic));
        EnableXyInterrupts (mouse);

        mouse.MoveBy (+1, +1);
        mouse.Tick (AppleMouse::kSampleQuantum);
        Assert::AreEqual<Byte> (0x80, mouse.ReadMouX1(), L"+X (right) -> MOUX1 bit 7 set");
        Assert::AreEqual<Byte> (0x00, mouse.ReadMouY1(), L"+Y (down)  -> MOUY1 bit 7 clear");

        mouse.AccessRstXY();
        mouse.MoveBy (-1, -1);
        mouse.Tick (AppleMouse::kSampleQuantum);
        Assert::AreEqual<Byte> (0x00, mouse.ReadMouX1(), L"-X (left) -> MOUX1 bit 7 clear");
        Assert::AreEqual<Byte> (0x80, mouse.ReadMouY1(), L"-Y (up)   -> MOUY1 bit 7 set");
    }


    // VBL: the latch sets at vblank onset only while ENVBL is on, reads at
    // $C019 bit 7, and clears on the $C070 access. With ENVBL off, as after
    // a reset, $C019 bit 7 reads clear through vblank, so a program that
    // waits while the bit is set, as Karateka does, goes on.
    TEST_METHOD (VblLatch_OnsetSetsFlagWhileEnabled_PtrigClears)
    {
        InterruptController  ic;
        AppleMouse           mouse;
        VideoTiming          vt;

        AssertSucceeded (mouse.AttachInterruptController (&ic));
        mouse.SetVideoTiming (&vt);

        // Video timing and the mouse both receive the same cycle count from
        // AddCycles, so advance them in lockstep. The mouse samples the vblank
        // line on a coarse cadence (kSampleQuantum) rather than every tick, so
        // it must be fed realistic cycle counts -- a Tick(1) probe is not
        // guaranteed to land a sample. The vblank window (~4550 cycles) dwarfs
        // that cadence, so the onset edge is always caught.
        auto advance = [&] (uint32_t cyc) { vt.Tick (cyc); mouse.Tick (cyc); };

        // Masked VBL: tick into vblank -- the flag and the line stay low.
        advance (VideoTiming::kVblankStartCycle + 1);
        Assert::AreEqual<Byte> (0x00, mouse.ReadVblInterrupt(), L"no latch at onset while masked");
        Assert::IsFalse (ic.IsAnyAsserted(), L"DISVBL (default) masks the line");

        // Enable: the next onset latches and asserts.
        mouse.WriteIouAccess (true);
        mouse.AccessIouSwitch (s_kEnbVbl);
        mouse.WriteIouAccess (false);
        Assert::IsFalse (ic.IsAnyAsserted(), L"ENVBL alone asserts nothing");

        advance (VideoTiming::kCyclesPerFrame - 4000);
        advance (4000);
        Assert::AreEqual<Byte> (0x80, mouse.ReadVblInterrupt(), L"the onset after ENVBL latches");
        Assert::IsTrue (ic.IsAnyAsserted(), L"and asserts the line");

        // $C070 acknowledge.
        mouse.AccessPtrig();
        Assert::AreEqual<Byte> (0x00, mouse.ReadVblInterrupt(), L"$C070 clears the latch");
        Assert::IsFalse (ic.IsAnyAsserted(), L"ack drops the line");

        // Next frame's onset latches again (edge, not level): tick through
        // the display period (so the mouse observes not-vblank) and into the
        // following vblank.
        advance (VideoTiming::kCyclesPerFrame - 2000);   // wraps into display
        Assert::AreEqual<Byte> (0x00, mouse.ReadVblInterrupt(), L"still clear during display");
        advance (4000);                                   // next vblank onset
        Assert::AreEqual<Byte> (0x80, mouse.ReadVblInterrupt(), L"next onset re-latches");
        Assert::IsTrue (ic.IsAnyAsserted(), L"enabled + latched -> asserted");
    }


    //  The debugger's peek of $C063 has the guest's byte and adds nothing
    //  to the input journal; the guest's read adds the change.
    TEST_METHOD (Button_APeekIsNotJournaled)
    {
        AppleMouse    mouse;
        InputJournal  journal;

        journal.SetOn (true);
        mouse.SetInputJournal (&journal);
        mouse.SetButton (true);

        Assert::AreEqual<Byte> (0x00, mouse.PeekButton());
        Assert::AreEqual (journal.GetBeginIndex(), journal.GetEndIndex(), L"a peek is no input");

        Assert::AreEqual<Byte> (0x00, mouse.ReadButton());
        Assert::AreEqual (journal.GetBeginIndex() + 1, journal.GetEndIndex(), L"the guest's read is");
    }


    // $C063: ACTIVE LOW. Idle high (0x80); a press pulls the line to 0.
    TEST_METHOD (Button_ActiveLow)
    {
        AppleMouse  mouse;

        Assert::AreEqual<Byte> (0x80, mouse.ReadButton(), L"released idles high");
        mouse.SetButton (true);
        Assert::AreEqual<Byte> (0x00, mouse.ReadButton(), L"pressed pulls low");
        mouse.SetButton (false);
        Assert::AreEqual<Byte> (0x80, mouse.ReadButton(), L"release restores high");
    }




    // DISXY masks the line without discarding the pending flags; re-enabling
    // surfaces them again (mask, not clear).
    TEST_METHOD (DisXy_MasksLineWithoutClearingFlags)
    {
        InterruptController  ic;
        AppleMouse           mouse;

        AssertSucceeded (mouse.AttachInterruptController (&ic));
        EnableXyInterrupts (mouse);

        mouse.MoveBy (1, 0);
        mouse.Tick (AppleMouse::kSampleQuantum);
        Assert::IsTrue (ic.IsAnyAsserted());

        mouse.WriteIouAccess (true);
        mouse.AccessIouSwitch (s_kDisXy);
        Assert::IsFalse (ic.IsAnyAsserted(),           L"DISXY masks the line");
        Assert::AreEqual<Byte> (0x80, mouse.ReadXInterruptStatus(), L"flag survives the mask");

        mouse.AccessIouSwitch (s_kEnbXy);
        mouse.WriteIouAccess (false);
        Assert::IsTrue (ic.IsAnyAsserted(), L"re-enable surfaces the pending flag");
    }


    // BOTH documented address pairs drive the one IOUDIS latch, through the
    // bank that decodes them: $C078/$C079 (the pair ROM 4's firmware uses) and
    // $C07E/$C07F (SETIOUDIS/CLRIOUDIS). Apple //c Technical Note #9 documents
    // the second pair for VBL polling -- "turn IOUDis off by writing to $C07F,
    // then access ENVBL at $C05B" -- so a program following it must reach the
    // mouse switches, not the annunciators.
    TEST_METHOD (BothIouDisAddressPairs_GateTheMouseSwitches)
    {
        Apple2eSoftSwitchBank  bank (nullptr);
        AppleMouse             mouse;

        bank.SetMouse (&mouse);

        bank.Read (0xC079);
        Assert::IsTrue  (mouse.IsIouAccessEnabled(), L"$C079 enables IOU access");
        bank.Read (0xC078);
        Assert::IsFalse (mouse.IsIouAccessEnabled(), L"$C078 disables it");

        bank.Write (0xC07F, 0);
        Assert::IsTrue  (mouse.IsIouAccessEnabled(), L"$C07F (CLRIOUDIS) must enable it too");
        bank.Write (0xC07E, 0);
        Assert::IsFalse (mouse.IsIouAccessEnabled(), L"$C07E (SETIOUDIS) must disable it");
    }


    // Read, $C07E and $C07F are status reads -- RdIOUDis and RdDHIRES, bit 7
    // -- and must leave the latch alone. Tech Note #9's VBL acknowledge is a
    // $C07E read; one that switched IOU access off sent the next DISVBL
    // ($C05A) to the annunciators instead of the mouse. The polarities are
    // the ones the //c ROM's self-test checks: RdIOUDis is 1 with IOU access
    // off, and RdDHIRES is 1 with double hi-res OFF.
    TEST_METHOD (IouDisStatusReads_ReportWithoutMovingTheLatch)
    {
        static constexpr Byte  kStatusBit = 0x80;

        Apple2eSoftSwitchBank  bank (nullptr);
        AppleMouse             mouse;

        bank.SetMouse (&mouse);

        bank.Write (0xC07F, 0);                                   // CLRIOUDIS: access on
        Assert::AreEqual<Byte> (0, static_cast<Byte> (bank.Read (0xC07E) & kStatusBit), L"RdIOUDis reads IOU access on as 0");
        Assert::IsTrue (mouse.IsIouAccessEnabled(), L"a $C07E read must not switch IOU access off");

        bank.Write (0xC07E, 0);                                   // SETIOUDIS: access off
        Assert::AreEqual<Byte> (kStatusBit, static_cast<Byte> (bank.Read (0xC07E) & kStatusBit), L"RdIOUDis reads IOU access off as 1");

        bank.Write (0xC05E, 0);                                   // DHIRES on, with IOU access off
        Assert::AreEqual<Byte> (0, static_cast<Byte> (bank.Read (0xC07F) & kStatusBit), L"RdDHIRES reads double hi-res on as 0");
        Assert::IsFalse (mouse.IsIouAccessEnabled(), L"a $C07F read must not switch IOU access on");

        bank.Write (0xC05F, 0);                                   // DHIRES off
        Assert::AreEqual<Byte> (kStatusBit, static_cast<Byte> (bank.Read (0xC07F) & kStatusBit), L"RdDHIRES reads double hi-res off as 1");
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  AppleMouseFirmwareTests
//
//  The mouse as guest software SEES it: the $C4xx firmware entry points and
//  the soft switches behind them.
//
//  A separate suite from the device tests because it exercises the other side
//  of the contract -- the device can be correct while the firmware interface
//  it is reached through is wired wrong, and only these would notice.
//
//  The PTRIG acknowledgement is covered specifically. The //c's VBL interrupt
//  latch is sticky and is cleared by a partially-decoded PTRIG access across
//  $C070-$C07F, which is how MousePaint acks it -- getting that decode wrong
//  leaves the latch set and produces dead clicks and a laggy cursor.
//
//  Entry points are called the way firmware calls them, so the tests fail if
//  the ROM's expectations and the device's behavior drift apart.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (AppleMouseFirmwareTests)
{
public:

    // ROM 4 (Memory Expansion //c) identifies the mouse at phantom slot 7:
    // the Pascal pointing-device signature $C705=$38 $C707=$18 $C70B=$01
    // $C70C=$20 $C7FB=$D6, read through the live bus (no-slots $Cxxx
    // routing). This is how MousePaint-class software finds the mouse.
    TEST_METHOD (FirmwareIdentifiesMouseAtSlot7)
    {
        TestMachine   machine ("Apple2c");




        machine.PowerCycle();

        Assert::AreEqual<Byte> (0x38, machine.GetMemoryBus().ReadByte (0xC705), L"$C705 signature");
        Assert::AreEqual<Byte> (0x18, machine.GetMemoryBus().ReadByte (0xC707), L"$C707 signature");
        Assert::AreEqual<Byte> (0x01, machine.GetMemoryBus().ReadByte (0xC70B), L"$C70B signature");
        Assert::AreEqual<Byte> (0x20, machine.GetMemoryBus().ReadByte (0xC70C), L"$C70C device class");
        Assert::AreEqual<Byte> (0xD6, machine.GetMemoryBus().ReadByte (0xC7FB), L"$C7FB mouse id");
    }


    // Absolute targeting reads the firmware's clamp window and position from
    // the slot-7 screen holes, which the firmware keeps in main RAM. With
    // 80STORE+PAGE2 on, the CPU's $0400-$07FF is aux, so a read through the
    // bus finds the aux bytes instead.
    TEST_METHOD (AbsoluteTargeting_ReadsTheMainHolesWhateverTheCpuBanking)
    {
        struct Hole
        {
            Word  addr;
            Byte  value;
        };

        // A live 0..1023 clamp window on both axes, with the cursor at (0,0).
        static constexpr Hole  kHoles[] =
        {
            { 0x047D, 0x00 }, { 0x057D, 0x00 },     // X min
            { 0x067D, 0xFF }, { 0x077D, 0x03 },     // X max
            { 0x04FD, 0x00 }, { 0x05FD, 0x00 },     // Y min
            { 0x06FD, 0xFF }, { 0x07FD, 0x03 },     // Y max
            { 0x047F, 0x00 }, { 0x057F, 0x00 },     // X position
            { 0x04FF, 0x00 }, { 0x05FF, 0x00 },     // Y position
        };

        TestMachine   machine ("Apple2c", TestMachine::Slots::Empty);
        MemoryBus   & bus     = machine.GetMemoryBus();
        Byte        * mainRam = nullptr;



        machine.PowerCycle();
        mainRam = machine.GetRefs().mainRamDev->GetData();

        bus.WriteByte (0xC001, 0);                  // 80STORE on
        bus.ReadByte  (0xC055);                     // PAGE2 on: CPU $0400-$07FF is aux

        // The window lives in main; the aux holes are zero, which no live
        // window can be.
        for (const Hole & hole : kHoles)
        {
            mainRam[hole.addr] = hole.value;
            bus.WriteByte (hole.addr, 0x00);
        }

        Assert::AreEqual<Byte> (0x03, mainRam[0x077D], L"fixture: the window is in main RAM");
        Assert::AreEqual<Byte> (0x00, bus.ReadByte (0x077D), L"fixture: the bus is banked to aux");

        machine.GetMouse()->SetHostTargetFraction (0x8000, 0x8000);

        for (int i = 0; i < 32; i++)
        {
            machine.GetMouse()->Tick (AppleMouse::kSampleQuantum);
        }

        Assert::AreEqual<Byte> (0x80, machine.GetMouse()->ReadXInterruptStatus(),
            L"a mid-window target must queue +X motion from the main holes, not the bank PAGE2 gives the CPU");
        Assert::AreEqual<Byte> (0x80, machine.GetMouse()->ReadMouX1(),
            L"and the motion is toward +X");
    }


    // The oracle: the REAL ROM 4 mouse firmware runs against the hardware
    // model. A RAM driver calls the firmware's own protocol entries
    // (INITMOUSE $C740 -> SETMOUSE $C71C mode 1, transparent) and spins with
    // interrupts enabled; injected host motion then flows entirely through
    // the firmware's IRQ service -- movement interrupt, $C066/$C067
    // direction reads, position update, $C048 acknowledge -- one interrupt
    // per unit. READMOUSE ($C728) must report the summed position in the
    // slot-7 screen holes, and the button must read through bit 7 of the
    // status hole.
    TEST_METHOD (FirmwareTracksMotionAndButton_TransparentMode)
    {
        {
            TestMachine  machine ("Apple2c");
            Word          addr    = 0;
            int           x       = 0;
            int           y       = 0;
            Byte          status  = 0;
            int           tx      = 0;
            int           ty      = 0;
            char          msg[96];

            machine.PowerCycle();

            // Let the reset firmware initialize (screen, zero page) and run
            // past the first VBL onset so the VBL latch is set -- the firmware's
            // interrupt-enable path samples $C019 before programming the IOU.
            machine.GetRunner().RunCycles (60'000);

            // Driver 1 @ $0300: INITMOUSE, SETMOUSE(mode 1), CLI, spin.
            // Protocol: X = $Cn, Y = $n0 (n = 7), A = argument.
            const Byte kInit[] =
            {
                0xA2, 0xC7,          // LDX #$C7
                0xA0, 0x70,          // LDY #$70
                0x20, 0x40, 0xC7,    // JSR $C740   INITMOUSE
                0xA9, 0x01,          // LDA #$01    mode 1: mouse on, transparent
                0xA2, 0xC7,          // LDX #$C7
                0xA0, 0x70,          // LDY #$70
                0x20, 0x1C, 0xC7,    // JSR $C71C   SETMOUSE
                0x58,                // CLI
                0x4C, 0x11, 0x03,    // JMP $0311   spin, interrupts enabled
            };
            addr = 0x0300;
            for (Byte b : kInit) { machine.GetCpu()->WriteByte (addr++, b); }

            machine.GetCpu()->SetPC (0x0300);
            machine.GetRunner().RunCycles (150'000);

            // Inject host motion; the firmware services it one unit per IRQ.
            machine.GetMouse()->MoveBy (+5, +3);
            machine.GetRunner().RunCycles (300'000);

            // Driver 2 @ $0320: READMOUSE, spin.
            const Byte kRead[] =
            {
                0xA2, 0xC7,          // LDX #$C7
                0xA0, 0x70,          // LDY #$70
                0x20, 0x28, 0xC7,    // JSR $C728   READMOUSE
                0x4C, 0x27, 0x03,    // JMP $0327   spin
            };
            addr = 0x0320;
            for (Byte b : kRead) { machine.GetCpu()->WriteByte (addr++, b); }

            machine.GetCpu()->SetPC (0x0320);
            machine.GetRunner().RunCycles (100'000);

            // Slot-7 screen holes: $047F/$057F = X lo/hi, $04FF/$05FF = Y lo/hi.
            x = machine.GetCpu()->ReadByte (0x047F) | (machine.GetCpu()->ReadByte (0x057F) << 8);
            y = machine.GetCpu()->ReadByte (0x04FF) | (machine.GetCpu()->ReadByte (0x05FF) << 8);

            // Diagnostics for the firmware-oracle iteration loop.
            {
                char  diag[256];
                sprintf_s (diag,
                    "DIAG: x=%d y=%d PC=%04X xyEn=%d vblEn=%d xInt=%02X yInt=%02X "
                    "mode07FF=%02X status077F=%02X anyIrq=%d",
                    x, y, machine.GetCpu()->GetPC(),
                    machine.GetMouse()->AreXyInterruptsEnabled() ? 1 : 0,
                    machine.GetMouse()->AreVblInterruptsEnabled() ? 1 : 0,
                    machine.GetMouse()->ReadXInterruptStatus(),
                    machine.GetMouse()->ReadYInterruptStatus(),
                    machine.GetCpu()->ReadByte (0x07FF),
                    machine.GetCpu()->ReadByte (0x077F),
                    machine.GetInterruptController().IsAnyAsserted() ? 1 : 0);
                Logger::WriteMessage (diag);
            }

            Assert::AreEqual (5, x, L"firmware-tracked X after +5 units");
            Assert::AreEqual (3, y, L"firmware-tracked Y after +3 units");

            // Button: press, READMOUSE again, status hole $077F bit 7 = down.
            machine.GetMouse()->SetButton (true);
            machine.GetCpu()->SetPC (0x0320);
            machine.GetRunner().RunCycles (100'000);

            status = machine.GetCpu()->ReadByte (0x077F);
            Assert::IsTrue ((status & 0x80) != 0, L"$077F bit 7: button currently down");

            // Absolute targeting (the GUI path)
            // Publish a mid-viewport fraction; the DEVICE must project it into
            // the firmware's live clamp window (read from the screen holes on
            // the CPU thread) and march the firmware there one interrupt per
            // unit. Default clamps are 0..1023, so 50%/50% ~= (511, 511).
            // Regression: the original UI-thread PeekByte mapping read stale
            // memory and silently no-oped in production (X/Y stuck at 0).
            machine.GetMouse()->SetHostTargetFraction (0x8000, 0x8000);
            machine.GetRunner().RunCycles (8'000'000);

            machine.GetCpu()->SetPC (0x0320);                          // READMOUSE stub
            machine.GetRunner().RunCycles (100'000);

            tx = machine.GetCpu()->ReadByte (0x047F) | (machine.GetCpu()->ReadByte (0x057F) << 8);
            ty = machine.GetCpu()->ReadByte (0x04FF) | (machine.GetCpu()->ReadByte (0x05FF) << 8);
            sprintf_s (msg, "absolute target -> firmware position (%d, %d)", tx, ty);
            Logger::WriteMessage (msg);
            Assert::IsTrue (tx > 495 && tx < 528, L"absolute X lands near mid-clamp (~511)");
            Assert::IsTrue (ty > 495 && ty < 528, L"absolute Y lands near mid-clamp (~511)");
        }
    }


    //  A TOOL, NOT A TEST. It asserts nothing about what it observes: it boots
    //  a //c from a writable DOS 3.3 disk, types the BASIC mouse program
    //  (PR#7 plus CHR$(1) to turn the mouse on, IN#7 to redirect input so
    //  INPUT reads X, Y and the button from the firmware), injects host
    //  motion and a click, then DUMPS the screen and a status line for a
    //  human to read. Whatever it finds, it passes.
    //
    //  So do not read a green run here as evidence of anything. It is the
    //  instrument to reach for when a mouse problem is being investigated and
    //  the question is what the firmware hook actually does, which the
    //  protocol-entry oracle tests above cannot show because they check the
    //  device rather than the BASIC path through it.
    //
    //  RUN IT DELIBERATELY, ON DEMAND:
    //
    //      scripts\RunTests.ps1 -Filter Diag_BasicInSevenHookTracksMotion
    //
    //  after removing its TEST_IGNORE attribute locally, since an ignored test
    //  is skipped even when picked by name, and put a bootable, writable DOS
    //  3.3 disk at %LOCALAPPDATA%\Casso\Disks\DOS 3.3 Writable.woz first --
    //  save one from a running emulator, or build one with
    //  `CassoCli disk create "<that path>" --format dos33 --bootable <master>`.
    //  The attribute makes an ordinary suite run report it as skipped rather
    //  than passed, and a run without that disk fails.
    BEGIN_TEST_METHOD_ATTRIBUTE (Diag_BasicInSevenHookTracksMotion)
        TEST_IGNORE()
    END_TEST_METHOD_ATTRIBUTE()

    TEST_METHOD (Diag_BasicInSevenHookTracksMotion)
    {
        const std::string  kDiskPath = DiagWritableDiskPath();
        std::ifstream f (kDiskPath, std::ios::binary);

        if (!f.good())
        {
            Assert::Fail (L"the writable DOS 3.3 disk is absent");
        }
        else
        {
            TestMachine  machine ("Apple2c");
            char          st[128];

            std::vector<uint8_t>  bytes ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char> ());

            machine.PowerCycle();
            AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, kDiskPath, DiskFormat::Woz, bytes));

            MachineIdle::RunUntilIdle (machine, 60'000'000);                       // boot DOS 3.3 to ]
            auto dump = [&] (const char * tag)
            {
                Logger::WriteMessage (tag);
                for (const std::string & row : TextScreenScraper::Scrape (machine))
                {
                    Logger::WriteMessage (row.c_str());
                }
            };

            KeystrokeInjector::InjectLine (machine, "10 D$=CHR$(4)");
            KeystrokeInjector::InjectLine (machine, "20 PRINT D$;\"PR#7\":PRINT CHR$(1):PRINT D$;\"PR#0\"");
            KeystrokeInjector::InjectLine (machine, "30 PRINT D$;\"IN#7\"");
            KeystrokeInjector::InjectLine (machine, "40 INPUT \"\";X,Y,B");
            KeystrokeInjector::InjectLine (machine, "50 PRINT X;\" \";Y;\" \";B");
            KeystrokeInjector::InjectLine (machine, "60 GOTO 40");
            KeystrokeInjector::InjectLine (machine, "RUN", 2'000'000);

            machine.GetMouse()->MoveBy (+7, +4);                       // host motion
            machine.GetRunner().RunCycles (4'000'000);
            machine.GetMouse()->SetButton (true);
            machine.GetRunner().RunCycles (2'000'000);
            dump ("---- screen after RUN + motion ----");
            sprintf_s (st, "xyEn=%d mode07FF=%02X PC=%04X",
                       machine.GetMouse()->AreXyInterruptsEnabled() ? 1 : 0,
                       machine.GetCpu()->ReadByte (0x07FF), machine.GetCpu()->GetPC());
            Logger::WriteMessage (st);
        }
    }
};
