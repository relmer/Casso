#include "Pch.h"

#include "Debugger/DiagnosticsSnapshot.h"
#include "Devices/Ay8910.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;




namespace Ay8910TestNs
{
    static constexpr double     kClockHz    = 1020484.0;
    static constexpr uint32_t   kSampleRate = 44100;




    ////////////////////////////////////////////////////////////////////////////
    //
    //  Ay8910Tests
    //
    //  The PSG: register access, the three tone channels, the noise LFSR, and
    //  the envelope generator.
    //
    //  Written from the DATASHEET rather than from another emulator, so the
    //  tests encode documented behavior -- the register map, the counter reload
    //  rules, and the envelope shapes -- rather than another implementation's
    //  choices.
    //
    //  The LFSR gets specific coverage because a zero seed is a fixed point: it
    //  stays zero forever and the noise channel is silently dead, which sounds
    //  like a mixing bug rather than a reset bug.
    //
    //  Envelope SHAPES are the fiddly part -- the four control bits produce
    //  attack, hold, alternate, and continue combinations that are not
    //  orthogonal, so each documented shape is asserted rather than the bits
    //  being tested individually.
    //
    //  Reset is covered because a counter left at zero underflows on the next
    //  tick and produces a click at power-on.
    //
    ////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Ay8910Tests)
    {
    public:
        TEST_METHOD (ResetClearsRegisters)
        {
            Ay8910    ay (kClockHz);



            for (Byte r = 0; r < Ay8910::kRegCount; r++)
            {
                Assert::AreEqual<Byte> (0, ay.ReadRegister (r));
            }

            Assert::AreEqual (0, ay.GetEnvLevel());
        }


        TEST_METHOD (ResetSelectsNoRegister)
        {
            Byte      reg = 0;
            Ay8910    ay (kClockHz);



            ay.LatchAddress (Ay8910::kRegToneBFine);
            ay.Reset();
            ay.WriteData (0x42);

            for (reg = 0; reg < Ay8910::kRegCount; reg++)
            {
                Assert::AreEqual<Byte> (0, ay.ReadRegister (reg), L"A write after a reset must have no register to change");
            }

            Assert::AreEqual<Byte> (0xFF, ay.ReadData());
        }


        TEST_METHOD (LatchAndWriteDataRoutesToRegister)
        {
            Ay8910    ay (kClockHz);



            ay.LatchAddress (Ay8910::kRegAmpA);
            ay.WriteData (0x0C);

            Assert::AreEqual<Byte> (Ay8910::kRegAmpA, ay.GetLatchedAddress());
            Assert::AreEqual<Byte> (0x0C, ay.ReadRegister (Ay8910::kRegAmpA));

            ay.LatchAddress (Ay8910::kRegAmpA);
            Assert::AreEqual<Byte> (0x0C, ay.ReadData());
        }


        TEST_METHOD (ReadDataReturnsZeroInUnimplementedBits)
        {
            static constexpr Byte  kExpected[Ay8910::kRegCount] =
            {
                0xFF, 0x0F, 0xFF, 0x0F, 0xFF, 0x0F, 0x1F, 0xFF,
                0x1F, 0x1F, 0x1F, 0xFF, 0xFF, 0x0F, 0xFF, 0xFF,
            };

            Ay8910    ay (kClockHz);



            for (Byte r = 0; r < Ay8910::kRegCount; r++)
            {
                ay.LatchAddress (r);
                ay.WriteData (0xFF);

                Assert::AreEqual<Byte> (kExpected[r], ay.ReadData());
                Assert::AreEqual<Byte> (0xFF, ay.ReadRegister (r),
                                        L"The mask applies to the bus read, not to storage");
            }
        }


        ////////////////////////////////////////////////////////////////////////
        //
        //  Ay8913ReadsItsMissingPorts
        //
        //  The writes and reads that mb-audit makes to detect an AY-3-8910, with
        //  the ports set as outputs and then as inputs.
        //
        ////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Ay8913ReadsItsMissingPorts)
        {
            Ay8910    ay (kClockHz);



            Assert::IsTrue (ay.GetVariant() == AyVariant::Ay8910, L"The AY-3-8910 is the default");
            ay.SetVariant (AyVariant::Ay8913);

            for (Byte mixer : { 0xFF, 0x3F })
            {
                Assert::AreEqual<Byte> (0x3F, WriteThenRead (ay, Ay8910::kRegMixer,   mixer));
                Assert::AreEqual<Byte> (0x0E, WriteThenRead (ay, Ay8910::kRegIoPortA, 0x55));
                Assert::AreEqual<Byte> (0x0F, WriteThenRead (ay, Ay8910::kRegIoPortB, 0x69));
            }

            ay.Reset();
            Assert::IsTrue (ay.GetVariant() == AyVariant::Ay8913, L"A reset doesn't change the part");
        }


        TEST_METHOD (Ay8910ReadsBackItsPorts)
        {
            Ay8910    ay (kClockHz);



            Assert::AreEqual<Byte> (0xFF, WriteThenRead (ay, Ay8910::kRegMixer,   0xFF));
            Assert::AreEqual<Byte> (0x55, WriteThenRead (ay, Ay8910::kRegIoPortA, 0x55));
            Assert::AreEqual<Byte> (0x69, WriteThenRead (ay, Ay8910::kRegIoPortB, 0x69));
        }


        TEST_METHOD (Ay8913DiffersOnlyInThePortBits)
        {
            Ay8910    ay8910 (kClockHz);
            Ay8910    ay8913 (kClockHz);
            Byte      reg   = 0;



            ay8913.SetVariant (AyVariant::Ay8913);

            for (reg = 0; reg < Ay8910::kRegIoPortA; reg++)
            {
                if (reg != Ay8910::kRegMixer)
                {
                    Assert::AreEqual (WriteThenRead (ay8910, reg, 0xFF), WriteThenRead (ay8913, reg, 0xFF));
                }
            }

            ay8913.LatchAddress (0x20);
            Assert::AreEqual<Byte> (0xFF, ay8913.ReadData());
        }


        TEST_METHOD (VariantDoesNotChangeTheSound)
        {
            Ay8910    ay8910 (kClockHz);
            Ay8910    ay8913 (kClockHz);
            int       i     = 0;



            ay8913.SetVariant (AyVariant::Ay8913);

            for (Ay8910 * ay : { &ay8910, &ay8913 })
            {
                ay->SetSampleRate (kSampleRate);
                WriteThenRead (*ay, Ay8910::kRegToneAFine,   0x80);
                WriteThenRead (*ay, Ay8910::kRegToneBFine,   0xC0);
                WriteThenRead (*ay, Ay8910::kRegNoisePeriod, 0x05);
                WriteThenRead (*ay, Ay8910::kRegMixer,       0xE4);
                WriteThenRead (*ay, Ay8910::kRegAmpA,        0x0F);
                WriteThenRead (*ay, Ay8910::kRegAmpB,        0x10);
                WriteThenRead (*ay, Ay8910::kRegAmpC,        0x0A);
                WriteThenRead (*ay, Ay8910::kRegEnvFine,     0x40);
                WriteThenRead (*ay, Ay8910::kRegEnvShape,    0x0E);
                WriteThenRead (*ay, Ay8910::kRegIoPortA,     0x55);
            }

            for (i = 0; i < 8000; i++)
            {
                Assert::AreEqual (ay8910.GenerateSample(), ay8913.GenerateSample());
            }
        }


        TEST_METHOD (OutOfRangeLatchIsIgnored)
        {
            Ay8910    ay (kClockHz);



            // Only 16 registers exist; a latched address of 16+ is inert.
            ay.LatchAddress (0x20);
            ay.WriteData (0x55);

            Assert::AreEqual<Byte> (0xFF, ay.ReadData());
        }


        TEST_METHOD (ToneFrequencyMatchesDatasheetFormula)
        {
            int       period     = 0;
            int       toggles    = 0;
            bool      prevState  = false;
            uint32_t  i          = 0;
            double    expectedHz = 0.0;
            double    measuredHz = 0.0;



            Ay8910    ay (kClockHz);
            period = 254;
            expectedHz = kClockHz / (16.0 * period);



            ay.SetSampleRate (kSampleRate);

            // Channel A tone period = 254 (fine=0xFE, coarse=0x00).
            ay.WriteRegister (Ay8910::kRegToneAFine, static_cast<Byte> (period & 0xFF));
            ay.WriteRegister (Ay8910::kRegToneACoarse, static_cast<Byte> ((period >> 8) & 0x0F));

            // Give channel A a non-zero amplitude so the chip is audible: a
            // fully muted chip freezes its generators as an inaudible fast-path,
            // and this test measures the running generator via TryGetToneState.
            ay.WriteRegister (Ay8910::kRegAmpA, 0x0F);

            prevState = ay.TryGetToneState (0);

            // Generate exactly one second and count the square-wave toggles.
            for (i = 0; i < kSampleRate; i++)
            {
                ay.GenerateSample();

                if (ay.TryGetToneState (0) != prevState)
                {
                    toggles++;
                    prevState = ay.TryGetToneState (0);
                }
            }

            // Two toggles per full cycle.
            measuredHz = toggles / 2.0;

            Assert::IsTrue (std::abs (measuredHz - expectedHz) < expectedHz * 0.02,
                            L"Tone frequency must match clock/(16*period) within 2%");
        }


        TEST_METHOD (SilentChipProducesNoOutput)
        {
            uint32_t  i   = 0;
            float     sum = 0.0f;



            Ay8910    ay (kClockHz);



            ay.SetSampleRate (kSampleRate);

            // Mixer default 0 => all tone/noise enabled, but every channel
            // amplitude is 0, so the DAC output is silence.
            for (i = 0; i < 1000; i++)
            {
                sum += ay.GenerateSample();
            }

            Assert::AreEqual (0.0f, sum, L"Zero amplitude must yield pure silence");
        }


        TEST_METHOD (MutedThenUnmuted_ResumesOutput)
        {
            uint32_t  i    = 0;
            float     sum  = 0.0f;
            float     peak = 0.0f;



            Ay8910    ay (kClockHz);



            ay.SetSampleRate (kSampleRate);

            // Audible tone configured, but amplitude 0 (muted): the silence
            // fast-path skips synthesis and the output is pure silence.
            ay.WriteRegister (Ay8910::kRegToneAFine, 0xFF);
            ay.WriteRegister (Ay8910::kRegToneACoarse, 0x01);
            ay.WriteRegister (Ay8910::kRegMixer, 0x3E);   // tone A only

            for (i = 0; i < 2000; i++)
            {
                sum += ay.GenerateSample();
            }

            Assert::AreEqual (0.0f, sum, L"Muted chip must be silent");

            // Un-mute: a non-zero amplitude must re-engage synthesis and resume
            // audible output -- the fast-path must not permanently freeze the chip.
            ay.WriteRegister (Ay8910::kRegAmpA, 0x0F);

            for (i = 0; i < 5000; i++)
            {
                float  s = ay.GenerateSample();

                if (s > peak)
                {
                    peak = s;
                }
            }

            Assert::IsTrue (peak > 0.0f,
                            L"Un-muting after a silent stretch must resume output");
        }


        TEST_METHOD (AmplitudeScalesOutput)
        {
            uint32_t  i    = 0;
            float     peak = 0.0f;



            Ay8910    ay (kClockHz);



            ay.SetSampleRate (kSampleRate);

            // Channel A: tone enabled, noise disabled, full amplitude.
            ay.WriteRegister (Ay8910::kRegToneAFine, 0xFF);
            ay.WriteRegister (Ay8910::kRegToneACoarse, 0x01);
            ay.WriteRegister (Ay8910::kRegMixer, 0x3E);   // tone A on, everything else off
            ay.WriteRegister (Ay8910::kRegAmpA, 0x0F);

            for (i = 0; i < 5000; i++)
            {
                float  s = ay.GenerateSample();

                if (s > peak)
                {
                    peak = s;
                }
            }

            Assert::IsTrue (peak > 0.9f,
                            L"Full-amplitude tone should peak near full scale");
        }


        TEST_METHOD (NoiseOutputVaries)
        {
            uint32_t  i    = 0;
            float     minv = 0.0f;
            float     maxv = 0.0f;



            Ay8910    ay (kClockHz);
            minv = 1.0e9f;
            maxv = -1.0e9f;



            ay.SetSampleRate (kSampleRate);

            // Channel A: noise enabled, tone disabled, full amplitude.
            ay.WriteRegister (Ay8910::kRegNoisePeriod, 0x01);
            ay.WriteRegister (Ay8910::kRegMixer, 0x37);   // noise A on, tone A off
            ay.WriteRegister (Ay8910::kRegAmpA, 0x0F);

            for (i = 0; i < 5000; i++)
            {
                float  s = ay.GenerateSample();

                minv = (s < minv) ? s : minv;
                maxv = (s > maxv) ? s : maxv;
            }

            Assert::IsTrue (maxv > minv,
                            L"Noise must produce a varying output");
            Assert::AreNotEqual<uint32_t> (1u, ay.GetNoiseLfsr(),
                                           L"LFSR must have advanced from its seed");
        }


        //  The generators are not in a saved state. A repeating envelope
        //  goes on ramping in a chip the state is loaded into.
        TEST_METHOD (ARepeatingEnvelopeGoesOnAfterAStateLoad)
        {
            Ay8910       saved  (kClockHz);
            Ay8910       loaded (kClockHz);
            StateWriter  writer;
            int          maxLevel = 0;
            int          ramps    = 0;
            int          last     = 0;



            saved.SetSampleRate  (kSampleRate);
            loaded.SetSampleRate (kSampleRate);

            saved.WriteRegister (Ay8910::kRegEnvFine, 0x04);
            saved.WriteRegister (Ay8910::kRegEnvCoarse, 0x00);
            saved.WriteRegister (Ay8910::kRegAmpA, Ay8910::kAmpUseEnvelope);
            saved.WriteRegister (Ay8910::kRegEnvShape, 0x0C);
            saved.SaveState (writer);

            StateReader  reader (writer.GetBytes());

            Assert::AreEqual (S_OK, loaded.LoadState (reader));

            for (int i = 0; i < 4000; i++)
            {
                loaded.GenerateSample();

                maxLevel = (std::max) (maxLevel, loaded.GetEnvLevel());
                ramps   += (last == Ay8910::kMaxEnvLevel && loaded.GetEnvLevel() < 4) ? 1 : 0;
                last     = loaded.GetEnvLevel();
            }

            Assert::AreEqual (Ay8910::kMaxEnvLevel, maxLevel);
            Assert::IsTrue   (ramps >= 1, L"the sawtooth starts again from the bottom");
        }


        TEST_METHOD (EnvelopeSawtoothUpRampsAndRepeats)
        {
            uint32_t  i        = 0;
            int       maxLevel = 0;
            bool      dropped  = false;
            int       lastPeak = 0;



            Ay8910    ay (kClockHz);



            ay.SetSampleRate (kSampleRate);

            ay.WriteRegister (Ay8910::kRegEnvFine, 0x04);
            ay.WriteRegister (Ay8910::kRegEnvCoarse, 0x00);
            ay.WriteRegister (Ay8910::kRegAmpA, Ay8910::kAmpUseEnvelope);
            ay.WriteRegister (Ay8910::kRegEnvShape, 0x0C);   // /|/|  sawtooth up, repeating

            for (i = 0; i < 4000; i++)
            {
                int  level = 0;

                ay.GenerateSample();

                level = ay.GetEnvLevel();

                maxLevel = (level > maxLevel) ? level : maxLevel;

                // Detect the reset back toward 0 after reaching the top.
                if (lastPeak == Ay8910::kMaxEnvLevel && level < 4)
                {
                    dropped = true;
                }

                lastPeak = level;
            }

            Assert::AreEqual (Ay8910::kMaxEnvLevel, maxLevel,
                              L"Sawtooth-up envelope must reach full level");
            Assert::IsTrue (dropped, L"Repeating sawtooth must restart from the bottom");
            Assert::IsFalse (ay.IsEnvHolding());
        }


        TEST_METHOD (EnvelopeOneShotDecayHoldsAtZero)
        {
            uint32_t  i = 0;



            Ay8910    ay (kClockHz);



            ay.SetSampleRate (kSampleRate);

            ay.WriteRegister (Ay8910::kRegEnvFine, 0x04);
            ay.WriteRegister (Ay8910::kRegEnvCoarse, 0x00);
            ay.WriteRegister (Ay8910::kRegAmpA, Ay8910::kAmpUseEnvelope);
            ay.WriteRegister (Ay8910::kRegEnvShape, 0x00);   // \___ decay then hold at 0

            for (i = 0; i < 4000; i++)
            {
                ay.GenerateSample();
            }

            Assert::AreEqual (0, ay.GetEnvLevel(),
                              L"One-shot decay must settle at 0");
            Assert::IsTrue (ay.IsEnvHolding(),
                            L"One-shot envelope must hold when complete");
        }


        TEST_METHOD (EnvelopeAttackHoldReachesAndHoldsTop)
        {
            uint32_t  i = 0;



            Ay8910    ay (kClockHz);



            ay.SetSampleRate (kSampleRate);

            ay.WriteRegister (Ay8910::kRegEnvFine, 0x04);
            ay.WriteRegister (Ay8910::kRegEnvCoarse, 0x00);
            ay.WriteRegister (Ay8910::kRegAmpA, Ay8910::kAmpUseEnvelope);
            ay.WriteRegister (Ay8910::kRegEnvShape, 0x0D);   // /--- attack then hold at 15

            for (i = 0; i < 4000; i++)
            {
                ay.GenerateSample();
            }

            Assert::AreEqual (Ay8910::kMaxEnvLevel, ay.GetEnvLevel(),
                              L"Attack-hold envelope must hold at full level");
            Assert::IsTrue (ay.IsEnvHolding());
        }


        //  The debugger's picture places a level stopped at its end by the
        //  time since it stopped, so its steps are counted on while the level
        //  stays, up to the picture's four ramps, and a write of R13 starts
        //  them over.
        TEST_METHOD (AHeldEnvelopeCountsItsStepsForThePicture)
        {
            Ay8910               ay (kClockHz);
            DiagnosticsSoundPsg  before;
            DiagnosticsSoundPsg  after;



            ay.SetSampleRate (kSampleRate);

            ay.WriteRegister (Ay8910::kRegEnvFine, 0x01);
            ay.WriteRegister (Ay8910::kRegEnvCoarse, 0x00);
            ay.WriteRegister (Ay8910::kRegAmpA, Ay8910::kAmpUseEnvelope);
            ay.WriteRegister (Ay8910::kRegEnvShape, 0x0D);   // attack, then stays at 15

            for (int i = 0; i < 4000 && !ay.IsEnvHolding(); i++)
            {
                ay.GenerateSample();
            }

            ay.AppendSoundBoard (before);
            ay.GenerateSample();
            ay.GenerateSample();
            ay.AppendSoundBoard (after);

            Assert::IsTrue   (before.isEnvelopeHeld);
            Assert::AreEqual (1, before.envelopeRamps, L"the one ramp before the level stopped");
            Assert::IsTrue   (after.envelopeHeldSteps > before.envelopeHeldSteps, L"the steps are counted on while the level stays");

            for (int i = 0; i < 4000; i++)
            {
                ay.GenerateSample();
            }

            after = {};
            ay.AppendSoundBoard (after);
            Assert::AreEqual (Ay8910::kEnvHeldStepCap, after.envelopeHeldSteps, L"up to the picture's span");

            ay.WriteRegister (Ay8910::kRegEnvShape, 0x0D);
            after = {};
            ay.AppendSoundBoard (after);
            Assert::AreEqual (0, after.envelopeHeldSteps, L"a write of R13 starts them over");
        }


        TEST_METHOD (OutputIsDeterministic)
        {
            uint32_t  i = 0;



            Ay8910    a (kClockHz);
            Ay8910    b (kClockHz);



            a.SetSampleRate (kSampleRate);
            b.SetSampleRate (kSampleRate);

            for (Byte r = 0; r < Ay8910::kRegCount; r++)
            {
                a.WriteRegister (r, static_cast<Byte> (0x11 * (r + 1)));
                b.WriteRegister (r, static_cast<Byte> (0x11 * (r + 1)));
            }

            // Two identically-programmed chips must render bit-identical
            // streams -- the "reference render" reproducibility guarantee.
            for (i = 0; i < 8000; i++)
            {
                Assert::AreEqual (a.GenerateSample(), b.GenerateSample());
            }
        }


        TEST_METHOD (VolumeForLevelIsMonotonic)
        {
            for (int level = 1; level <= Ay8910::kMaxEnvLevel; level++)
            {
                Assert::IsTrue (Ay8910::GetVolumeForLevel (level) > Ay8910::GetVolumeForLevel (level - 1),
                                L"DAC table must increase monotonically");
            }

            Assert::AreEqual (0.0f, Ay8910::GetVolumeForLevel (0));
            Assert::AreEqual (1.0f, Ay8910::GetVolumeForLevel (Ay8910::kMaxEnvLevel));
        }


    private:
        static Byte WriteThenRead (Ay8910 & ay, Byte reg, Byte value)
        {
            ay.LatchAddress (reg);
            ay.WriteData (value);

            return ay.ReadData();
        }
    };
}
