#include "Pch.h"

#include "Machines/Apple2/Common/MockingboardCard.h"
#include "Core/InterruptController.h"
#include "Core/ComponentRegistry.h"
#include "Core/MemoryBus.h"
#include "Core/MachineConfig.h"
#include "Core/Prng.h"
#include "ICpu.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;




namespace MockingboardCardTestNs
{
    // Slot 4 register bases.
    static constexpr Word    kVia1Base = 0xC400;
    static constexpr Word    kVia2Base = 0xC480;

    // AY control-line values written to ORB (RESET released, PB2 high).
    static constexpr Byte    kOrbInactive = 0x04;
    static constexpr Byte    kOrbLatch    = 0x07;
    static constexpr Byte    kOrbWrite    = 0x06;




    ////////////////////////////////////////////////////////////////////////////
    //
    //  MbTestCpu
    //
    ////////////////////////////////////////////////////////////////////////////

    class MbTestCpu : public ICpu
    {
    public:
        HRESULT     Reset         () override                     { return S_OK; }
        HRESULT     Step          (uint32_t & outCycles) override { outCycles = 0; return S_OK; }
        uint64_t    GetCycleCount() const override               { return 0; }

        void        SetInterruptLine (CpuInterruptKind kind, bool asserted) override
        {
            if (kind == CpuInterruptKind::kMaskable)
            {
                m_irqAsserted = asserted;
            }
        }

        void        AssertInterruptLineAt (CpuInterruptKind kind, uint64_t cycle) override
        {
            if (!m_irqAsserted || cycle < m_irqCycle)
            {
                m_irqCycle = cycle;
            }

            SetInterruptLine (kind, true);
        }

        void        ReleaseInterruptLineAt (CpuInterruptKind kind, uint64_t cycle) override
        {
            m_releaseCycle = cycle;

            SetInterruptLine (kind, false);
        }

        bool        IrqAsserted() const { return m_irqAsserted; }

        // The cycle of the last timed release, or 0 before the first.
        uint64_t    GetReleaseCycle() const { return m_releaseCycle; }

        // The earliest cycle of the last timed assertion, or 0 before the first.
        uint64_t    GetIrqCycle() const { return m_irqCycle; }

    private:
        bool        m_irqAsserted  = false;
        uint64_t    m_irqCycle     = 0;
        uint64_t    m_releaseCycle = 0;
    };




    ////////////////////////////////////////////////////////////////////////////
    //
    //  FakeCpuClock
    //
    //  The CPU's cycle counters, advanced one instruction at a time in the
    //  order MachineHost::StepOne uses: the bus access, the total, the tick.
    //  An access is on the last cycle of its instruction.
    //
    ////////////////////////////////////////////////////////////////////////////

    class FakeCpuClock
    {
    public:
        FakeCpuClock (MockingboardCard & card, uint64_t start) : m_card (card), m_busCycle (start), m_totalCycles (start)
        {
            m_card.SetCpuCycleSource (&m_busCycle, &m_totalCycles);
        }

        void    Run   (uint32_t cycles)
        {
            m_totalCycles += cycles;
            m_card.Tick (cycles);
        }

        Byte    Read  (Word address, uint32_t cycles)
        {
            Byte  value = 0;



            m_busCycle = m_totalCycles + cycles - 1;
            value      = m_card.Read (address);
            Run (cycles);

            return value;
        }

        void    Write (Word address, Byte value, uint32_t cycles)
        {
            m_busCycle = m_totalCycles + cycles - 1;
            m_card.Write (address, value);
            Run (cycles);
        }

        uint64_t  GetTotal() const { return m_totalCycles; }

        void    Zero  ()
        {
            m_busCycle    = 0;
            m_totalCycles = 0;
        }

    private:
        MockingboardCard  & m_card;
        uint64_t            m_busCycle    = 0;
        uint64_t            m_totalCycles = 0;
    };




    ////////////////////////////////////////////////////////////////////////////
    //
    //  MockingboardCardTests
    //
    //  The card as a whole: two VIA/PSG pairs behind one slot, and the
    //  interrupt path from timer to CPU.
    //
    //  The card is TWO independent channels, and that pairing is what these
    //  test -- each VIA drives its own PSG, so a card wiring both VIAs to one
    //  PSG produces mono output from stereo software and looks like a mixing
    //  bug.
    //
    //  The register handshake gets specific coverage: a PSG register is
    //  addressed and latched through VIA port operations rather than written
    //  directly, so the sequence matters and a reordering writes the right
    //  value to the wrong register.
    //
    //  The interrupt path is exercised end to end -- VIA timer to the shared
    //  controller to the CPU -- since that is how the card paces music, and
    //  each link works in isolation while the chain can still be broken.
    //
    ////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (MockingboardCardTests)
    {
    public:
        TEST_METHOD (ClaimsSlotIoPage)
        {
            MockingboardCard    card (4);



            Assert::AreEqual<Word> (0xC400, card.GetStart());
            Assert::AreEqual<Word> (0xC4FF, card.GetEnd());
        }


        TEST_METHOD (Address7SelectsSecondVia)
        {
            MockingboardCard    card (4);



            // Writing ORA on each VIA must land on independent chips.
            card.Write (kVia1Base + Via6522::kRegDdra, 0xFF);
            card.Write (kVia2Base + Via6522::kRegDdra, 0xFF);
            card.Write (kVia1Base + Via6522::kRegOra, 0x11);
            card.Write (kVia2Base + Via6522::kRegOra, 0x22);

            Assert::AreEqual<Byte> (0x11, card.GetVia (0).GetOra());
            Assert::AreEqual<Byte> (0x22, card.GetVia (1).GetOra());
        }


        TEST_METHOD (RegisterFileMirrorsEverySixteenBytes)
        {
            MockingboardCard    card (4);



            card.Write (kVia1Base + Via6522::kRegDdra, 0xFF);

            // $C401 and $C411 both address ORA on VIA #1.
            card.Write (0xC411, 0x77);
            Assert::AreEqual<Byte> (0x77, card.GetVia (0).GetOra());
        }


        TEST_METHOD (BusProtocolWritesPsgRegister)
        {
            MockingboardCard    card (4);



            InitAy (card, kVia1Base);
            WriteAy (card, kVia1Base, Ay8910::kRegAmpA, 0x0C);
            WriteAy (card, kVia1Base, Ay8910::kRegToneAFine, 0xAB);

            Assert::AreEqual<Byte> (0x0C, card.GetPsg (0).ReadRegister (Ay8910::kRegAmpA));
            Assert::AreEqual<Byte> (0xAB, card.GetPsg (0).ReadRegister (Ay8910::kRegToneAFine));
        }


        TEST_METHOD (SecondViaDrivesSecondPsg)
        {
            MockingboardCard    card (4);



            InitAy (card, kVia1Base);
            InitAy (card, kVia2Base);

            WriteAy (card, kVia2Base, Ay8910::kRegAmpB, 0x09);

            Assert::AreEqual<Byte> (0x00, card.GetPsg (0).ReadRegister (Ay8910::kRegAmpB),
                                    L"PSG #1 must be untouched by a PSG #2 write");
            Assert::AreEqual<Byte> (0x09, card.GetPsg (1).ReadRegister (Ay8910::kRegAmpB));
        }


        TEST_METHOD (ResetLineClearsPsg)
        {
            MockingboardCard    card (4);



            InitAy (card, kVia1Base);
            WriteAy (card, kVia1Base, Ay8910::kRegAmpA, 0x0F);
            Assert::AreEqual<Byte> (0x0F, card.GetPsg (0).ReadRegister (Ay8910::kRegAmpA));

            // Drive PB2 low (RESET active) via ORB.
            card.Write (kVia1Base + Via6522::kRegOrb, 0x00);

            Assert::AreEqual<Byte> (0x00, card.GetPsg (0).ReadRegister (Ay8910::kRegAmpA),
                                    L"Active-low RESET must clear the PSG registers");
        }


        TEST_METHOD (Timer1ContinuousDrivesSharedIrq)
        {
            MbTestCpu             cpu;
            HRESULT               hr = S_OK;
            InterruptController   ic (&cpu);
            MockingboardCard      card (4);



            hr = card.AttachInterruptController (&ic);
            Assert::AreEqual (S_OK, hr);

            // VIA #1: enable T1 IRQ, continuous mode, latch = 99.
            card.Write (kVia1Base + Via6522::kRegIer,
                        static_cast<Byte> (Via6522::kIerSetClear | Via6522::kIrqTimer1));
            card.Write (kVia1Base + Via6522::kRegAcr, Via6522::kAcrT1Continuous);
            card.Write (kVia1Base + Via6522::kRegT1CL, 0x63);
            card.Write (kVia1Base + Via6522::kRegT1CH, 0x00);

            card.Tick (100);
            Assert::IsTrue (cpu.IrqAsserted(),
                            L"Continuous Timer 1 must drive the shared IRQ line");

            // Reading T1C-L on VIA #1 clears the flag and de-asserts.
            card.Read (kVia1Base + Via6522::kRegT1CL);
            Assert::IsFalse (cpu.IrqAsserted());
        }


        TEST_METHOD (SecondViaTimerAlsoDrivesIrq)
        {
            MbTestCpu             cpu;
            HRESULT               hr = S_OK;
            InterruptController   ic (&cpu);
            MockingboardCard      card (4);



            hr = card.AttachInterruptController (&ic);
            Assert::AreEqual (S_OK, hr);

            card.Write (kVia2Base + Via6522::kRegIer,
                        static_cast<Byte> (Via6522::kIerSetClear | Via6522::kIrqTimer1));
            card.Write (kVia2Base + Via6522::kRegAcr, Via6522::kAcrT1Continuous);
            card.Write (kVia2Base + Via6522::kRegT1CL, 0x14);
            card.Write (kVia2Base + Via6522::kRegT1CH, 0x00);

            card.Tick (21);
            Assert::IsTrue (cpu.IrqAsserted(),
                            L"VIA #2's timer shares the same interrupt controller");
        }


        TEST_METHOD (ProgrammedToneProducesAudio)
        {
            uint32_t  i            = 0;
            float     peak         = 0.0f;
            float     buffer[2000] = {};



            MockingboardCard    card (4);



            InitAy (card, kVia1Base);

            // Tone A period ~0x01FF, tone A enabled in the mixer, full amp.
            WriteAy (card, kVia1Base, Ay8910::kRegToneAFine, 0xFF);
            WriteAy (card, kVia1Base, Ay8910::kRegToneACoarse, 0x01);
            WriteAy (card, kVia1Base, Ay8910::kRegMixer, 0x3E);
            WriteAy (card, kVia1Base, Ay8910::kRegAmpA, 0x0F);

            card.SetSampleRate (44100);
            card.GetAudioSource (0)->GeneratePCM (buffer, 2000);

            for (i = 0; i < 2000; i++)
            {
                float  mag = std::abs (buffer[i]);

                if (mag > peak)
                {
                    peak = mag;
                }
            }

            Assert::IsTrue (peak > 0.01f,
                            L"A programmed tone must reach the audio source output");
        }


        TEST_METHOD (FactoryPlacesCardInSlotIoSpace)
        {
            ComponentRegistry           registry;
            MemoryBus                   bus;
            DeviceConfig                config;
            unique_ptr<MemoryDevice>    device = nullptr;



            ComponentRegistry::RegisterBuiltinDevices (registry);
            Assert::IsTrue (registry.IsRegistered ("mockingboard"),
                            L"mockingboard must be a registered device type");

            config.type    = "mockingboard";
            config.slot    = 4;
            config.hasSlot = true;

            device = registry.Create ("mockingboard", config, bus);
            Assert::IsNotNull (device.get());
            Assert::AreEqual<Word> (0xC400, device->GetStart());
            Assert::AreEqual<Word> (0xC4FF, device->GetEnd());
        }


        ////////////////////////////////////////////////////////////////////////
        //
        //  TwoRegisteredTypesYieldTheTwoCardModels
        //
        //  The existing type name keeps meaning what it has always meant -- a
        //  profile or user override naming "mockingboard" gets the sound-only
        //  card, exactly as before the speech variant existed. The new type
        //  yields the sound+speech card. Both accept any slot, like every card
        //  in the registry.
        //
        ////////////////////////////////////////////////////////////////////////

        TEST_METHOD (TwoRegisteredTypesYieldTheTwoCardModels)
        {
            ComponentRegistry           registry;
            MemoryBus                   bus;
            DeviceConfig                config;
            unique_ptr<MemoryDevice>    device = nullptr;
            MockingboardCard *          card   = nullptr;



            ComponentRegistry::RegisterBuiltinDevices (registry);
            Assert::IsTrue (registry.IsRegistered ("mockingboard-c"),
                            L"mockingboard-c must be a registered device type");

            config.type    = "mockingboard";
            config.slot    = 4;
            config.hasSlot = true;

            device = registry.Create ("mockingboard", config, bus);
            card   = dynamic_cast<MockingboardCard *> (device.get());

            Assert::IsNotNull (card);
            Assert::IsTrue (MockingboardVariant::SoundOnly == card->GetVariant(),
                            L"The existing type name must keep yielding the sound-only card");
            Assert::IsNull (card->GetSpeech());

            config.type = "mockingboard-c";
            config.slot = 5;

            device = registry.Create ("mockingboard-c", config, bus);
            card   = dynamic_cast<MockingboardCard *> (device.get());

            Assert::IsNotNull (card);
            Assert::IsTrue (MockingboardVariant::SoundSpeech == card->GetVariant(),
                            L"The new type must yield the sound+speech card");
            Assert::IsNotNull (card->GetSpeech());
            Assert::AreEqual<Word> (0xC500, card->GetStart(),
                                    L"Either variant accepts any slot");
        }


        ////////////////////////////////////////////////////////////////////////
        //
        //  PageSweepMatchesMirrorModel
        //
        //  Pins the card's whole-page decode: every offset in $Cn00-$CnFF
        //  behaves as its canonical VIA register (bit 7 selects the VIA, the
        //  low four bits the register, A4-A6 undecoded) -- which is what the
        //  real board does, since its VIAs see neither A4, A5, nor A6.
        //
        //  This is the baseline a speech-equipped variant must be measured
        //  against: that variant adds a listener on part of the page, and this
        //  sweep is the proof the sound-only card never changes underneath it.
        //  The card is put in a quiet state first so no read in the sweep has
        //  a side effect that would skew a later comparison.
        //
        ////////////////////////////////////////////////////////////////////////

        TEST_METHOD (PageSweepMatchesMirrorModel)
        {
            int    offset    = 0;
            Word   canonical = 0;



            MockingboardCard    card (4);



            SetupQuietState (card);

            for (offset = 0; offset < 256; offset++)
            {
                canonical = static_cast<Word> (0xC400 + (offset & 0x8F));

                Assert::AreEqual<Byte> (card.Read (canonical),
                                        card.Read (static_cast<Word> (0xC400 + offset)),
                                        L"Every offset must alias its canonical VIA register");
            }

            // Spot-pin a few canonical values so the sweep cannot pass by
            // both sides drifting together.
            Assert::AreEqual<Byte> (0x5A, card.Read (0xC401), L"VIA #1 ORA");
            Assert::AreEqual<Byte> (0xA5, card.Read (0xC481), L"VIA #2 ORA");
            Assert::AreEqual<Byte> (0xFF, card.Read (0xC403), L"VIA #1 DDRA");
            Assert::AreEqual<Byte> (kOrbInactive, card.Read (0xC400), L"VIA #1 ORB");
        }


        ////////////////////////////////////////////////////////////////////////
        //
        //  RenderedAudioMatchesBaseline
        //
        //  Pins the card's rendered audio bit-for-bit: a fixed two-PSG program
        //  rendered to a fixed sample count must hash to the value captured
        //  from the shipping card. Sample values are quantized to 16 bits
        //  before hashing so the pin is on audible content, not on float noise.
        //
        //  A change to the PSG core, the audio source, or the card's port
        //  plumbing that alters what the user hears fails here -- and a
        //  speech-equipped variant with its chip left unprogrammed must
        //  produce this identical hash.
        //
        ////////////////////////////////////////////////////////////////////////

        TEST_METHOD (RenderedAudioMatchesBaseline)
        {
            static constexpr uint32_t   kExpectedHash = 0x5049916D;   // captured at the 1,020,484 Hz clock

            uint32_t   hash    = 0;
            wchar_t    msg[64] = {};



            MockingboardCard    card (4);



            ProgramBaselineTones (card);

            hash = HashRenderedAudio (card);

            swprintf_s (msg, L"Rendered-audio hash was 0x%08X", hash);
            Assert::AreEqual<uint32_t> (kExpectedHash, hash, msg);
        }


        ////////////////////////////////////////////////////////////////////////
        //
        //  SoundOnlyVariantMatchesBaselineEverywhere
        //
        //  The sound-only card constructed through the variant-aware path must
        //  be indistinguishable from the shipping card: same page sweep, same
        //  rendered-audio hash, no voice chip present. This is the guarantee
        //  that lets the speech variant exist without touching anyone who did
        //  not choose it.
        //
        TEST_METHOD (SpeechChipIsSelectedByAddressBit6Alone)
        {
            static constexpr Word  kRegisterStep = 0x10;
            static constexpr Word  kChipSelect   = 0x40;
            Word                   offset        = 0;



            for (offset = 0; offset < MockingboardCard::kPageSize; offset += kRegisterStep)
            {
                MockingboardCard    card (4, MockingboardVariant::SoundSpeech);



                card.Write (static_cast<Word> (0xC400 + offset + Ssi263::kRegInflection), 0x66);

                Assert::AreEqual ((offset & kChipSelect) != 0, card.GetSpeech()->GetInflectionValue() != 0);
            }
        }


        ////////////////////////////////////////////////////////////////////////
        //
        //  PsgDrivesPortAOnlyDuringARead
        //
        //  With port A as an input, its pins have the register's value while
        //  the PSG's read function is selected, and read as 1 otherwise.
        //
        ////////////////////////////////////////////////////////////////////////

        TEST_METHOD (PsgDrivesPortAOnlyDuringARead)
        {
            static constexpr Byte  kInactive = MockingboardCard::kAyResetLow;
            static constexpr Byte  kRead     = MockingboardCard::kAyResetLow | MockingboardCard::kAyBc1;
            MockingboardCard       card (4);



            InitAy  (card, kVia1Base);
            WriteAy (card, kVia1Base, Ay8910::kRegToneAFine, 0x55);
            card.Write (kVia1Base + Via6522::kRegDdra, 0x00);
            Assert::AreEqual<Byte> (0xFF, card.Read (kVia1Base + Via6522::kRegOra));

            card.Write (kVia1Base + Via6522::kRegOrb, kRead);
            Assert::AreEqual<Byte> (0x55, card.Read (kVia1Base + Via6522::kRegOra));

            card.Write (kVia1Base + Via6522::kRegOrb, kInactive);
            Assert::AreEqual<Byte> (0xFF, card.Read (kVia1Base + Via6522::kRegOra));
        }


        TEST_METHOD (UndrivenPortsReadAsOnesAfterReset)
        {
            MockingboardCard    card (4);



            card.Write (kVia1Base + Via6522::kRegDdra, 0xFF);
            card.Write (kVia1Base + Via6522::kRegDdrb, 0xFF);
            card.SoftReset();

            Assert::AreEqual<Byte> (0xFF, card.Read (kVia1Base + Via6522::kRegOra));
            Assert::AreEqual<Byte> (0xFF, card.Read (kVia1Base + Via6522::kRegOrb));
        }


        ////////////////////////////////////////////////////////////////////////

        TEST_METHOD (SoundOnlyVariantMatchesBaselineEverywhere)
        {
            int    offset = 0;



            MockingboardCard    card (4, MockingboardVariant::SoundOnly);



            Assert::IsNull (card.GetSpeech(), L"The A has no voice chip");

            SetupQuietState (card);

            for (offset = 0; offset < 256; offset++)
            {
                Assert::AreEqual<Byte> (card.Read (static_cast<Word> (0xC400 + (offset & 0x8F))),
                                        card.Read (static_cast<Word> (0xC400 + offset)),
                                        L"The A's page must mirror exactly as it ships today");
            }
        }


        TEST_METHOD (SpeechVariantAudioMatchesBaselineWhileUnprogrammed)
        {
            MockingboardCard    card (4, MockingboardVariant::SoundSpeech);



            ProgramBaselineTones (card);

            Assert::AreEqual<uint32_t> (0x5049916D, HashRenderedAudio (card),
                                        L"An unprogrammed voice chip must not change rendered audio");
        }


        TEST_METHOD (SpeechWriteIsATapNotAReplacement)
        {
            MockingboardCard    card (4, MockingboardVariant::SoundSpeech);



            card.Write (0xC403, 0xFF);   // VIA #1 DDRA all output

            // A write in the populated speech range must land in BOTH places:
            // the VIA mirror (offset $41 aliases ORA) and the chip's register
            // file (RS = 1, the inflection register).
            card.Write (0xC441, 0x66);

            Assert::AreEqual<Byte> (0x66, card.GetVia (0).GetOra(),
                                    L"The VIA mirror must still receive the write");
            Assert::AreEqual<uint16_t> (static_cast<uint16_t> (0x66 << 3),
                                        card.GetSpeech()->GetInflectionValue(),
                                        L"The chip must receive the same write");
        }


        TEST_METHOD (EmptySocketRangeBehavesAsTheSoundOnlyCard)
        {
            MockingboardCard    a (4, MockingboardVariant::SoundOnly);
            MockingboardCard    c (4, MockingboardVariant::SoundSpeech);
            int                 offset = 0;



            SetupQuietState (a);
            SetupQuietState (c);

            // Socket 0's range ($20-$3F) is empty on the C, so it must read
            // identically to the A.
            for (offset = 0x20; offset <= 0x3F; offset++)
            {
                Assert::AreEqual<Byte> (a.Read (static_cast<Word> (0xC400 + offset)),
                                        c.Read (static_cast<Word> (0xC400 + offset)),
                                        L"An empty socket must leave its range untouched");
            }
        }


        ////////////////////////////////////////////////////////////////////
        //
        //  SpeechReadReturnsTheViaAndNotTheVoiceChip
        //
        //  $Cn40-$Cn44 are decoded for speech WRITES only. The voice chip
        //  drives nothing onto the data bus, so a read there returns VIA #1
        //  through its third mirror -- and because the speech writes landed in
        //  that VIA too, $Cn40 reads back the phoneme byte the caller just
        //  wrote, gated by the DDRB its own rate byte set.
        //
        //  This is the defect that hung the speech demo everywhere but here:
        //  it polled D7 at $Cn40 for the chip's request and got an echo of its
        //  own writing. The chip must contribute nothing, even while it is
        //  actively requesting. Reading A/R back is a Phasor native mode
        //  facility and neither variant is a Phasor.
        //
        ////////////////////////////////////////////////////////////////////

        TEST_METHOD (SpeechReadReturnsTheViaAndNotTheVoiceChip)
        {
            MockingboardCard    sound  (4, MockingboardVariant::SoundOnly);
            MockingboardCard    speech (4, MockingboardVariant::SoundSpeech);
            Ssi263 *            chip = nullptr;



            chip = speech.GetSpeech();

            ProgramSpeechWithClearD7 (sound);
            ProgramSpeechWithClearD7 (speech);

            // Run the phoneme out so the chip really is asking for the next.
            speech.Tick (static_cast<uint32_t> (chip->GetPhonemeDurationSec() * kAppleCpuClock) + 1);

            Assert::IsTrue (chip->IsRequesting(),
                            L"The chip must be requesting, or this test proves nothing");

            Assert::AreEqual<Byte> (0, static_cast<Byte> (speech.Read (0xC440) & 0x80),
                                    L"D7 must echo ORB, not the request the chip is making");

            Assert::AreEqual<Byte> (sound.Read (0xC440), speech.Read (0xC440),
                                    L"An installed voice chip must not change what a read returns");
        }


        ////////////////////////////////////////////////////////////////////
        //
        //  SpeechReadEchoesWhicheverPhonemeBitSevenWasWritten
        //
        //  The other half of the same fact: with PB7 an output, D7 follows the
        //  phoneme byte. A caller polling here sees its own DR1 bit, which is
        //  why the demo's streams behaved differently depending on which
        //  duration each phoneme asked for.
        //
        ////////////////////////////////////////////////////////////////////

        TEST_METHOD (SpeechReadEchoesWhicheverPhonemeBitSevenWasWritten)
        {
            MockingboardCard    card (4, MockingboardVariant::SoundSpeech);



            ProgramSpeechWithClearD7 (card);

            Assert::AreEqual<Byte> (0, static_cast<Byte> (card.Read (0xC440) & 0x80),
                                    L"Phoneme $0A leaves ORB bit 7 clear");

            card.Write (0xC440, 0xAC);   // the same phoneme at a longer duration

            Assert::AreEqual<Byte> (0x80, static_cast<Byte> (card.Read (0xC440) & 0x80),
                                    L"Phoneme $AC leaves ORB bit 7 set");
        }


        TEST_METHOD (SpeechRequestDrivesCa1InterruptThroughVia)
        {
            MbTestCpu             cpu;
            InterruptController   ic (&cpu);
            Ssi263 *              chip = nullptr;



            MockingboardCard      card (4, MockingboardVariant::SoundSpeech);



            card.AttachInterruptController (&ic);
            chip = card.GetSpeech();

            // Falling-edge CA1 (PCR bit 0 clear is the reset state), CA1
            // interrupt enabled -- the arming real speech drivers perform.
            // On VIA #2, because the $Cn40 socket's A/R runs to that one's
            // CA1; $Cn0C/$Cn0D belong to the $Cn20 socket. Arming here is also
            // out of reach of the speech writes, which alias onto VIA #1.
            card.Write (0xC48C, 0x00);
            card.Write (0xC48E, static_cast<Byte> (Via6522::kIerSetClear | Via6522::kIrqCa1));

            card.Write (0xC440, static_cast<Byte> (Ssi263::kModePhonemeTransitioned << Ssi263::kDurationShift));
            card.Write (0xC443, 0x0C);
            card.Write (0xC442, static_cast<Byte> (0x0F << Ssi263::kRateShift));
            card.Write (0xC440, 0x08);

            Assert::IsFalse (cpu.IrqAsserted(), L"No interrupt while sounding");

            card.Tick (static_cast<uint32_t> (chip->GetPhonemeDurationSec() * kAppleCpuClock) + 1);

            Assert::IsTrue (cpu.IrqAsserted(),
                            L"Phoneme completion must reach the CPU through CA1");

            // The pacing loop's response: write the next phoneme, then
            // acknowledge at the VIA. The line must release.
            card.Write (0xC440, 0x09);
            card.Read (0xC481);

            Assert::IsFalse (cpu.IrqAsserted(),
                             L"Acknowledge must release the interrupt");
        }


        ////////////////////////////////////////////////////////////////////////
        //
        //  SpeechPhonemeLastsThePhi2CycleCountNotTheXckCount
        //
        //  The card is where the two speech clock domains meet: it feeds the
        //  voice chip the CPU's cycle counts, while the chip's own timing
        //  formulas are all relative to its XCK pin. This asserts the count a
        //  phoneme takes through the card's Tick, which is the only place that
        //  wiring is observable -- the chip's own tests can be satisfied by a
        //  chip nobody ever told the machine's rate.
        //
        //  The request is read off the chip rather than off the bus, because
        //  the bus does not carry it: $Cn40-$Cn44 read back as VIA #1. See
        //  SpeechReadReturnsTheViaAndNotTheVoiceChip.
        //
        ////////////////////////////////////////////////////////////////////////

        TEST_METHOD (SpeechPhonemeLastsThePhi2CycleCountNotTheXckCount)
        {
            static constexpr uint32_t   kMarginCycles = 8;

            Ssi263 *   chip     = nullptr;
            uint32_t   expected = 0;
            uint32_t   xckCount = 0;



            MockingboardCard    card (4, MockingboardVariant::SoundSpeech);



            chip = card.GetSpeech();

            card.Write (0xC440, static_cast<Byte> (Ssi263::kModePhonemeTransitioned << Ssi263::kDurationShift));
            card.Write (0xC443, 0x0C);
            card.Write (0xC442, static_cast<Byte> (0x0A << Ssi263::kRateShift));
            card.Write (0xC440, 0x08);

            expected = static_cast<uint32_t> (chip->GetPhonemeDurationSec() * kAppleCpuClock);
            xckCount = static_cast<uint32_t> (chip->GetPhonemeDurationSec() * Ssi263::kDefaultXckHz);

            Assert::IsTrue (xckCount > expected + expected / 2,
                            L"Precondition: the XCK count must be far enough off to discriminate");

            card.Tick (expected - kMarginCycles);

            Assert::IsFalse (chip->IsRequesting(),
                             L"The phoneme must still be sounding just short of its phi2 count");

            card.Tick (kMarginCycles * 2);

            Assert::IsTrue (chip->IsRequesting(),
                            L"and must complete on the phi2 count, not the XCK count");
        }


        TEST_METHOD (UnprogrammedSpeechVariantNeverInterrupts)
        {
            MbTestCpu             cpu;
            InterruptController   ic (&cpu);



            MockingboardCard      card (4, MockingboardVariant::SoundSpeech);



            card.AttachInterruptController (&ic);

            // Arm every VIA interrupt source on both VIAs -- the harshest
            // dispatch-on-anything music player -- and run ten emulated
            // minutes with the voice chip present but never programmed.
            card.Write (0xC40E, static_cast<Byte> (Via6522::kIerSetClear | 0x7F));
            card.Write (0xC48E, static_cast<Byte> (Via6522::kIerSetClear | 0x7F));

            card.Tick (600u * 1020484u);

            Assert::IsFalse (cpu.IrqAsserted(),
                             L"An unprogrammed voice chip must never interrupt");
        }


        ////////////////////////////////////////////////////////////////////////
        //
        //  DetectionSequenceIdenticalOnBothVariants
        //
        //  The way period software detects a Mockingboard: load Timer 1 and
        //  read the counter twice -- a live 6522 counts down between the
        //  reads. The sequence must behave identically on the sound-only and
        //  sound+speech cards, including at a mirror address, since detection
        //  code does not know which model it is probing.
        //
        ////////////////////////////////////////////////////////////////////////

        TEST_METHOD (DetectionSequenceIdenticalOnBothVariants)
        {
            Byte   firstA  = 0;
            Byte   secondA = 0;
            Byte   firstC  = 0;
            Byte   secondC = 0;



            MockingboardCard    a (4, MockingboardVariant::SoundOnly);
            MockingboardCard    c (4, MockingboardVariant::SoundSpeech);



            RunDetection (a, firstA, secondA);
            RunDetection (c, firstC, secondC);

            Assert::AreEqual<Byte> (firstA, firstC,
                                    L"First counter read must match across variants");
            Assert::AreEqual<Byte> (secondA, secondC,
                                    L"Second counter read must match across variants");
            Assert::IsTrue (secondA != firstA,
                            L"A live 6522 must be counting, or detection fails on both");

            // The same probe through a VIA #1 mirror inside the page must
            // also agree -- $Cn14 aliases T1C-L on both cards.
            Assert::AreEqual<Byte> (a.Read (0xC414), c.Read (0xC414),
                                    L"Mirror reads must agree across variants");
        }


        ////////////////////////////////////////////////////////////////////////
        //
        //  FullVolumeCardOutputLeavesHeadroom
        //
        //  Both PSGs at full fixed volume plus speech at full amplitude, all
        //  rendered together the way the mixer pans them: the card's summed
        //  contribution must stay well inside the rails, leaving room for the
        //  speaker and drive audio it shares the bus with. This is the gain
        //  budget as a test rather than a comment.
        //
        ////////////////////////////////////////////////////////////////////////

        TEST_METHOD (FullVolumeCardOutputLeavesHeadroom)
        {
            uint32_t   i     = 0;
            float      peak  = 0.0f;
            float      left  = 0.0f;
            std::vector<float>   psg0 (2048);
            std::vector<float>   psg1 (2048);
            std::vector<float>   speech (2048);



            MockingboardCard    card (4, MockingboardVariant::SoundSpeech);



            ProgramBaselineTones (card);
            card.Write (0xC440, static_cast<Byte> (Ssi263::kModePhonemeTransitioned << Ssi263::kDurationShift));
            card.Write (0xC443, 0x5F);   // CTL low, articulation 5, amplitude $F
            card.Write (0xC442, 0xA2);   // rate $A, low inflection bits
            card.Write (0xC444, 0xD3);   // ~20 kHz tract clock
            card.Write (0xC440, 0x0F);   // AH1 at full amplitude

            card.SetSampleRate (44100);
            card.GetAudioSource (0)->GeneratePCM (psg0.data(), 2048);
            card.GetAudioSource (1)->GeneratePCM (psg1.data(), 2048);
            card.GetSpeechAudioSource()->GeneratePCM (speech.data(), 2048);

            for (i = 0; i < 2048; i++)
            {
                // Left channel carries PSG #1 (hard left) plus center speech;
                // the right-channel case is symmetric with PSG #2.
                left = std::abs (psg0[i]) + std::abs (speech[i]) * IDriveAudioSource::kCenterPan;

                if (left > peak)
                {
                    peak = left;
                }
            }

            Assert::IsTrue (peak < 0.75f,
                            L"The card's full-volume sum must leave headroom for speaker and drives");
        }


        TEST_METHOD (CardResetSilencesSpeechImmediately)
        {
            uint32_t   i    = 0;
            std::vector<float>   buffer (512);



            MockingboardCard    card (4, MockingboardVariant::SoundSpeech);



            card.Write (0xC440, static_cast<Byte> (Ssi263::kModePhonemeTransitioned << Ssi263::kDurationShift));
            card.Write (0xC443, 0x5F);
            card.Write (0xC442, 0xA2);
            card.Write (0xC440, 0x0F);
            card.SetSampleRate (44100);

            Assert::IsFalse (card.GetSpeech()->IsSilent(), L"Precondition: speaking");

            card.Reset();

            Assert::IsTrue (card.GetSpeech()->IsSilent(),
                            L"Card reset must silence speech immediately, not after the phoneme");

            card.GetSpeechAudioSource()->GeneratePCM (buffer.data(), 512);

            for (i = 0; i < 512; i++)
            {
                Assert::AreEqual (0.0f, buffer[i],
                                  L"and the source must render exact silence afterward");
            }
        }


        ////////////////////////////////////////////////////////////////////////
        //
        //  Timer1ReadCountsCyclesFromTheWrite
        //
        //  STY T1C-H (4), JSR (6), LDY zp (3), DEY (2), LDA T1C-L,Y (4). The
        //  read's access cycle is 15 cycles after the write's, so 14 have been
        //  counted.
        //
        ////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Timer1ReadCountsCyclesFromTheWrite)
        {
            for (Word base : { kVia1Base, kVia2Base })
            {
                MockingboardCard    card  (4);
                FakeCpuClock        clock (card, 1000);



                clock.Write (base + Via6522::kRegT1CL, 0xFF, 4);
                clock.Write (base + Via6522::kRegT1CH, 0x00, 4);
                clock.Run (6);
                clock.Run (3);
                clock.Run (2);

                Assert::AreEqual<Byte> (0xF1, clock.Read (base + Via6522::kRegT1CL, 4));
            }
        }


        ////////////////////////////////////////////////////////////////////////
        //
        //  Timer1IrqIsAssertedDuringTheStoreAfterCli
        //
        //  STA T1C-H (6), LDA # (2), LDX # (2), CLI (2), STA zp (3), with a
        //  one-shot count of 6. The underflow is on the first cycle of the STA.
        //
        ////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Timer1IrqIsAssertedDuringTheStoreAfterCli)
        {
            MbTestCpu             cpu;
            HRESULT               hr    = S_OK;
            InterruptController   ic    (&cpu);
            MockingboardCard      card  (4);
            FakeCpuClock          clock (card, 1000);



            hr = card.AttachInterruptController (&ic);
            Assert::AreEqual (S_OK, hr);

            clock.Write (kVia1Base + Via6522::kRegIer,
                         static_cast<Byte> (Via6522::kIerSetClear | Via6522::kIrqTimer1), 6);
            clock.Write (kVia1Base + Via6522::kRegT1CL, 0x06, 6);
            clock.Write (kVia1Base + Via6522::kRegT1CH, 0x00, 6);
            clock.Run (2);
            clock.Run (2);
            clock.Run (2);

            Assert::AreEqual<uint16_t> (0, card.GetVia (0).GetTimer1());
            Assert::IsFalse (cpu.IrqAsserted(), L"The line must be idle before the STA");

            clock.Run (3);
            Assert::IsTrue (cpu.IrqAsserted(), L"The line must be asserted after the STA");
        }


        TEST_METHOD (Timer1FlagReadIncludesCyclesInTheSameInstruction)
        {
            MockingboardCard    card  (4);
            FakeCpuClock        clock (card, 1000);
            Byte                early = 0;
            Byte                late  = 0;



            // The read's access cycle is 4 cycles after the write's, so 3 have
            // been counted: a count of 2 has underflowed, and a count of 3 has
            // not.
            clock.Write (kVia1Base + Via6522::kRegT1CL, 0x03, 4);
            clock.Write (kVia1Base + Via6522::kRegT1CH, 0x00, 4);
            early = clock.Read (kVia1Base + Via6522::kRegIfr, 4);

            clock.Write (kVia1Base + Via6522::kRegT1CL, 0x02, 4);
            clock.Write (kVia1Base + Via6522::kRegT1CH, 0x00, 4);
            late = clock.Read (kVia1Base + Via6522::kRegIfr, 4);

            Assert::AreEqual<Byte> (0, static_cast<Byte> (early & Via6522::kIrqTimer1));
            Assert::AreEqual<Byte> (Via6522::kIrqTimer1, static_cast<Byte> (late & Via6522::kIrqTimer1));
        }


        TEST_METHOD (AccessesDoNotCountCyclesTwice)
        {
            MockingboardCard    card  (4);
            FakeCpuClock        clock (card, 1000);
            int                 i     = 0;



            clock.Write (kVia1Base + Via6522::kRegT1CL, 0x00, 4);
            clock.Write (kVia1Base + Via6522::kRegT1CH, 0x10, 4);

            for (i = 0; i < 100; i++)
            {
                clock.Read (kVia1Base + Via6522::kRegOrb, 4);
                clock.Write (kVia1Base + Via6522::kRegOrb, kOrbInactive, 4);
                clock.Run (2);
            }

            Assert::AreEqual<uint16_t> (0x1000 - 1000, card.GetVia (0).GetTimer1());
        }


        TEST_METHOD (ZeroedCycleCounterDoesNotStopTheTimers)
        {
            MockingboardCard    card  (4);
            FakeCpuClock        clock (card, 5000000);
            uint16_t            count = 0;



            clock.Write (kVia1Base + Via6522::kRegT1CL, 0x00, 4);
            clock.Write (kVia1Base + Via6522::kRegT1CH, 0x10, 4);
            clock.Zero();

            // The first instruction after the counters are zeroed restarts the
            // synced count.
            clock.Run (4);
            count = card.GetVia (0).GetTimer1();

            Assert::AreEqual<uint16_t> (0x1000, count, L"The jump back must not count as elapsed time");

            clock.Run (100);
            Assert::AreEqual<uint16_t> (static_cast<uint16_t> (count - 100), card.GetVia (0).GetTimer1());
        }


        TEST_METHOD (PowerCycleZeroesTheTimersAndResumesCounting)
        {
            MockingboardCard    card  (4);
            FakeCpuClock        clock (card, 5000000);
            Prng                prng  (1);



            clock.Write (kVia1Base + Via6522::kRegT1CL, 0x00, 4);
            clock.Write (kVia1Base + Via6522::kRegT1CH, 0x10, 4);

            card.PowerCycle (prng);
            Assert::AreEqual<uint16_t> (0, card.GetVia (0).GetTimer1());
            Assert::AreEqual<Byte> (0, card.GetVia (0).ReadRegister (Via6522::kRegT1LH));

            clock.Zero();
            clock.Run (4);

            clock.Write (kVia1Base + Via6522::kRegT1CL, 0xFF, 4);
            clock.Write (kVia1Base + Via6522::kRegT1CH, 0x00, 4);
            clock.Run (11);
            Assert::AreEqual<Byte> (0xF1, clock.Read (kVia1Base + Via6522::kRegT1CL, 4));
        }


        ////////////////////////////////////////////////////////////////////////
        //
        //  Cycle of the IRQ assertion
        //
        //  A timer loaded with N at the end of a store underflows N+1 cycles
        //  after it.
        //
        ////////////////////////////////////////////////////////////////////////

        TEST_METHOD (TimerIrqCycleIsTheUnderflowInsideAnInstruction)
        {
            for (Byte flag : { Via6522::kIrqTimer1, Via6522::kIrqTimer2 })
            {
                for (Word base : { kVia1Base, kVia2Base })
                {
                    IrqRig    rig  (5000);
                    uint64_t  load = 0;



                    rig.StartTimer (base, flag, 3);
                    load = rig.clock.GetTotal();

                    rig.clock.Run (2);
                    Assert::IsFalse (rig.cpu.IrqAsserted());

                    rig.clock.Run (7);
                    Assert::IsTrue (rig.cpu.IrqAsserted());
                    Assert::AreEqual (load + 4, rig.cpu.GetIrqCycle());
                }
            }
        }


        TEST_METHOD (TimerIrqCycleIsTheUnderflowBeforeARegisterRead)
        {
            for (Byte flag : { Via6522::kIrqTimer1, Via6522::kIrqTimer2 })
            {
                IrqRig    rig  (5000);
                uint64_t  load = 0;



                // The read applies the cycles before its access, and the
                // underflow is one of them.
                rig.StartTimer (kVia1Base, flag, 1);
                load = rig.clock.GetTotal();

                rig.clock.Read (kVia1Base + Via6522::kRegIfr, 6);
                Assert::AreEqual (load + 2, rig.cpu.GetIrqCycle());
            }
        }


        // Timer 2 underflows a cycle before Timer 1, in one instruction.
        TEST_METHOD (IrqCycleIsThatOfTheEarliestEnabledTimer)
        {
            for (bool isTimer2Enabled : { false, true })
            {
                IrqRig    rig  (5000);
                uint64_t  load = 0;



                rig.StartTimer (kVia1Base, Via6522::kIrqTimer2, 0x20);

                if (!isTimer2Enabled)
                {
                    rig.clock.Write (kVia1Base + Via6522::kRegIer, Via6522::kIrqTimer2, 6);
                }

                rig.StartTimer (kVia1Base, Via6522::kIrqTimer1, 0x20);
                load = rig.clock.GetTotal();

                rig.card.GetVia (0).WriteRegister (Via6522::kRegT1CL, 3);
                rig.card.GetVia (0).WriteRegister (Via6522::kRegT1CH, 0);
                rig.card.GetVia (0).WriteRegister (Via6522::kRegT2CL, 2);
                rig.card.GetVia (0).WriteRegister (Via6522::kRegT2CH, 0);
                Assert::IsFalse (rig.cpu.IrqAsserted());

                rig.clock.Run (7);
                Assert::AreEqual (load + (isTimer2Enabled ? 3 : 4), rig.cpu.GetIrqCycle());
            }
        }


        TEST_METHOD (EnablingASetFlagAssertsIrqAtTheEndOfTheStore)
        {
            IrqRig  rig (5000);



            rig.clock.Write (kVia1Base + Via6522::kRegT1CL, 0x01, 4);
            rig.clock.Write (kVia1Base + Via6522::kRegT1CH, 0x00, 4);
            rig.clock.Run (10);
            Assert::IsFalse (rig.cpu.IrqAsserted(), L"The flag is set but not enabled");

            rig.clock.Write (kVia1Base + Via6522::kRegIer,
                             static_cast<Byte> (Via6522::kIerSetClear | Via6522::kIrqTimer1), 6);

            Assert::IsTrue (rig.cpu.IrqAsserted());
            Assert::AreEqual (rig.clock.GetTotal(), rig.cpu.GetIrqCycle());
        }


        // The access is on its instruction's last cycle, and the line goes high
        // at the end of it.
        TEST_METHOD (AccessThatClearsTheFlagReleasesIrqAtItsEnd)
        {
            struct Access
            {
                Byte  reg;
                Byte  value;
                bool  isRead;
            };

            for (Access access : { Access { Via6522::kRegT1CL, 0,                   true  },
                                   Access { Via6522::kRegT1LH, 0x12,                false },
                                   Access { Via6522::kRegIfr,  Via6522::kIrqTimer1, false },
                                   Access { Via6522::kRegIer,  Via6522::kIrqTimer1, false } })
            {
                IrqRig  rig (5000);
                Word    address = static_cast<Word> (kVia1Base + access.reg);



                rig.StartTimer (kVia1Base, Via6522::kIrqTimer1, 3);
                rig.clock.Run (10);
                Assert::IsTrue (rig.cpu.IrqAsserted());

                if (access.isRead)
                {
                    rig.clock.Read (address, 4);
                }
                else
                {
                    rig.clock.Write (address, access.value, 4);
                }

                Assert::IsFalse (rig.cpu.IrqAsserted());
                Assert::AreEqual (rig.clock.GetTotal(), rig.cpu.GetReleaseCycle());
            }
        }


        TEST_METHOD (CardWithNoCycleSourceReleasesIrqWithNoCycle)
        {
            MbTestCpu             cpu;
            InterruptController   ic   (&cpu);
            MockingboardCard      card (4);



            Assert::AreEqual (S_OK, card.AttachInterruptController (&ic));

            card.Write (kVia1Base + Via6522::kRegIer,
                        static_cast<Byte> (Via6522::kIerSetClear | Via6522::kIrqTimer1));
            card.Write (kVia1Base + Via6522::kRegT1CL, 0x03);
            card.Write (kVia1Base + Via6522::kRegT1CH, 0x00);
            card.Tick (9);
            Assert::IsTrue (cpu.IrqAsserted());

            card.Read (kVia1Base + Via6522::kRegT1CL);
            Assert::IsFalse (cpu.IrqAsserted());
            Assert::AreEqual<uint64_t> (0, cpu.GetReleaseCycle());
        }


        TEST_METHOD (BothPsgsAreAy8913s)
        {
            MockingboardCard    sound  (4);
            MockingboardCard    speech (4, MockingboardVariant::SoundSpeech);



            for (MockingboardCard * card : { &sound, &speech })
            {
                Assert::IsTrue (card->GetPsg (0).GetVariant() == AyVariant::Ay8913);
                Assert::IsTrue (card->GetPsg (1).GetVariant() == AyVariant::Ay8913);
            }
        }


        TEST_METHOD (TimerIrqCycleFollowsAZeroedCycleCounter)
        {
            IrqRig    rig  (5000000);
            Prng      prng (1);
            uint64_t  load = 0;



            rig.card.PowerCycle (prng);
            rig.clock.Zero();

            rig.StartTimer (kVia1Base, Via6522::kIrqTimer1, 3);
            load = rig.clock.GetTotal();
            Assert::IsTrue (load < 100, L"The count restarts from zero");

            rig.clock.Run (9);
            Assert::AreEqual (load + 4, rig.cpu.GetIrqCycle());
        }


        ////////////////////////////////////////////////////////////////////////
        //
        //  WriteClearsOnlyFlagsSetByItsCycle
        //
        //  A write clears the flags that are set at the start of its cycle. A
        //  timer that underflows at the end of that cycle sets its flag, and
        //  asserts IRQ, whatever the write clears.
        //
        ////////////////////////////////////////////////////////////////////////

        TEST_METHOD (WriteClearsOnlyFlagsSetByItsCycle)
        {
            static constexpr Byte  kBoth = Via6522::kIrqTimer1 | Via6522::kIrqTimer2;



            CheckWriteAtUnderflow (Via6522::kIrqTimer1, Via6522::kRegIfr,  kBoth);
            CheckWriteAtUnderflow (Via6522::kIrqTimer2, Via6522::kRegIfr,  kBoth);
            CheckWriteAtUnderflow (Via6522::kIrqTimer1, Via6522::kRegT1LH, 0x12);
        }


        TEST_METHOD (CounterLoadedByAWriteStartsOnTheNextCycle)
        {
            MockingboardCard    card (4);
            FakeCpuClock        clock (card, 1000);



            clock.Write (kVia1Base + Via6522::kRegT2CL, 0x34, 4);
            clock.Write (kVia1Base + Via6522::kRegT2CH, 0x12, 4);

            Assert::AreEqual<uint16_t> (0x1234, card.GetVia (0).GetTimer2());

            clock.Run (1);
            Assert::AreEqual<uint16_t> (0x1233, card.GetVia (0).GetTimer2());
        }


        TEST_METHOD (CardWithNoCycleSourceAssertsIrqWithNoCycle)
        {
            MbTestCpu             cpu;
            InterruptController   ic   (&cpu);
            MockingboardCard      card (4);



            Assert::AreEqual (S_OK, card.AttachInterruptController (&ic));

            card.Write (kVia1Base + Via6522::kRegIer,
                        static_cast<Byte> (Via6522::kIerSetClear | Via6522::kIrqTimer1));
            card.Write (kVia1Base + Via6522::kRegT1CL, 0x03);
            card.Write (kVia1Base + Via6522::kRegT1CH, 0x00);
            card.Tick (9);

            Assert::IsTrue (cpu.IrqAsserted());
            Assert::AreEqual<uint64_t> (0, cpu.GetIrqCycle());
        }


        TEST_METHOD (SoftResetPreservesTheTimers)
        {
            MockingboardCard    card (4);



            card.Write (kVia2Base + Via6522::kRegT1CL, 0x34);
            card.Write (kVia2Base + Via6522::kRegT1CH, 0x12);
            card.Write (kVia2Base + Via6522::kRegDdra, 0xFF);

            card.SoftReset();

            Assert::AreEqual<uint16_t> (0x1234, card.GetVia (1).GetTimer1());
            Assert::AreEqual<Byte> (0x12, card.Read (kVia2Base + Via6522::kRegT1LH));
            Assert::AreEqual<Byte> (0x00, card.GetVia (1).GetDdra());
        }


    private:
        // A card with a cycle source, on an interrupt controller.
        struct IrqRig
        {
            explicit IrqRig (uint64_t start) : ic (&cpu), card (4), clock (card, start)
            {
                Assert::AreEqual (S_OK, card.AttachInterruptController (&ic));
            }

            // Enables the timer's interrupt, then loads it. The store that
            // loads it ends at the clock's total.
            void    StartTimer (Word base, Byte flag, Byte count)
            {
                bool  isTimer1 = (flag == Via6522::kIrqTimer1);
                Byte  low      = isTimer1 ? Via6522::kRegT1CL : Via6522::kRegT2CL;
                Byte  high     = isTimer1 ? Via6522::kRegT1CH : Via6522::kRegT2CH;



                clock.Write (base + Via6522::kRegIer, static_cast<Byte> (Via6522::kIerSetClear | flag), 6);
                clock.Write (base + low,  count, 6);
                clock.Write (base + high, 0,     6);
            }

            MbTestCpu             cpu;
            InterruptController   ic;
            MockingboardCard      card;
            FakeCpuClock          clock;
        };

        // Writes `reg` on the cycle the timer's flag is first set, and then on
        // the cycle before that.
        static void CheckWriteAtUnderflow (Byte flag, Byte reg, Byte value)
        {
            static constexpr uint32_t  kStoreCycles = 4;
            static constexpr Byte      kSetCount    = 2;   // the flag is set by the store's last cycle
            static constexpr Byte      kLateCount   = 3;   // and here at the end of it
            IrqRig                     set          (5000);
            IrqRig                     late         (5000);
            uint64_t                   load         = 0;



            set.StartTimer (kVia1Base, flag, kSetCount);
            set.clock.Write (static_cast<Word> (kVia1Base + reg), value, kStoreCycles);
            Assert::AreEqual<Byte> (0, set.card.GetVia (0).GetIfr(), L"A set flag must be cleared");
            Assert::IsFalse (set.cpu.IrqAsserted());

            late.StartTimer (kVia1Base, flag, kLateCount);
            load = late.clock.GetTotal();
            late.clock.Write (static_cast<Word> (kVia1Base + reg), value, kStoreCycles);
            Assert::AreEqual<Byte> (static_cast<Byte> (Via6522::kIrqAny | flag), late.card.GetVia (0).GetIfr(),
                                    L"A flag set at the end of the write must survive");
            Assert::IsTrue (late.cpu.IrqAsserted());
            Assert::AreEqual (load + kStoreCycles, late.cpu.GetIrqCycle());
        }


        // Bring the voice chip out of Power Down and start a phoneme whose D7
        // is clear, using the rate byte $8A the speech demo itself writes --
        // rate 8 to the chip, and to VIA #1 a DDRB that leaves PB7 an output.
        static void ProgramSpeechWithClearD7 (MockingboardCard & card)
        {
            card.Write (0xC440, static_cast<Byte> (Ssi263::kModePhonemeTransitioned << Ssi263::kDurationShift));
            card.Write (0xC443, 0x0C);
            card.Write (0xC442, 0x8A);
            card.Write (0xC440, 0x0A);
        }


        // The classic detection probe: load Timer 1 with $FFFF, tick a few
        // cycles, and read T1C-L twice with a tick between them.
        static void RunDetection (MockingboardCard & card, Byte & outFirst, Byte & outSecond)
        {
            card.Write (0xC404, 0xFF);   // T1C-L latch low
            card.Write (0xC405, 0xFF);   // T1C-H: load counter, start counting

            card.Tick (8);
            outFirst = card.Read (0xC404);

            card.Tick (8);
            outSecond = card.Read (0xC404);
        }

        // A deterministic, side-effect-free state for read sweeps: DDRs set,
        // distinctive port values, T1 latches loaded but neither timer armed,
        // no interrupt source enabled or pending.
        static void SetupQuietState (MockingboardCard & card)
        {
            card.Write (0xC402, 0xFF);   // VIA #1 DDRB
            card.Write (0xC403, 0xFF);   // VIA #1 DDRA
            card.Write (0xC401, 0x5A);   // VIA #1 ORA
            card.Write (0xC400, kOrbInactive);
            card.Write (0xC406, 0x34);   // VIA #1 T1 latch low  ($6 does not arm)
            card.Write (0xC407, 0x12);   // VIA #1 T1 latch high ($7 does not arm)

            card.Write (0xC482, 0xFF);   // VIA #2 DDRB
            card.Write (0xC483, 0xFF);   // VIA #2 DDRA
            card.Write (0xC481, 0xA5);   // VIA #2 ORA
            card.Write (0xC480, kOrbInactive);
        }

        // Distinct tones on both PSGs so the baseline covers both channels
        // and the port plumbing that reaches them.
        static void ProgramBaselineTones (MockingboardCard & card)
        {
            InitAy (card, kVia1Base);
            InitAy (card, kVia2Base);

            WriteAy (card, kVia1Base, Ay8910::kRegToneAFine, 0xFF);
            WriteAy (card, kVia1Base, Ay8910::kRegToneACoarse, 0x01);
            WriteAy (card, kVia1Base, Ay8910::kRegMixer, 0x3E);
            WriteAy (card, kVia1Base, Ay8910::kRegAmpA, 0x0F);

            WriteAy (card, kVia2Base, Ay8910::kRegToneBFine, 0x80);
            WriteAy (card, kVia2Base, Ay8910::kRegToneBCoarse, 0x02);
            WriteAy (card, kVia2Base, Ay8910::kRegMixer, 0x3D);
            WriteAy (card, kVia2Base, Ay8910::kRegAmpB, 0x0C);
        }

        // FNV-1a over the 16-bit quantized samples of both sources.
        static uint32_t HashRenderedAudio (MockingboardCard & card)
        {
            static constexpr uint32_t   kSamples = 4096;

            uint32_t   hash             = 2166136261u;
            uint32_t   i                = 0;
            int        source           = 0;
            int16_t    q                = 0;
            std::vector<float>   buffer (kSamples);



            card.SetSampleRate (44100);

            for (source = 0; source < 2; source++)
            {
                card.GetAudioSource (source)->GeneratePCM (buffer.data(), kSamples);

                for (i = 0; i < kSamples; i++)
                {
                    q = static_cast<int16_t> (buffer[i] * 32767.0f);

                    hash ^= static_cast<uint16_t> (q);
                    hash *= 16777619u;
                }
            }

            return hash;
        }

        // Ports A and B to outputs, RESET released (PB2 high, lines idle).
        static void InitAy (MockingboardCard & card, Word base)
        {
            card.Write (base + Via6522::kRegDdrb, 0xFF);
            card.Write (base + Via6522::kRegDdra, 0xFF);
            card.Write (base + Via6522::kRegOrb, kOrbInactive);
        }

        // Standard Mockingboard latch-address-then-write-data sequence.
        static void WriteAy (MockingboardCard & card, Word base, Byte reg, Byte value)
        {
            card.Write (base + Via6522::kRegOra, reg);
            card.Write (base + Via6522::kRegOrb, kOrbLatch);
            card.Write (base + Via6522::kRegOrb, kOrbInactive);

            card.Write (base + Via6522::kRegOra, value);
            card.Write (base + Via6522::kRegOrb, kOrbWrite);
            card.Write (base + Via6522::kRegOrb, kOrbInactive);
        }
    };
}
