#include "Pch.h"

#include "EmuTests/ReverseSessionRig.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Core/MachineConfig.h"
#include "Devices/Acia6551.h"
#include "Devices/IAciaEndpoint.h"
#include "Devices/Printer/PrinterByteRing.h"
#include "Machines/Apple2/Common/SuperSerialCard.h"
#include "Shell/MachineConnectors.h"
#include "Shell/ScratchReplayMachine.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;


static constexpr uint64_t  s_kSerialSliceCycles = 3000;
static constexpr size_t    s_kSerialSlices      = 240;
static constexpr size_t    s_kSerialSampleEvery = 7;
static constexpr size_t    s_kSerialShuffle     = 5;
static constexpr size_t    s_kSerialFeedEvery   = 4;
static constexpr uint64_t  s_kOneKeyframe       = 60;      // frames, more than s_kSerialSlices take
static constexpr Word      s_kSerialProgram     = 0x0800;
static constexpr Word      s_kSerialStore       = 0x0300;





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseSerialTests
//
//  Bytes a host attachment feeds a 6551 arrive from outside the machine, so
//  a replay has them only from the input journal. A //c runs a loop that
//  stores each byte its first serial port receives, while the test feeds
//  bytes between slices as a host attachment's thread would. After a seek
//  back to each sample, the machine's state must match the live state there.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ReverseSerialTests)
{
public:

    //  An attachment that stores every byte the port sends.
    class CapturingEndpoint : public IAciaEndpoint
    {
    public:
        void  OnByteTransmitted (Byte value) override { bytes.push_back (value); }

        std::vector<Byte>  bytes;
    };

    struct Sample
    {
        uint64_t           position = 0;
        uint64_t           cycle    = 0;
        std::vector<Byte>  state;
    };


    TEST_METHOD (HostFedBytesAreReplayedFromTheJournal)
    {
        TestMachine          machine    ("Apple2c");
        ReverseController    controller (machine);
        std::vector<Sample>  samples;
        Sample               last;
        ReverseResult        result;
        HRESULT              hr         = S_OK;
        size_t               count      = 0;
        size_t               i          = 0;



        PrepareReceiver (machine);

        hr = controller.Start (ReverseSessionRig::MakeSettings (1));
        AssertSucceeded (hr, L"Start");

        samples = RecordSession (machine, true);
        last    = TakeSample (machine);
        count   = samples.size();

        Assert::IsTrue (CountRecords (machine, InputKind::AciaByte) > 0, L"the bytes the port took are journaled");
        Assert::AreNotEqual<Byte> (0, machine.GetMemoryBus().ReadByte (s_kSerialStore), L"the guest must have received bytes");

        for (i = 0; i < count; i++)
        {
            const Sample  & sample = samples[(i * s_kSerialShuffle) % count];

            hr = controller.GetSeeker().SeekToCycle (sample.cycle, result);
            AssertSucceeded (hr, L"SeekToCycle");

            Assert::IsTrue (result.outcome == ReverseOutcome::Moved, L"a seek inside history moves");
            Assert::AreEqual<uint64_t> (sample.position, result.position, L"the seek lands on the sampled boundary");
            CheckState (sample.state, ReverseSessionRig::Save (machine), sample.position);
        }

        hr = controller.GetSeeker().SeekToCycle (UINT64_MAX, result);
        AssertSucceeded (hr, L"SeekToCycle live");

        CheckState (last.state, ReverseSessionRig::Save (machine), last.position);
        Assert::IsFalse (controller.GetSpan().IsInHistory(), L"at the live end the machine is live again");
    }


    //  The //c's ports have a loopback plug: a byte the guest sends comes
    //  back to it. A replay sends it again, so the journal has none.
    TEST_METHOD (ALoopedBackByteIsNotJournaled)
    {
        TestMachine          machine    ("Apple2c", TestMachine::PlugInSerialLoopbacks);
        ReverseController    controller (machine);
        std::vector<Sample>  samples;
        ReverseResult        result;
        HRESULT              hr         = S_OK;
        size_t               count      = 0;
        size_t               i          = 0;



        PrepareLoopback (machine);

        hr = controller.Start (ReverseSessionRig::MakeSettings (1));
        AssertSucceeded (hr, L"Start");

        samples = RecordSession (machine, false);
        count   = samples.size();

        Assert::AreEqual<Byte> (1, machine.GetMemoryBus().ReadByte (s_kSerialStore + 1), L"the guest must have read back what it sent");
        Assert::AreEqual<size_t> (0, CountRecords (machine, InputKind::AciaByte), L"nothing from the plug is journaled");

        for (i = 0; i < count; i++)
        {
            const Sample  & sample = samples[(i * s_kSerialShuffle) % count];

            hr = controller.GetSeeker().SeekToCycle (sample.cycle, result);
            AssertSucceeded (hr, L"SeekToCycle");

            CheckState (sample.state, ReverseSessionRig::Save (machine), sample.position);
        }
    }


    //  Behind live the journal supplies the bytes, so one the host sends then
    //  waits: the seek to the live end arrives at exactly the machine that was
    //  live, and the byte is taken, and journaled, once the machine runs live.
    TEST_METHOD (ABytePushedBehindLiveWaitsUntilLive)
    {
        static constexpr Byte  kLate = 0xA5;
        TestMachine            machine    ("Apple2c");
        ReverseController      controller (machine);
        std::vector<Sample>    samples;
        Sample                 last;
        ReverseResult          result;
        HRESULT                hr         = S_OK;
        size_t                 before     = 0;
        size_t                 waiting    = 0;



        PrepareReceiver (machine);

        hr = controller.Start (ReverseSessionRig::MakeSettings (1));
        AssertSucceeded (hr, L"Start");

        samples = RecordSession (machine, true);
        last    = TakeSample (machine);
        before  = CountRecords (machine, InputKind::AciaByte);
        waiting = machine.GetRefs().serialChips[0]->GetQueuedReceiveCount();

        hr = controller.GetSeeker().SeekToCycle (samples[samples.size() / 2].cycle, result);
        AssertSucceeded (hr, L"SeekToCycle");
        Assert::IsTrue (controller.GetSpan().IsInHistory());

        machine.GetRefs().serialChips[0]->EnqueueReceivedBytes (&kLate, 1);

        hr = controller.GetSeeker().SeekToCycle (UINT64_MAX, result);
        AssertSucceeded (hr, L"SeekToCycle live");

        CheckState (last.state, ReverseSessionRig::Save (machine), last.position);
        Assert::AreEqual<size_t> (waiting + 1, machine.GetRefs().serialChips[0]->GetQueuedReceiveCount(), L"the byte waits in the queue");

        machine.GetRunner().RunCycles (s_kSerialSliceCycles);

        Assert::AreEqual<size_t> (before + 1, CountRecords (machine, InputKind::AciaByte), L"taken live and journaled");
    }


    //  A change made in the past makes the machine live there. The bytes the
    //  port took from the host after that point go to the receiver again,
    //  so the guest gets them without the host sending them again.
    TEST_METHOD (AResumeFromThePastReceivesTheBytesTakenSince)
    {
        static constexpr Byte  kBytes[] = { 'H', 'E', 'L', 'L', 'O' };
        static constexpr Word  kStored  = 0x0300;
        TestMachine            machine    ("Apple2c");
        ReverseController      controller (machine);
        ReverseResult          result;
        HRESULT                hr         = S_OK;
        uint64_t               point      = 0;
        size_t                 i          = 0;



        PrepareReceiver (machine);

        hr = controller.Start (ReverseSessionRig::MakeSettings (1));
        AssertSucceeded (hr, L"Start");

        RecordSession (machine, false);
        point = machine.GetCpu()->GetTotalCycles();

        machine.GetRefs().serialChips[0]->EnqueueReceivedBytes (kBytes, sizeof (kBytes));
        RecordSession (machine, false);

        Assert::AreEqual (kBytes[4], machine.GetMemoryBus().ReadByte (kStored + 4), L"the guest received them live");

        hr = controller.GetSeeker().SeekToCycle (point, result);
        AssertSucceeded (hr, L"SeekToCycle");
        Assert::AreNotEqual (kBytes[0], machine.GetMemoryBus().ReadByte (kStored), L"and not yet at the point");

        hr = controller.GetSeeker().OnMachineChanged();
        AssertSucceeded (hr, L"OnMachineChanged");

        RecordSession (machine, false);

        for (i = 0; i < sizeof (kBytes); i++)
        {
            Assert::AreEqual (kBytes[i], machine.GetMemoryBus().ReadByte ((Word) (kStored + i)), L"each byte, in order, received again");
        }
    }


    //  What the guest sends was sent live: a seek back and a seek to the live
    //  end, both replays, send nothing to the attachment, and the machine
    //  sends again once it runs live.
    TEST_METHOD (AReplaySendsNothingToTheAttachment)
    {
        TestMachine          machine    ("Apple2c");
        ReverseController    controller (machine);
        CapturingEndpoint    capture;
        ReverseResult        result;
        HRESULT              hr         = S_OK;
        size_t               sent       = 0;



        PrepareSender (machine);
        machine.GetRefs().serialChips[0]->SetEndpoint (&capture);

        hr = controller.Start (ReverseSessionRig::MakeSettings (1));
        AssertSucceeded (hr, L"Start");

        RecordSession (machine, false);
        sent = capture.bytes.size();
        Assert::IsTrue (sent > 0, L"live, the port sends");

        hr = controller.GetSeeker().SeekToPosition (controller.GetSeeker().GetOldestPosition(), result);
        AssertSucceeded (hr, L"SeekToPosition oldest");

        hr = controller.GetSeeker().SeekToCycle (UINT64_MAX, result);
        AssertSucceeded (hr, L"SeekToCycle live");

        Assert::AreEqual (sent, capture.bytes.size(), L"the replays send nothing");

        machine.GetRunner().RunCycles (s_kSerialSliceCycles);
        Assert::IsTrue (capture.bytes.size() > sent, L"live again, the port sends");

        machine.GetRefs().serialChips[0]->SetEndpoint (nullptr);
    }


    //  A resume from the past drops the host's connections, the serial
    //  attachments' among them.
    TEST_METHOD (DroppingHostConnectionsReachesEachSerialAttachment)
    {
        class DroppingEndpoint : public IAciaEndpoint
        {
        public:
            void  OnByteTransmitted (Byte value) override { (void) value; }
            void  DropConnection    () override           { drops++; }

            int  drops = 0;
        };

        TestMachine       machine ("Apple2c");
        DroppingEndpoint  port1;
        DroppingEndpoint  port2;



        machine.GetRefs().serialChips[0]->SetEndpoint (&port1);
        machine.GetRefs().serialChips[1]->SetEndpoint (&port2);

        machine.GetHostInput().DropConnections();

        Assert::AreEqual (1, port1.drops);
        Assert::AreEqual (1, port2.drops);

        machine.GetRefs().serialChips[0]->SetEndpoint (nullptr);
        machine.GetRefs().serialChips[1]->SetEndpoint (nullptr);
    }

    //  The heat map's and the call record's replays run on a scratch machine
    //  built from the running machine's config, attachments and all, and
    //  what it sends was sent live.
    TEST_METHOD (AScratchReplayMachineIsMuted)
    {
        ScratchReplayMachine  scratch;
        MachineConfig         config;
        HRESULT               hr      = S_OK;



        TestMachine::LoadConfig ("Apple2c", config);
        scratch.SetMachine (config, L"Apple2c");

        hr = scratch.Build();
        AssertSucceeded (hr, L"Build");

        Assert::IsTrue (scratch.GetMachine()->GetOutputMute().IsMuted(), L"the scratch machine is muted");
    }


    //  A line the attachment changes is an input. The loop stores what it
    //  reads in the status register, which has DSR and DCD.
    TEST_METHOD (AModemLineChangeIsReplayed)
    {
        TestMachine        machine ("Apple2c");
        CapturingEndpoint  capture;



        PreparePoller (machine, 0xC099);
        machine.GetRefs().serialChips[0]->SetEndpoint (&capture);

        CheckReplaysAcross (machine, [&machine] (size_t slice)
        {
            machine.GetRefs().serialChips[0]->SetModemInputs (true, slice % 3 != 0, slice % 5 < 3);
        });

        machine.GetRefs().serialChips[0]->SetEndpoint (nullptr);
    }


    //  The same for a port of the 8530, whose command register has CTS and
    //  DCD.
    TEST_METHOD (AnScc8530ModemLineChangeIsReplayed)
    {
        TestMachine        machine ("Apple2eGs", TestMachine::Slots::Empty);
        CapturingEndpoint  capture;



        PreparePoller (machine, 0xC039);
        machine.GetRefs().serialChips[0]->SetEndpoint (&capture);

        CheckReplaysAcross (machine, [&machine] (size_t slice)
        {
            machine.GetRefs().serialChips[0]->SetModemInputs (slice % 3 != 0, true, slice % 5 < 3);
        });

        machine.GetRefs().serialChips[0]->SetEndpoint (nullptr);
    }


    //  Behind live a line the attachment changes waits, as a byte does.
    TEST_METHOD (AModemLineChangedBehindLiveWaitsUntilLive)
    {
        TestMachine          machine    ("Apple2c");
        ReverseController    controller (machine);
        CapturingEndpoint    capture;
        Acia6551           & acia       = static_cast<Acia6551 &> (*machine.GetRefs().serialChips[0]);
        Sample               last;
        ReverseResult        result;
        HRESULT              hr         = S_OK;



        PreparePoller (machine, 0xC099);
        acia.SetEndpoint (&capture);

        hr = controller.Start (ReverseSessionRig::MakeSettings (1));
        AssertSucceeded (hr, L"Start");

        RecordSession (machine, false);
        last = TakeSample (machine);

        hr = controller.GetSeeker().SeekToPosition (controller.GetSeeker().GetOldestPosition(), result);
        AssertSucceeded (hr, L"SeekToPosition");

        acia.SetModemInputs (false, true, false);

        hr = controller.GetSeeker().SeekToCycle (UINT64_MAX, result);
        AssertSucceeded (hr, L"SeekToCycle live");

        CheckState (last.state, ReverseSessionRig::Save (machine), last.position);
        Assert::IsTrue (acia.IsCtsTrue(), L"the replay didn't take the change");

        machine.GetRunner().RunCycles (s_kSerialSliceCycles);

        Assert::IsFalse (acia.IsCtsTrue(), L"live again, the line has changed");
        Assert::AreEqual<Byte> (Acia6551::kStatusDcd, (Byte) (acia.GetStatus() & Acia6551::kStatusDcd));

        acia.SetEndpoint (nullptr);
    }


    //  The lines go off and come back on. At a point between the two they are
    //  off, and a machine made live there has the attachment's again. The
    //  history has one keyframe before the changes, so the seek replays the
    //  first one.
    TEST_METHOD (AResumeBetweenLineChangesUsesTheCurrentLines)
    {
        TestMachine          machine    ("Apple2c");
        ReverseController    controller (machine);
        CapturingEndpoint    capture;
        Acia6551           & acia       = static_cast<Acia6551 &> (*machine.GetRefs().serialChips[0]);
        std::vector<Sample>  samples;
        ReverseResult        result;
        HRESULT              hr         = S_OK;



        PreparePoller (machine, 0xC099);
        acia.SetEndpoint (&capture);

        hr = controller.Start (ReverseSessionRig::MakeSettings (s_kOneKeyframe));
        AssertSucceeded (hr, L"Start");

        samples = RecordSession (machine, false, [&acia] (size_t slice)
        {
            if (slice == 100 || slice == 170)
            {
                acia.SetModemInputs (slice == 170, slice == 170, slice == 170);
            }
        });

        for (const Sample & sample : samples)
        {
            hr = controller.GetSeeker().SeekToCycle (sample.cycle, result);
            AssertSucceeded (hr, L"SeekToCycle");

            if (!acia.IsCtsTrue())
            {
                break;
            }
        }

        Assert::IsFalse (acia.IsCtsTrue(), L"a sample has the lines off");

        hr = controller.GetSeeker().OnMachineChanged();
        AssertSucceeded (hr, L"OnMachineChanged");

        machine.GetRunner().RunCycles (s_kSerialSliceCycles);

        Assert::IsTrue (acia.IsCtsTrue(), L"live again, the lines are the attachment's");

        acia.SetEndpoint (nullptr);
    }


    //  A plug swapped for another device partway through. A byte sent before
    //  the swap came back to the port and one sent after it did not.
    TEST_METHOD (AConnectorChangeIsReplayed)
    {
        TestMachine  machine ("Apple2c");



        PrepareLoopback (machine);

        CheckReplaysAcross (machine, [&machine] (size_t slice)
        {
            HRESULT  hr = S_OK;



            if (slice == 100)
            {
                hr = machine.GetConnectors().ConnectSerialPort (1, kpszImageWriterDevice);
                AssertSucceeded (hr, L"ConnectSerialPort");
            }
        });
    }


    //  The printer comes off its card and goes back on. The loop stores the
    //  card's status byte.
    TEST_METHOD (APrinterChangeIsReplayed)
    {
        TestMachine  machine ("Apple2e", [] (MachineConfig & config) { EnableDevice (config, "parallel-printer"); });



        PreparePoller (machine, 0xC091);

        CheckReplaysAcross (machine, [&machine] (size_t slice)
        {
            HRESULT  hr = S_OK;



            if (slice == 100 || slice == 170)
            {
                hr = machine.GetConnectors().ConnectParallelPrinter (1, slice == 170);
                AssertSucceeded (hr, L"ConnectParallelPrinter");
            }
        });
    }


    //  A printer whose buffer fills and is then drained reads busy and ready.
    TEST_METHOD (APrinterBusyIsReplayed)
    {
        TestMachine  machine ("Apple2e", [] (MachineConfig & config) { EnableDevice (config, "parallel-printer"); });



        PreparePoller (machine, 0xC091);

        CheckReplaysAcross (machine, [&machine] (size_t slice)
        {
            PrinterByteRing  * ring  = machine.GetRefs().printerRing;
            Byte               value = 0;



            while (slice == 100 && ring->TryPush (0))
            {
            }

            while (slice == 170 && ring->TryPop (value))
            {
            }
        });
    }


    //  The card's switches changed in Settings: the loop stores the byte with
    //  switch bank 1.
    TEST_METHOD (ASwitchChangeIsReplayed)
    {
        TestMachine  machine ("Apple2e", [] (MachineConfig & config) { EnableDevice (config, kpszSuperSerialCardDevice); });
        Word         base    = (Word) (SuperSerialCard::kSlotIoBase + machine.GetRefs().superSerialCard->GetSlot() * SuperSerialCard::kSlotIoStride);



        PreparePoller (machine, (Word) (base + SuperSerialCard::kDipSwitch1Offset));

        CheckReplaysAcross (machine, [&machine] (size_t slice)
        {
            SuperSerialCard  * card     = machine.GetRefs().superSerialCard;
            SscSwitches        switches = card->GetSwitches();



            if (slice == 100)
            {
                switches.SetOn (SscBank::Sw1, 1, !switches.IsOn (SscBank::Sw1, 1));
                switches.SetOn (SscBank::Sw2, 6, !switches.IsOn (SscBank::Sw2, 6));
                machine.GetConnectors().SetSerialCardSwitches (card->GetSlot(), switches);
            }
        });
    }


    //  The switches are a setting. A machine made live at a point before they
    //  changed has the current ones, and history has a keyframe with them.
    TEST_METHOD (AResumeFromThePastUsesTheCurrentSwitches)
    {
        TestMachine          machine    ("Apple2e", [] (MachineConfig & config) { EnableDevice (config, kpszSuperSerialCardDevice); });
        ReverseController    controller (machine);
        SuperSerialCard    & card       = *machine.GetRefs().superSerialCard;
        Word                 address    = (Word) (SuperSerialCard::kSlotIoBase + card.GetSlot() * SuperSerialCard::kSlotIoStride + SuperSerialCard::kDipSwitch1Offset);
        SscSwitches          switches   = card.GetSwitches();
        ReverseResult        result;
        HRESULT              hr         = S_OK;
        Byte                 before     = 0;
        Byte                 after      = 0;
        Byte                 value      = 0;



        PreparePoller (machine, address);

        hr = controller.Start (ReverseSessionRig::MakeSettings (1));
        AssertSucceeded (hr, L"Start");

        RecordSession (machine, false);
        before = switches.GetDipSwitch1Byte (0);

        switches.SetOn (SscBank::Sw1, 1, !switches.IsOn (SscBank::Sw1, 1));
        machine.GetConnectors().SetSerialCardSwitches (card.GetSlot(), switches);
        after = switches.GetDipSwitch1Byte (0);
        RecordSession (machine, false);

        hr = controller.GetSeeker().SeekToPosition (controller.GetSeeker().GetOldestPosition(), result);
        AssertSucceeded (hr, L"SeekToPosition");

        card.TryPeekIo (address, value);
        Assert::AreEqual ((Byte) (before & 0x80), (Byte) (value & 0x80), L"the old switches at the point");
        Assert::IsTrue (card.GetSwitches() == switches, L"the setting is the current one");

        hr = controller.GetSeeker().OnMachineChanged();
        AssertSucceeded (hr, L"OnMachineChanged");

        card.TryPeekIo (address, value);
        Assert::AreEqual ((Byte) (after & 0x80), (Byte) (value & 0x80), L"the current switches once live");
    }


    //  Settings changes the running config with the card. The keyframes from
    //  before the change load.
    TEST_METHOD (KeyframesFromBeforeASettingsChangeLoad)
    {
        TestMachine          machine    ("Apple2e", [] (MachineConfig & config) { EnableDevice (config, kpszSuperSerialCardDevice); });
        ReverseController    controller (machine);
        SuperSerialCard    & card       = *machine.GetRefs().superSerialCard;
        SscSwitches          switches   = card.GetSwitches();
        ReverseResult        result;
        HRESULT              hr         = S_OK;
        bool                 found      = false;



        PreparePoller (machine, (Word) (SuperSerialCard::kSlotIoBase + card.GetSlot() * SuperSerialCard::kSlotIoStride + SuperSerialCard::kDipSwitch1Offset));

        hr = controller.Start (ReverseSessionRig::MakeSettings (1));
        AssertSucceeded (hr, L"Start");

        RecordSession (machine, false);

        switches.SetOn (SscBank::Sw1, 1, !switches.IsOn (SscBank::Sw1, 1));

        found = machine.GetConfig().SetSerialDevice (card.GetSlot(), kpszSerialLoopback, "");
        Assert::IsTrue (found, L"SetSerialDevice");

        found = machine.GetConfig().SetSerialCardSwitches (card.GetSlot(), switches.GetBankText (SscBank::Sw1), switches.GetBankText (SscBank::Sw2));
        Assert::IsTrue (found, L"SetSerialCardSwitches");

        hr = machine.GetConnectors().ConnectSerialPort (card.GetSlot(), kpszSerialLoopback);
        AssertSucceeded (hr, L"ConnectSerialPort");

        machine.GetConnectors().SetSerialCardSwitches (card.GetSlot(), switches);

        RecordSession (machine, false);

        hr = controller.GetSeeker().SeekToPosition (controller.GetSeeker().GetOldestPosition(), result);
        AssertSucceeded (hr, L"SeekToPosition");
        Assert::AreEqual<uint64_t> (controller.GetSeeker().GetOldestPosition(), result.position);

        hr = controller.GetSeeker().SeekToCycle (UINT64_MAX, result);
        AssertSucceeded (hr, L"SeekToCycle live");
        Assert::IsFalse (controller.GetSpan().IsInHistory());
    }


private:

    using HostChange = std::function<void (size_t slice)>;


    static void EnableDevice (MachineConfig & config, const char * device)
    {
        for (SlotConfig & slot : config.slots)
        {
            slot.enabled = slot.enabled || slot.device == device;
        }
    }


    //  A loop that reads an address and stores the bytes in a page of memory.
    static void PreparePoller (TestMachine & machine, Word address)
    {
        const Byte  kLoop[] =
        {
            0x78,                                               // 0800  SEI
            0xA2, 0x00,                                         // 0801  LDX #$00
            0xAD, (Byte) address, (Byte) (address >> 8),        // 0803  LDA address
            0x9D, 0x00, 0x03,                                   // 0806  STA $0300,X
            0xE8,                                               // 0809  INX
            0x4C, 0x03, 0x08,                                   // 080A  JMP $0803
        };
        size_t  i = 0;



        machine.PowerCycle();

        for (i = 0; i < sizeof (kLoop); i++)
        {
            machine.GetMemoryBus().WriteByte (static_cast<Word> (s_kSerialProgram + i), kLoop[i]);
        }

        machine.GetCpu()->SetPC (s_kSerialProgram);
    }


    //  Runs a session with `change` called before each slice, then seeks to
    //  every sample and to the live end. Each must match the live machine.
    static void CheckReplaysAcross (TestMachine & machine, const HostChange & change)
    {
        ReverseController    controller (machine);
        std::vector<Sample>  samples;
        Sample               last;
        ReverseResult        result;
        HRESULT              hr         = S_OK;
        size_t               count      = 0;
        size_t               i          = 0;



        hr = controller.Start (ReverseSessionRig::MakeSettings (1));
        AssertSucceeded (hr, L"Start");

        samples = RecordSession (machine, false, change);
        last    = TakeSample (machine);
        count   = samples.size();

        for (i = 0; i < count; i++)
        {
            const Sample  & sample = samples[(i * s_kSerialShuffle) % count];

            hr = controller.GetSeeker().SeekToCycle (sample.cycle, result);
            AssertSucceeded (hr, L"SeekToCycle");

            Assert::AreEqual<uint64_t> (sample.position, result.position, L"the seek arrives at the sample");
            CheckState (sample.state, ReverseSessionRig::Save (machine), sample.position);
        }

        hr = controller.GetSeeker().SeekToCycle (UINT64_MAX, result);
        AssertSucceeded (hr, L"SeekToCycle live");

        CheckState (last.state, ReverseSessionRig::Save (machine), last.position);
        Assert::IsFalse (controller.GetSpan().IsInHistory(), L"at the live end the machine is live again");
    }


    //  Port 1 at 9600 baud, eight bits and DTR on; the loop sends X each
    //  time the transmitter is empty, counting up.
    static void PrepareSender (TestMachine & machine)
    {
        static constexpr Byte  kLoop[] =
        {
            0x78,                   // 0800  SEI
            0xA2, 0x00,             // 0801  LDX #$00
            0xA9, 0x0B,             // 0803  LDA #$0B
            0x8D, 0x9A, 0xC0,       // 0805  STA $C09A    command: DTR on, receive IRQ off
            0xA9, 0x1E,             // 0808  LDA #$1E
            0x8D, 0x9B, 0xC0,       // 080A  STA $C09B    control: 9600 baud, 8 bits
            0xAD, 0x99, 0xC0,       // 080D  LDA $C099    status
            0x29, 0x10,             // 0810  AND #$10     transmitter empty
            0xF0, 0xF9,             // 0812  BEQ $080D
            0x8E, 0x98, 0xC0,       // 0814  STX $C098    send X
            0xE8,                   // 0817  INX
            0x4C, 0x0D, 0x08,       // 0818  JMP $080D
        };
        size_t  i = 0;



        machine.PowerCycle();

        for (i = 0; i < sizeof (kLoop); i++)
        {
            machine.GetMemoryBus().WriteByte (static_cast<Word> (s_kSerialProgram + i), kLoop[i]);
        }

        machine.GetCpu()->SetPC (s_kSerialProgram);
    }


    //  Port 1 set to 9600 baud, eight bits, DTR on and its receive interrupt
    //  off; the loop then stores each byte it receives at $0300,X.
    static void PrepareReceiver (TestMachine & machine)
    {
        static constexpr Byte  kLoop[] =
        {
            0x78,                   // 0800  SEI
            0xA2, 0x00,             // 0801  LDX #$00
            0xA9, 0x0B,             // 0803  LDA #$0B
            0x8D, 0x9A, 0xC0,       // 0805  STA $C09A    command: DTR on, receive IRQ off
            0xA9, 0x1E,             // 0808  LDA #$1E
            0x8D, 0x9B, 0xC0,       // 080A  STA $C09B    control: 9600 baud, 8 bits
            0xAD, 0x99, 0xC0,       // 080D  LDA $C099    status
            0x29, 0x08,             // 0810  AND #$08     receiver full
            0xF0, 0xF9,             // 0812  BEQ $080D
            0xAD, 0x98, 0xC0,       // 0814  LDA $C098    data
            0x9D, 0x00, 0x03,       // 0817  STA $0300,X
            0xE8,                   // 081A  INX
            0x4C, 0x0D, 0x08,       // 081B  JMP $080D
        };
        size_t  i = 0;



        machine.PowerCycle();

        for (i = 0; i < sizeof (kLoop); i++)
        {
            machine.GetMemoryBus().WriteByte (static_cast<Word> (s_kSerialProgram + i), kLoop[i]);
        }

        machine.GetCpu()->SetPC (s_kSerialProgram);
    }


    //  The same port and settings; the loop sends X, waits for the byte to
    //  come back through the plug and stores it at $0300,X.
    static void PrepareLoopback (TestMachine & machine)
    {
        static constexpr Byte  kLoop[] =
        {
            0x78,                   // 0800  SEI
            0xA2, 0x00,             // 0801  LDX #$00
            0xA9, 0x0B,             // 0803  LDA #$0B
            0x8D, 0x9A, 0xC0,       // 0805  STA $C09A    command: DTR on, receive IRQ off
            0xA9, 0x1E,             // 0808  LDA #$1E
            0x8D, 0x9B, 0xC0,       // 080A  STA $C09B    control: 9600 baud, 8 bits
            0xAD, 0x99, 0xC0,       // 080D  LDA $C099    status
            0x29, 0x10,             // 0810  AND #$10     transmitter empty
            0xF0, 0xF9,             // 0812  BEQ $080D
            0x8E, 0x98, 0xC0,       // 0814  STX $C098    send X
            0xAD, 0x99, 0xC0,       // 0817  LDA $C099
            0x29, 0x08,             // 081A  AND #$08     receiver full
            0xF0, 0xF9,             // 081C  BEQ $0817
            0xAD, 0x98, 0xC0,       // 081E  LDA $C098
            0x9D, 0x00, 0x03,       // 0821  STA $0300,X
            0xE8,                   // 0824  INX
            0x4C, 0x0D, 0x08,       // 0825  JMP $080D
        };
        size_t  i = 0;



        machine.PowerCycle();

        for (i = 0; i < sizeof (kLoop); i++)
        {
            machine.GetMemoryBus().WriteByte (static_cast<Word> (s_kSerialProgram + i), kLoop[i]);
        }

        machine.GetCpu()->SetPC (s_kSerialProgram);
    }


    //  Every few slices, three bytes from the host at the start of a slice.
    static std::vector<Sample> RecordSession (TestMachine & machine, bool isFeeding, const HostChange & change = {})
    {
        std::vector<Sample>  samples;
        Byte                 bytes[3] = {};
        size_t               slice    = 0;



        for (slice = 0; slice < s_kSerialSlices; slice++)
        {
            if (slice % s_kSerialSampleEvery == 0)
            {
                samples.push_back (TakeSample (machine));
            }

            if (change)
            {
                change (slice);
            }

            if (isFeeding && slice % s_kSerialFeedEvery == s_kSerialFeedEvery - 1)
            {
                bytes[0] = static_cast<Byte> (slice);
                bytes[1] = static_cast<Byte> (slice + 1);
                bytes[2] = static_cast<Byte> (slice + 2);

                machine.GetRefs().serialChips[0]->EnqueueReceivedBytes (bytes, sizeof (bytes));
            }

            machine.GetRunner().RunCycles (s_kSerialSliceCycles);
        }

        return samples;
    }


    static Sample TakeSample (MachineHost & machine)
    {
        Sample  sample;



        sample.position = machine.GetRunner().GetPosition();
        sample.cycle    = machine.GetCpu()->GetTotalCycles();
        sample.state    = ReverseSessionRig::Save (machine);

        return sample;
    }


    static size_t CountRecords (MachineHost & machine, InputKind kind)
    {
        const InputJournal  & journal = machine.GetHostInput().GetJournal();
        size_t                count   = 0;
        size_t                i       = 0;



        for (i = journal.GetBeginIndex(); i < journal.GetEndIndex(); i++)
        {
            count += journal.GetRecord (i).kind == kind ? 1 : 0;
        }

        return count;
    }


    static void CheckState (const std::vector<Byte> & expected, const std::vector<Byte> & actual, uint64_t position)
    {
        size_t  size  = std::min (expected.size(), actual.size());
        size_t  first = 0;



        Assert::AreEqual (expected.size(), actual.size(), std::format (L"state size at position {}", position).c_str());

        while (first < size && expected[first] == actual[first])
        {
            first++;
        }

        Assert::AreEqual (size, first, std::format (L"the replayed state at position {} differs from live first at byte {}", position, first).c_str());
    }
};
