#include "Pch.h"

#include "Core/InterruptController.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Debugger/Events/ICommEventSink.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Devices/IAciaEndpoint.h"
#include "Devices/Scc8530.h"
#include "Devices/Serial/SerialLineFormat.h"
#include "Shell/HostInputGate.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Scc8530TestNs
{
    static constexpr Word           kBase       = 0xC038;
    static constexpr Word           kCommandB   = 0xC038;
    static constexpr Word           kCommandA   = 0xC039;
    static constexpr Word           kDataB      = 0xC03A;
    static constexpr Word           kDataA      = 0xC03B;
    static constexpr uint32_t       kCpuHz      = 1'022'727;
    static constexpr Scc8530Clocks  kClocks     = { 3'686'400, true, 4'000'000 };

    static constexpr Byte  kMode16   = 0x44;    // one stop bit, clock divided by 16
    static constexpr Byte  kMode32   = 0x84;
    static constexpr Byte  kRtxc     = 0x80;    // both directions on RTxC, its crystal on
    static constexpr Byte  kFromBrg  = 0xD0;    // both directions on the generator, the crystal on
    static constexpr Byte  kRxOn     = 0xC1;    // 8 bits, receiver on
    static constexpr Byte  kTxOn     = 0xEA;    // 8 bits, transmitter on, DTR and RTS on
    static constexpr Byte  kWordBits = 10;      // a start bit, eight data bits, and a stop bit





    ////////////////////////////////////////////////////////////////////////////
    //
    //  Recorder
    //
    //  The bytes, line changes, and serial log events a channel reports.
    //
    ////////////////////////////////////////////////////////////////////////////

    class Recorder : public IAciaEndpoint, public ICommEventSink
    {
    public:
        void  OnByteTransmitted     (Byte value) override                                      { sent.push_back (value); }
        void  OnModemControlChanged (bool dtrOn, bool rtsOn) override                          { dtr = dtrOn; rts = rtsOn; }
        void  OnBreakChanged        (bool isActive) override                                   { isBreak = isActive; }
        void  OnCommEvent           (const IoEvent & event, std::span<const Byte>) override    { events.push_back (event); }

        std::vector<Byte>     sent;
        std::vector<IoEvent>  events;
        bool                  dtr     = false;
        bool                  rts     = false;
        bool                  isBreak = false;
    };





    ////////////////////////////////////////////////////////////////////////////
    //
    //  Rig
    //
    //  A chip with a recorder on channel B, the IIgs's modem port, and an
    //  interrupt controller.
    //
    ////////////////////////////////////////////////////////////////////////////

    struct Rig
    {
        Rig()
        {
            HRESULT  hr = chip.AttachInterruptController (&interrupts);



            Assert::IsTrue (SUCCEEDED (hr), L"the interrupt source is registered");
            chip.SetCpuClockHz (kCpuHz);
            chip.GetChannelB().SetEndpoint (&line);
        }


        void  Set (Word command, int index, Byte value)
        {
            Select (command, index);
            chip.Write (command, value);
        }


        Byte  Get (Word command, int index)
        {
            Select (command, index);

            return chip.Read (command);
        }


        void  Select (Word command, int index)
        {
            chip.Write (command, (Byte) ((index & 7) | (index > 7 ? Scc8530Channel::kCommandPointHigh : 0)));
        }


        //  The registers a program sets for 8N1 with no interrupts.
        void  Open (Word command, Byte mode)
        {
            Set (command, 4,  mode);
            Set (command, 14, 0);
            Set (command, 11, kRtxc);
            Set (command, 1,  0);
            Set (command, 3,  kRxOn);
            Set (command, 5,  kTxOn);
        }


        void  Receive (std::initializer_list<Byte> bytes)
        {
            std::vector<Byte>  copy = bytes;



            chip.GetChannelB().EnqueueReceivedBytes (copy.data(), copy.size());
        }


        void  Run (int cycles)
        {
            for (int i = 0; i < cycles; i++)
            {
                chip.GetChannelA().Tick (1);
                chip.GetChannelB().Tick (1);
            }
        }


        int  GetCharacter() { return (int) std::ceil (chip.GetChannelB().GetTransmitCharacterCycles()); }


        //  Queues the bytes and runs until all of them have arrived.
        void  Land (std::initializer_list<Byte> bytes)
        {
            Receive (bytes);
            Run     (GetCharacter() * ((int) bytes.size() + 1));
        }


        Scc8530              chip { kBase, kClocks };
        InterruptController  interrupts;
        Recorder             line;
    };





    ////////////////////////////////////////////////////////////////////////////
    //
    //  HostLink
    //
    //  An attachment that brings input from the PC: its next poll passes the
    //  channel what the test set up, once.
    //
    ////////////////////////////////////////////////////////////////////////////

    class HostLink : public IAciaEndpoint
    {
    public:
        explicit HostLink (ISerialChannel & channel) : m_channel (channel) {}

        void  OnByteTransmitted (Byte) override                            {}
        void  OnFormatChanged   (const SerialLineFormat & format) override { formats.push_back (format); }
        bool  IsHostLink        () const override                          { return true; }

        bool  Poll (uint64_t cycles) override
        {
            bool  isBusy = isDue;



            polls.push_back (cycles);

            if (isDue)
            {
                m_channel.NoteHostConnection (true, "host:23");
                m_channel.ReceiveFromHost    (0x41, 0);
                m_channel.ReceiveFromHost    (0x42, ISerialChannel::kRxErrorFraming);
                m_channel.SetHostLines       (true, true, false);
                isDue = false;
            }

            return isBusy;
        }

        bool                           isDue = false;
        std::vector<uint64_t>          polls;
        std::vector<SerialLineFormat>  formats;

    private:
        ISerialChannel  & m_channel;
    };





    ////////////////////////////////////////////////////////////////////////////
    //
    //  Scc8530Tests
    //
    //  The 8530 as a program drives it, through its four addresses.
    //
    ////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Scc8530Tests)
    {
    public:
        TEST_METHOD (TheChip_OccupiesFourAddresses)
        {
            Rig  rig;



            Assert::AreEqual<Word> (kBase,  rig.chip.GetStart());
            Assert::AreEqual<Word> (kDataA, rig.chip.GetEnd());
        }


        TEST_METHOD (ASelectedRegister_IsUsedForOneAccess)
        {
            Rig  rig;



            rig.Set (kCommandB, 12, 0x5A);

            Assert::AreEqual<Byte> (0x5A, rig.Get (kCommandB, 12), L"the time constant's low byte");
            Assert::AreEqual<Byte> (rig.chip.GetChannelB().GetStatus(), rig.chip.Read (kCommandB), L"the next read is of register 0");
        }


        TEST_METHOD (EachChannel_HasASelectedRegister)
        {
            Rig  rig;



            rig.Set (kCommandA, 13, 0x11);
            rig.Set (kCommandB, 13, 0x22);
            rig.Select (kCommandA, 13);

            Assert::AreEqual<Byte> (rig.chip.GetChannelB().GetStatus(), rig.chip.Read (kCommandB), L"channel B has register 0 selected");
            Assert::AreEqual<Byte> (0x11, rig.chip.Read (kCommandA));
            Assert::AreEqual<Byte> (0x22, rig.Get (kCommandB, 13));
        }


        TEST_METHOD (ReadRegisters_HaveTheirAliases)
        {
            Rig  rig;



            rig.Set (kCommandB, 2,  0x81);
            rig.Set (kCommandB, 13, 0x33);
            rig.Set (kCommandB, 15, 0xFF);

            Assert::AreEqual (rig.Get (kCommandB, 0),  rig.Get (kCommandB, 4));
            Assert::AreEqual (rig.Get (kCommandB, 1),  rig.Get (kCommandB, 5));
            Assert::AreEqual (rig.Get (kCommandB, 2),  rig.Get (kCommandB, 6));
            Assert::AreEqual (rig.Get (kCommandB, 13), rig.Get (kCommandB, 9));
            Assert::AreEqual (rig.Get (kCommandB, 15), rig.Get (kCommandB, 11));
            Assert::AreEqual<Byte> (0xFA, rig.Get (kCommandB, 15), L"bits 0 and 2 read as 0");
        }


        TEST_METHOD (APeek_HasNoEffect)
        {
            Rig   rig;
            Byte  value = 0;



            rig.Open (kCommandB, kMode32);
            rig.Set  (kCommandB, 12, 0x77);
            rig.Land ({ 0x41, 0x42 });
            rig.Select (kCommandB, 12);

            Assert::IsTrue (rig.chip.TryPeekIo (kCommandB, value));
            Assert::AreEqual<Byte> (0x77, value, L"the selected register");
            Assert::AreEqual<Byte> (0x77, rig.chip.Read (kCommandB), L"the peek left it selected");

            Assert::IsTrue (rig.chip.TryPeekIo (kDataB, value));
            Assert::AreEqual<Byte> (0x41, value, L"the oldest byte");
            Assert::AreEqual<Byte> (0x41, rig.chip.Read (kDataB), L"the peek left it in the FIFO");
        }


        TEST_METHOD (EachClockSourceAndMode_HasItsRate)
        {
            struct Case
            {
                Byte    mode;
                Byte    clocks;
                Byte    generator;
                Word    constant;
                double  baud;
            };

            constexpr Case  kCases[] =
            {
                { 0x04, kRtxc,    0x00, 0,  3'686'400.0 },
                { 0x44, kRtxc,    0x00, 0,  230'400.0 },
                { 0x84, kRtxc,    0x00, 0,  115'200.0 },
                { 0xC4, kRtxc,    0x00, 0,  57'600.0 },
                { 0x44, kFromBrg, 0x01, 0,  57'600.0 },
                { 0x44, kFromBrg, 0x01, 4,  19'200.0 },
                { 0x44, kFromBrg, 0x01, 10, 9'600.0 },
                { 0x44, kFromBrg, 0x01, 94, 1'200.0 },
                { 0x44, kFromBrg, 0x03, 11, 4'000'000.0 / 26.0 / 16.0 },
                { 0x44, kFromBrg, 0x00, 10, 0.0 },      // the generator is off
                { 0x44, 0x00,     0x00, 0,  0.0 },      // the crystal is off
                { 0x44, 0xA8,     0x00, 0,  0.0 },      // TRxC, with nothing connected
                { 0x40, kRtxc,    0x00, 0,  0.0 },      // a synchronous mode
            };



            for (const Case & each : kCases)
            {
                Rig           rig;
                std::wstring  what = std::format (L"WR4 ${:02X}, WR11 ${:02X}, WR14 ${:02X}, constant {}", each.mode, each.clocks, each.generator, each.constant);

                rig.Set (kCommandB, 4,  each.mode);
                rig.Set (kCommandB, 11, each.clocks);
                rig.Set (kCommandB, 12, (Byte) each.constant);
                rig.Set (kCommandB, 13, (Byte) (each.constant >> 8));
                rig.Set (kCommandB, 14, each.generator);

                Assert::AreEqual (each.baud, rig.chip.GetChannelB().GetTransmitBaud(), 0.01, what.c_str());
                Assert::AreEqual (each.baud, rig.chip.GetChannelB().GetReceiveBaud(),  0.01, what.c_str());
            }
        }


        TEST_METHOD (ACharacter_TakesItsBitsAtTheRate)
        {
            struct Case
            {
                Byte             mode;
                Byte             word;
                double           bits;
                const wchar_t  * what;
            };

            constexpr Case  kCases[] =
            {
                { 0x44, 0xEA, 10.0, L"8 bits and 1 stop bit" },
                { 0x45, 0xEA, 11.0, L"8 bits, parity, and 1 stop bit" },
                { 0x4C, 0xEA, 11.0, L"8 bits and 2 stop bits" },
                { 0x48, 0xCA, 8.5,  L"6 bits and 1.5 stop bits" },
                { 0x44, 0xAA, 9.0,  L"7 bits and 1 stop bit" },
                { 0x44, 0x8A, 7.0,  L"5 bits and 1 stop bit" },
            };



            for (const Case & each : kCases)
            {
                Rig  rig;

                rig.Open (kCommandB, each.mode);
                rig.Set  (kCommandB, 5, each.word);

                Assert::AreEqual (each.bits * kCpuHz / 230'400.0, rig.chip.GetChannelB().GetTransmitCharacterCycles(), 0.001, each.what);
            }
        }


        TEST_METHOD (AByteSent_ArrivesOneCharacterTimeLater)
        {
            Rig  rig;
            int  character = 0;



            rig.Open (kCommandB, kMode32);
            character = rig.GetCharacter();

            rig.chip.Write (kDataB, 0x41);
            Assert::IsTrue ((rig.Get (kCommandB, 0) & Scc8530Channel::kRr0TxEmpty) != 0, L"the byte is in the shift register");
            Assert::IsTrue ((rig.Get (kCommandB, 1) & Scc8530Channel::kRr1AllSent) == 0, L"it isn't sent yet");

            rig.chip.Write (kDataB, 0x42);
            Assert::IsTrue ((rig.Get (kCommandB, 0) & Scc8530Channel::kRr0TxEmpty) == 0, L"the second byte waits in the buffer");

            rig.Run (character - 1);
            Assert::AreEqual ((size_t) 0, rig.line.sent.size());

            rig.Run (1);
            Assert::AreEqual ((size_t) 1, rig.line.sent.size());
            Assert::IsTrue ((rig.Get (kCommandB, 0) & Scc8530Channel::kRr0TxEmpty) != 0, L"the buffer is empty again");

            rig.Run (character);
            Assert::IsTrue (rig.line.sent == std::vector<Byte> { 0x41, 0x42 });
            Assert::IsTrue ((rig.Get (kCommandB, 1) & Scc8530Channel::kRr1AllSent) != 0);
        }


        TEST_METHOD (BytesSentBackToBack_DoNotDrift)
        {
            constexpr int  kCount   = 500;
            Rig            rig;
            int            cycles   = 0;
            int            written  = 0;
            double         expected = (double) kCount * kWordBits * kCpuHz / 230'400.0;



            rig.Open (kCommandB, kMode16);

            while (rig.line.sent.size() < kCount)
            {
                if (written < kCount && (rig.chip.GetChannelB().GetStatus() & Scc8530Channel::kRr0TxEmpty) != 0)
                {
                    rig.chip.Write (kDataB, (Byte) written);
                    written++;
                }

                rig.Run (1);
                cycles++;
            }

            Assert::AreEqual (expected, (double) cycles, 2.0);
        }


        TEST_METHOD (WithNoClock_NothingMoves)
        {
            Rig  rig;



            rig.Open (kCommandB, kMode16);
            rig.Set  (kCommandB, 11, 0);

            rig.chip.Write (kDataB, 0x41);
            rig.Receive ({ 0x42 });
            rig.Run (5'000);

            Assert::AreEqual ((size_t) 0, rig.line.sent.size());
            Assert::AreEqual ((size_t) 1, rig.chip.GetChannelB().GetQueuedReceiveCount());
            Assert::AreEqual (0.0, rig.chip.GetChannelB().GetTransmitCharacterCycles());

            rig.Set (kCommandB, 11, kRtxc);
            rig.Run (200);

            Assert::IsTrue (rig.line.sent == std::vector<Byte> { 0x41 }, L"the byte goes once there is a clock");
            Assert::AreEqual<Byte> (0x42, rig.chip.Read (kDataB));
        }


        TEST_METHOD (BytesReceived_ArriveOneCharacterTimeApart)
        {
            constexpr int      kCount   = 200;
            Rig                rig;
            int                cycles   = 0;
            std::vector<Byte>  bytes (kCount, 0x55);
            std::vector<int>   arrivals;
            double             expected = (kCount - 1.0) * kWordBits * kCpuHz / 230'400.0;



            rig.Open (kCommandB, kMode16);
            rig.chip.GetChannelB().EnqueueReceivedBytes (bytes.data(), bytes.size());

            while (arrivals.size() < kCount && cycles < 100'000)
            {
                rig.Run (1);
                cycles++;

                if (rig.chip.GetChannelB().HasUnreadByte())
                {
                    rig.chip.Read (kDataB);
                    arrivals.push_back (cycles);
                }
            }

            Assert::AreEqual ((size_t) kCount, arrivals.size());
            Assert::AreEqual (expected, (double) (arrivals.back() - arrivals.front()), 2.0);
        }


        TEST_METHOD (TheReceiver_HasThreeUnreadBytes)
        {
            Rig  rig;



            rig.Open (kCommandB, kMode16);
            rig.Land ({ 0x01, 0x02, 0x03 });

            for (Byte expected : { 0x01, 0x02, 0x03 })
            {
                Assert::IsTrue ((rig.Get (kCommandB, 0) & Scc8530Channel::kRr0RxAvailable) != 0);
                Assert::IsTrue ((rig.Get (kCommandB, 1) & Scc8530Channel::kRr1Overrun) == 0);
                Assert::AreEqual<Byte> (expected, rig.chip.Read (kDataB));
            }

            Assert::IsTrue ((rig.Get (kCommandB, 0) & Scc8530Channel::kRr0RxAvailable) == 0);
            Assert::AreEqual<Byte> (0x03, rig.chip.Read (kDataB), L"an empty FIFO returns the last byte");
        }


        TEST_METHOD (AFourthUnreadByte_ReplacesTheThirdAndIsAnOverrun)
        {
            Rig  rig;



            rig.Open (kCommandB, kMode16);
            rig.Land ({ 0x01, 0x02, 0x03, 0x04 });

            Assert::IsTrue ((rig.Get (kCommandB, 1) & Scc8530Channel::kRr1Overrun) == 0, L"the first byte has no error");
            Assert::AreEqual<Byte> (0x01, rig.chip.Read (kDataB));
            Assert::IsTrue ((rig.Get (kCommandB, 1) & Scc8530Channel::kRr1Overrun) == 0, L"nor has the second");
            Assert::AreEqual<Byte> (0x02, rig.chip.Read (kDataB));
            Assert::IsTrue ((rig.Get (kCommandB, 1) & Scc8530Channel::kRr1Overrun) != 0, L"the overrun is with the byte that replaced the third");
            Assert::AreEqual<Byte> (0x04, rig.chip.Read (kDataB));
            Assert::IsTrue ((rig.Get (kCommandB, 1) & Scc8530Channel::kRr1Overrun) != 0, L"it latches when that byte is read");

            rig.Land ({ 0x05 });
            Assert::AreEqual<Byte> (0x05, rig.chip.Read (kDataB), L"later bytes arrive");
            Assert::IsTrue ((rig.Get (kCommandB, 1) & Scc8530Channel::kRr1Overrun) != 0);

            rig.chip.Write (kCommandB, Scc8530Channel::kCommandErrorReset);
            Assert::IsTrue ((rig.Get (kCommandB, 1) & Scc8530Channel::kRr1Overrun) == 0, L"until the error reset command");
        }


        TEST_METHOD (WithSpecialConditionInterrupts_AnOverrunByteStaysUntilTheErrorReset)
        {
            Rig  rig;



            rig.Open (kCommandB, kMode16);
            rig.Set  (kCommandB, 1, Scc8530Channel::kWr1RxIntSpecial);
            rig.Set  (kCommandB, 9, Scc8530::kWr9MasterEnable);
            rig.Land ({ 0x01, 0x02, 0x03 });
            Assert::IsFalse (rig.chip.IsInterrupting(), L"a byte alone isn't a special condition");

            rig.Land ({ 0x04 });
            rig.chip.Read (kDataB);
            rig.chip.Read (kDataB);
            Assert::IsFalse (rig.chip.IsInterrupting(), L"the overrun byte isn't read yet");

            Assert::AreEqual<Byte> (0x04, rig.chip.Read (kDataB));
            Assert::IsTrue (rig.chip.IsInterrupting());
            Assert::AreEqual<Byte> (0x04, rig.chip.Read (kDataB));
            Assert::IsTrue (rig.chip.GetChannelB().HasUnreadByte());

            rig.chip.Write (kCommandB, Scc8530Channel::kCommandErrorReset);
            Assert::IsFalse (rig.chip.GetChannelB().HasUnreadByte());
            Assert::IsFalse (rig.chip.IsInterrupting());
        }


        TEST_METHOD (WithSpecialConditionInterrupts_AnErrorResetBeforeTheReadLosesTheByte)
        {
            Rig  rig;



            rig.Open (kCommandB, kMode16);
            rig.Set  (kCommandB, 1, Scc8530Channel::kWr1RxIntSpecial);
            rig.Land ({ 0x01, 0x02, 0x03, 0x04 });
            rig.chip.Read (kDataB);
            rig.chip.Read (kDataB);
            Assert::IsTrue (rig.chip.GetChannelB().HasUnreadByte());

            rig.chip.Write (kCommandB, Scc8530Channel::kCommandErrorReset);
            Assert::IsFalse (rig.chip.GetChannelB().HasUnreadByte());
        }


        TEST_METHOD (WithAnInterruptOnEveryByte_ALatchedOverrunDoesNotInterrupt)
        {
            Rig  rig;



            rig.Open (kCommandB, kMode16);
            rig.Set  (kCommandB, 1, Scc8530Channel::kWr1RxIntAll);
            rig.Set  (kCommandB, 9, Scc8530::kWr9MasterEnable);
            rig.Land ({ 0x01, 0x02, 0x03, 0x04 });

            for (size_t i = 0; i < Scc8530Channel::kFifoDepth; i++)
            {
                Assert::IsTrue (rig.chip.IsInterrupting());
                rig.chip.Read (kDataB);
            }

            Assert::IsTrue  ((rig.Get (kCommandB, 1) & Scc8530Channel::kRr1Overrun) != 0, L"the overrun is latched");
            Assert::IsFalse (rig.chip.IsInterrupting(), L"the FIFO is empty");
        }


        TEST_METHOD (AFirstCharacterInterrupt_ComesForAByteAlreadyReceived)
        {
            Rig  rig;



            rig.Open (kCommandB, kMode16);
            rig.Set  (kCommandB, 9, Scc8530::kWr9MasterEnable);
            rig.Land ({ 0x01 });
            Assert::IsFalse (rig.chip.IsInterrupting());

            rig.Set (kCommandB, 1, Scc8530Channel::kWr1RxIntFirst);
            Assert::IsTrue (rig.chip.IsInterrupting());
        }


        TEST_METHOD (AModemInputThatIsNotEnabled_IsCurrentWhileAnotherIsLatched)
        {
            Rig  rig;



            rig.Set (kCommandB, 15, Scc8530Channel::kRr0Cts);
            rig.chip.GetChannelB().SetModemInputs (false, true, true);
            rig.Run (1);
            rig.chip.GetChannelB().SetModemInputs (true, true, false);
            rig.Run (1);

            Assert::IsTrue ((rig.Get (kCommandB, 0) & Scc8530Channel::kRr0Cts) == 0, L"CTS is latched");
            Assert::IsTrue ((rig.Get (kCommandB, 0) & Scc8530Channel::kRr0Dcd) == 0, L"DCD is the input's");
        }


        TEST_METHOD (AReceiveInterrupt_IsOnWhileAByteIsUnread)
        {
            Rig  rig;



            rig.Open (kCommandB, kMode16);
            rig.Set  (kCommandB, 1, Scc8530Channel::kWr1RxIntAll);
            rig.Land ({ 0x01, 0x02 });

            Assert::IsFalse (rig.interrupts.IsAnyAsserted(), L"the master enable is off");
            Assert::AreEqual<Byte> (Scc8530::kRr3Rx, rig.Get (kCommandA, 3), L"it is pending in read register 3");
            Assert::AreEqual<Byte> (0, rig.Get (kCommandB, 3), L"which only channel A has");

            rig.Set (kCommandB, 9, Scc8530::kWr9MasterEnable);
            Assert::IsTrue (rig.interrupts.IsAnyAsserted());

            rig.chip.Read (kDataB);
            Assert::IsTrue (rig.interrupts.IsAnyAsserted(), L"a second byte is unread");

            rig.chip.Read (kDataB);
            Assert::IsFalse (rig.interrupts.IsAnyAsserted());
        }


        TEST_METHOD (AFirstCharacterInterrupt_NeedsACommandToRepeat)
        {
            Rig  rig;



            rig.Open (kCommandB, kMode16);
            rig.Set  (kCommandB, 1, Scc8530Channel::kWr1RxIntFirst);
            rig.Set  (kCommandB, 9, Scc8530::kWr9MasterEnable);

            rig.Land ({ 0x01 });
            Assert::IsTrue (rig.chip.IsInterrupting());
            rig.chip.Read (kDataB);
            Assert::IsFalse (rig.chip.IsInterrupting());

            rig.Land ({ 0x02 });
            Assert::IsFalse (rig.chip.IsInterrupting(), L"the second byte doesn't interrupt");
            rig.chip.Read (kDataB);

            rig.chip.Write (kCommandB, Scc8530Channel::kCommandNextRxInt);
            rig.Land ({ 0x03 });
            Assert::IsTrue (rig.chip.IsInterrupting());
        }


        TEST_METHOD (ATransmitInterrupt_ComesWhenTheBufferEmpties)
        {
            Rig  rig;



            rig.Open (kCommandB, kMode16);
            rig.Set  (kCommandB, 1, Scc8530Channel::kWr1TxInt);
            rig.Set  (kCommandB, 9, Scc8530::kWr9MasterEnable);
            Assert::IsFalse (rig.chip.IsInterrupting(), L"the buffer was empty already");

            rig.chip.Write (kDataB, 0x41);
            Assert::IsTrue (rig.chip.IsInterrupting(), L"the byte moved into the shift register");

            rig.chip.Write (kDataB, 0x42);
            Assert::IsFalse (rig.chip.IsInterrupting(), L"the buffer is full");

            rig.Run (rig.GetCharacter());
            Assert::IsTrue (rig.chip.IsInterrupting());

            rig.chip.Write (kCommandB, Scc8530Channel::kCommandResetTxInt);
            Assert::IsFalse (rig.chip.IsInterrupting());
        }


        TEST_METHOD (AnEnabledModemInput_LatchesUntilItsReset)
        {
            Rig  rig;



            rig.Open (kCommandB, kMode16);
            rig.Set  (kCommandB, 15, Scc8530Channel::kRr0Cts);
            rig.Set  (kCommandB, 1,  Scc8530Channel::kWr1ExternalInt);
            rig.Set  (kCommandB, 9,  Scc8530::kWr9MasterEnable);

            rig.chip.GetChannelB().SetModemInputs (true, true, false);
            rig.Run (1);
            Assert::IsFalse (rig.chip.IsInterrupting(), L"DCD isn't enabled");
            Assert::IsTrue ((rig.Get (kCommandB, 0) & Scc8530Channel::kRr0Dcd) == 0);

            rig.chip.GetChannelB().SetModemInputs (false, true, false);
            rig.Run (1);
            Assert::IsTrue (rig.chip.IsInterrupting());

            rig.chip.GetChannelB().SetModemInputs (true, true, false);
            rig.Run (1);
            Assert::IsTrue ((rig.Get (kCommandB, 0) & Scc8530Channel::kRr0Cts) == 0, L"the bit is latched");

            rig.chip.Write (kCommandB, Scc8530Channel::kCommandResetExternal);
            Assert::IsTrue ((rig.Get (kCommandB, 0) & Scc8530Channel::kRr0Cts) != 0, L"the input as it is now");
            Assert::IsTrue (rig.chip.IsInterrupting(), L"which is another change");

            rig.chip.Write (kCommandB, Scc8530Channel::kCommandResetExternal);
            Assert::IsFalse (rig.chip.IsInterrupting());
        }


        TEST_METHOD (TheVector_HasTheHighestInterruptOnChannelB)
        {
            Rig  rig;



            rig.Set (kCommandA, 2, 0x00);
            Assert::AreEqual<Byte> (0x06, rig.Get (kCommandB, 2), L"none is pending");

            rig.Open (kCommandB, kMode16);
            rig.Set  (kCommandB, 1, Scc8530Channel::kWr1RxIntAll | Scc8530Channel::kWr1TxInt);
            rig.chip.Write (kDataB, 0x41);
            Assert::AreEqual<Byte> (0x00, rig.Get (kCommandB, 2), L"channel B's transmitter");

            rig.Land ({ 0x01 });
            Assert::AreEqual<Byte> (0x04, rig.Get (kCommandB, 2), L"channel B's receiver");

            rig.Open (kCommandA, kMode16);
            rig.Set  (kCommandA, 1, Scc8530Channel::kWr1TxInt);
            rig.chip.Write (kDataA, 0x41);
            Assert::AreEqual<Byte> (0x08, rig.Get (kCommandB, 2), L"channel A's transmitter");
            Assert::AreEqual<Byte> (0x00, rig.Get (kCommandA, 2), L"channel A has the vector as written");

            rig.Set (kCommandA, 9, Scc8530::kWr9StatusHigh);
            Assert::AreEqual<Byte> (0x10, rig.Get (kCommandB, 2), L"in the high bits");
        }


        TEST_METHOD (AChannelReset_LeavesTheOtherChannel)
        {
            Rig  rig;



            rig.Open (kCommandA, kMode16);
            rig.Open (kCommandB, kMode16);
            rig.Land ({ 0x01 });
            rig.Set  (kCommandA, 9, Scc8530::kWr9ResetB);

            Assert::IsFalse (rig.chip.GetChannelB().HasUnreadByte());
            Assert::IsFalse (rig.line.dtr, L"DTR goes off");
            Assert::IsFalse (rig.line.rts);
            Assert::AreEqual (230'400.0, rig.chip.GetChannelB().GetTransmitBaud(), 0.01, L"the clocks stay as set");
            Assert::IsTrue  (rig.chip.GetChannelA().IsDtrOn());

            rig.chip.Write (kDataB, 0x41);
            rig.Run (1'000);
            Assert::AreEqual ((size_t) 0, rig.line.sent.size(), L"the transmitter is off");
        }


        TEST_METHOD (AHardwareReset_ResetsBothChannels)
        {
            Rig  rig;



            rig.Open (kCommandA, kMode16);
            rig.Open (kCommandB, kMode16);
            rig.Set  (kCommandB, 2, 0x55);
            rig.Set  (kCommandB, 9, Scc8530::kWr9ResetHardware);

            Assert::IsFalse (rig.chip.GetChannelA().IsDtrOn());
            Assert::IsFalse (rig.chip.GetChannelB().IsDtrOn());
            Assert::AreEqual (0.0, rig.chip.GetChannelB().GetTransmitBaud(), L"the crystal is off");
            Assert::AreEqual<Byte> (0, rig.Get (kCommandA, 2));
            Assert::AreEqual<Byte> (Scc8530Channel::kWr15ResetValue, rig.Get (kCommandB, 15));
        }


        TEST_METHOD (LocalLoopback_ReceivesWhatIsSent)
        {
            Rig  rig;



            rig.Open (kCommandB, kMode16);
            rig.Set  (kCommandB, 14, Scc8530Channel::kWr14Loopback);
            rig.Receive ({ 0x99 });
            rig.chip.Write (kDataB, 0x41);
            rig.Run (500);

            Assert::AreEqual<Byte> (0x41, rig.chip.Read (kDataB));
            Assert::AreEqual ((size_t) 1, rig.chip.GetChannelB().GetQueuedReceiveCount(), L"the line isn't connected to the receiver");
        }


        TEST_METHOD (AutoEnables_GateBothDirections)
        {
            Rig  rig;



            rig.Open (kCommandB, kMode16);
            rig.Set  (kCommandB, 3, kRxOn | Scc8530Channel::kWr3AutoEnables);
            rig.chip.GetChannelB().SetModemInputs (false, true, false);
            rig.Run (1);

            rig.chip.Write (kDataB, 0x41);
            rig.Receive ({ 0x42 });
            rig.Run (500);
            Assert::AreEqual ((size_t) 0, rig.line.sent.size(), L"CTS is off");
            Assert::IsFalse (rig.chip.GetChannelB().HasUnreadByte(), L"DCD is off");

            rig.chip.GetChannelB().SetModemInputs (true, true, true);
            rig.Run (500);
            Assert::AreEqual ((size_t) 1, rig.line.sent.size());
            Assert::AreEqual<Byte> (0x42, rig.chip.Read (kDataB));
        }


        TEST_METHOD (AShortWord_HasItsParityBitAndOnesAboveIt)
        {
            Rig  rig;



            rig.Open (kCommandB, 0x47);                             // even parity
            rig.Set  (kCommandB, 3, 0x41);                          // 7 bits
            rig.Land ({ 0x41, 0x43 });

            Assert::AreEqual<Byte> (0x41, rig.chip.Read (kDataB), L"two ones, so the parity bit is 0");
            Assert::AreEqual<Byte> (0xC3, rig.chip.Read (kDataB), L"three ones, so it is 1");

            rig.Set  (kCommandB, 4, kMode16);
            rig.Land ({ 0x41 });
            Assert::AreEqual<Byte> (0xC1, rig.chip.Read (kDataB), L"with no parity the bit is a 1");
        }


        TEST_METHOD (TheLines_ArePassedToTheAttachment)
        {
            Rig  rig;



            rig.Open (kCommandB, kMode16);
            Assert::IsTrue (rig.line.dtr);
            Assert::IsTrue (rig.line.rts);

            rig.Set (kCommandB, 5, kTxOn | Scc8530Channel::kWr5Break);
            Assert::IsTrue (rig.line.isBreak);

            rig.Set (kCommandB, 5, 0x68);
            Assert::IsFalse (rig.line.dtr);
            Assert::IsFalse (rig.line.rts);
            Assert::IsFalse (rig.line.isBreak);
        }


        TEST_METHOD (AMutedChannel_FinishesItsBytesWithoutTheAttachment)
        {
            Rig  rig;



            rig.Open (kCommandB, kMode16);
            rig.chip.GetChannelB().SetOutputMuted (true);
            rig.chip.Write (kDataB, 0x41);
            rig.Run (500);

            Assert::AreEqual ((size_t) 0, rig.line.sent.size());
            Assert::IsTrue ((rig.Get (kCommandB, 1) & Scc8530Channel::kRr1AllSent) != 0);
        }


        TEST_METHOD (SerialLogEvents_HaveTheRate)
        {
            Rig  rig;



            rig.chip.GetChannelB().SetCommPort (ISerialChannel::kCommPortBuiltIn | 2);
            rig.Open (kCommandB, kMode16);
            rig.chip.GetChannelB().SetCommEventSink (&rig.line);
            rig.chip.Write (kDataB, 0x41);

            Assert::IsFalse (rig.line.events.empty());
            Assert::IsTrue  (rig.line.events[0].kind == IoEventKind::SerialSent);
            Assert::AreEqual<uint32_t> (230'400, rig.line.events[0].baud);
            Assert::AreEqual<Byte> (0x41, rig.line.events[0].value);
            Assert::AreEqual<Byte> (ISerialChannel::kCommPortBuiltIn | 2, rig.line.events[0].chip);
        }


        TEST_METHOD (AStateSavedMidByte_ContinuesTheSame)
        {
            Rig          rig;
            Rig          copy;
            HRESULT      hr = S_OK;
            StateWriter  writer;



            rig.Open (kCommandB, kMode16);
            rig.Set  (kCommandB, 9, Scc8530::kWr9MasterEnable);
            rig.Set  (kCommandB, 1, Scc8530Channel::kWr1RxIntAll);
            rig.Land ({ 0x01 });
            rig.chip.Write (kDataB, 0x41);
            rig.chip.Write (kDataB, 0x42);
            rig.Receive ({ 0x02, 0x03 });
            rig.Run (20);
            rig.Select (kCommandB, 12);
            rig.line.sent.clear();

            hr = rig.chip.SaveState (writer);
            Assert::IsTrue (SUCCEEDED (hr));

            {
                StateReader  reader (writer.GetBytes());

                hr = copy.chip.LoadState (reader);
                Assert::IsTrue (SUCCEEDED (hr));
            }

            Assert::IsTrue (copy.chip.IsInterrupting());
            Assert::AreEqual (rig.chip.Read (kCommandB), copy.chip.Read (kCommandB), L"the selected register");

            for (int i = 0; i < 300; i++)
            {
                rig.Run (1);
                copy.Run (1);

                Assert::IsTrue   (rig.line.sent == copy.line.sent);
                Assert::AreEqual (rig.chip.GetChannelB().GetStatus(), copy.chip.GetChannelB().GetStatus());
            }

            Assert::IsTrue (copy.line.sent == std::vector<Byte> { 0x41, 0x42 });

            for (Byte expected : { 0x01, 0x02, 0x03 })
            {
                Assert::AreEqual<Byte> (expected, copy.chip.Read (kDataB));
            }
        }


        TEST_METHOD (JournaledBytes_ArriveAtTheSameCyclesInAReplay)
        {
            constexpr uint16_t  kPort     = 1;
            constexpr int       kCycles   = 400;
            constexpr int       kHostByte = 100;
            Rig                 live;
            Rig                 replay;
            InputJournal        journal;
            uint64_t            cycle     = 0;
            size_t              next      = 0;
            std::vector<int>    liveArrivals;
            std::vector<int>    replayArrivals;



            journal.SetOn (true);
            journal.SetCycleSource (&cycle);
            live.Open   (kCommandB, kMode16);
            replay.Open (kCommandB, kMode16);
            live.chip.GetChannelB().SetInputJournal   (&journal, kPort);
            replay.chip.GetChannelB().SetInputJournal (nullptr,  kPort);

            for (int i = 0; i < kCycles; i++)
            {
                if (i == kHostByte)
                {
                    live.Receive ({ 0x41, 0x42 });
                }

                cycle = i + 1;
                live.Run (1);

                if (live.chip.GetChannelB().HasUnreadByte())
                {
                    live.chip.Read (kDataB);
                    liveArrivals.push_back (i);
                }
            }

            for (int i = 0; i < kCycles; i++)
            {
                while (next < journal.GetEndIndex() && journal.GetRecord (next).cycle == (uint64_t) i)
                {
                    Assert::IsTrue (replay.chip.GetChannelB().ApplyInput (journal.GetRecord (next)));
                    next++;
                }

                replay.Run (1);

                if (replay.chip.GetChannelB().HasUnreadByte())
                {
                    replay.chip.Read (kDataB);
                    replayArrivals.push_back (i);
                }
            }

            Assert::AreEqual ((size_t) 2, liveArrivals.size());
            Assert::IsTrue (liveArrivals == replayArrivals);
        }


        TEST_METHOD (HostBytes_WaitWhileTheInputGateIsHeld)
        {
            Rig            rig;
            HostInputGate  gate;



            rig.Open (kCommandB, kMode16);
            rig.chip.GetChannelB().SetHostInputGate (&gate);
            gate.Hold();
            rig.Land ({ 0x41 });
            Assert::IsFalse (rig.chip.GetChannelB().HasUnreadByte());

            gate.Release();
            rig.Run (200);
            Assert::IsTrue (rig.chip.GetChannelB().HasUnreadByte());
        }


        TEST_METHOD (AHostLinksInput_IsJournaled_AndTheSameInAReplay)
        {
            constexpr uint16_t  kPort   = 1;
            constexpr int       kCycles = 400;
            Rig                 live;
            Rig                 replay;
            HostLink            link (live.chip.GetChannelB());
            InputJournal        journal;
            HostInputGate       gate;
            uint64_t            cycle   = 0;



            journal.SetOn (true);
            journal.SetCycleSource (&cycle);
            live.Open   (kCommandB, kMode16);
            replay.Open (kCommandB, kMode16);
            live.chip.GetChannelB().SetInputJournal   (&journal, kPort);
            replay.chip.GetChannelB().SetInputJournal (nullptr, kPort);
            replay.chip.GetChannelB().SetHostInputGate (&gate);
            gate.Hold();
            live.chip.GetChannelB().SetEndpoint (&link);

            link.isDue = true;
            cycle      = 1;
            live.Run (1);

            Assert::AreEqual<size_t> (4, journal.GetEndIndex() - journal.GetBeginIndex(), L"a connection, two bytes, and the lines");

            for (size_t i = 0; i < 4; i++)
            {
                Assert::IsTrue (replay.chip.GetChannelB().ApplyInput (journal.GetRecord (i)));
            }

            replay.Run (1);
            live.Run   (kCycles);
            replay.Run (kCycles);

            for (Rig * rig : { &live, &replay })
            {
                Assert::IsFalse (rig->chip.GetChannelB().IsDcdTrue());
                Assert::AreEqual<Byte> (0, rig->Get (kCommandB, 1) & Scc8530Channel::kRr1Framing);
                Assert::AreEqual<Byte> (0x41, rig->chip.Read (kDataB));
                Assert::AreEqual<Byte> (Scc8530Channel::kRr1Framing, rig->Get (kCommandB, 1) & Scc8530Channel::kRr1Framing);
                Assert::AreEqual<Byte> (0x42, rig->chip.Read (kDataB));
            }
        }


        TEST_METHOD (AHostLink_IsPolledAtAnInterval_AndNeverBehindLive)
        {
            Rig            rig;
            HostLink       link (rig.chip.GetChannelB());
            HostInputGate  gate;



            rig.chip.GetChannelB().SetHostInputGate (&gate);
            rig.chip.GetChannelB().SetEndpoint (&link);
            gate.Hold();
            rig.Run ((int) ISerialChannel::kIdlePollCycles * 2);
            Assert::AreEqual<size_t> (0, link.polls.size());

            gate.Release();
            rig.Run ((int) ISerialChannel::kActivePollCycles);
            Assert::AreEqual<size_t> (1, link.polls.size());

            rig.Run ((int) ISerialChannel::kIdlePollCycles * 2);
            Assert::AreEqual<size_t> (3, link.polls.size(), L"an idle link");
            Assert::AreEqual<uint64_t> (ISerialChannel::kIdlePollCycles, link.polls[2] - link.polls[1]);
        }


        TEST_METHOD (AHostLinksConnection_IsLoggedClosed_WhenTheLinkIsTakenOff)
        {
            Rig       rig;
            HostLink  link (rig.chip.GetChannelB());



            rig.chip.GetChannelB().SetEndpoint (&link);
            rig.chip.GetChannelB().SetCommEventSink (&rig.line);
            link.isDue = true;
            rig.Run (1);

            rig.chip.GetChannelB().SetEndpoint (nullptr);
            rig.line.events.clear();
            rig.Run (1);

            Assert::AreEqual<size_t> (1, rig.line.events.size());
            Assert::IsTrue (rig.line.events[0].kind == IoEventKind::SerialConnection);
            Assert::AreEqual<Byte> (0, rig.line.events[0].value);
        }


        TEST_METHOD (TheFormat_IsPassedToTheAttachment_AndAtEachChange)
        {
            constexpr Byte  kEvenTwoStops = 0x4F;       // even parity, two stop bits, clock divided by 16
            Rig             rig;
            HostLink        link (rig.chip.GetChannelB());



            rig.Open (kCommandB, kMode16);
            rig.chip.GetChannelB().SetEndpoint (&link);

            Assert::AreEqual<size_t> (1, link.formats.size());
            Assert::AreEqual (230'400.0, link.formats[0].baud);
            Assert::AreEqual (8, link.formats[0].wordBits);
            Assert::IsTrue (link.formats[0].parity   == SerialParity::None);
            Assert::IsTrue (link.formats[0].stopBits == SerialStopBits::One);

            rig.Set (kCommandB, 4, kMode16);
            Assert::AreEqual<size_t> (1, link.formats.size(), L"the same format");

            rig.Set (kCommandB, 4, kEvenTwoStops);
            Assert::AreEqual<size_t> (2, link.formats.size());
            Assert::IsTrue (link.formats[1].parity   == SerialParity::Even);
            Assert::IsTrue (link.formats[1].stopBits == SerialStopBits::Two);
        }


        TEST_METHOD (AChannelWithATitle_HasAPanel)
        {
            Rig                  rig;
            DiagnosticsSnapshot  snapshot;



            Assert::IsNull (rig.chip.GetChannelB().GetDiagnosticsProvider());

            rig.chip.GetChannelB().SetDiagnosticsName ("serial2", "Serial port 2");
            Assert::IsNotNull (rig.chip.GetChannelB().GetDiagnosticsProvider());

            rig.Open (kCommandB, kMode16);
            rig.chip.GetChannelB().GetDiagnosticsProvider()->GetDiagnostics (snapshot);

            Assert::IsTrue (std::ranges::any_of (snapshot.groups[0].rows, [] (const DiagnosticsRow & row) { return row.label == "Transmit baud" && row.value == "230400"; }));
        }
    };
}
