#include "Pch.h"

#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/DriveFaultModel.h"


// Disk2Controller has two DiskImage instances, so each test allocates it on
// the heap, within the C6262 stack-frame budget.
#pragma warning (disable: 6262)


using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveFaultModelTests
//
//  Each fault alone through DriveFaultModel's functions, then the head and
//  bit faults through Disk2Controller over a disk image built in memory.
//
////////////////////////////////////////////////////////////////////////////////

namespace DriveFaultModelTests
{
    TEST_CLASS (DriveFaultModelTests)
    {
    public:
        static constexpr Word      kSlot6Base      = 0xC0E0;
        static constexpr Word      kMotorOn        = 0xC0E9;
        static constexpr Word      kQ6Off          = 0xC0EC;
        static constexpr int       kSlot           = 6;
        static constexpr int       kBitsPerNibble  = 8;
        static constexpr size_t    kTrackBytes     = 64;
        static constexpr size_t    kTrackBits      = kTrackBytes * kBitsPerNibble;
        static constexpr int       kPlainSlot      = 0;
        static constexpr int       kMarkedSlot     = 1;
        static constexpr Byte      kPlainNibble    = 0xFF;
        static constexpr Byte      kMarkedNibble   = 0xAA;
        static constexpr int       kNoMark         = -1;
        static constexpr int       kSettleNibbles  = 16;
        static constexpr int       kMaxWaitCells   = 64;
        static constexpr Byte      kLatchMsb       = 0x80;
        static constexpr uint32_t  kSeed           = 12345;
        static constexpr uint32_t  kNominalCellNs  = 4000;



        ////////////////////////////////////////////////////////////////////////
        //
        //  MakeImage
        //
        //  Slot 0 has a track of 0xFF nibbles and slot 1 a track of 0xAA
        //  nibbles. Every quarter track maps to slot 0 except `markedQt`, which
        //  maps to slot 1, so the nibble read indicates where the head is.
        //
        ////////////////////////////////////////////////////////////////////////

        static unique_ptr<DiskImage> MakeImage (int markedQt)
        {
            unique_ptr<DiskImage>  image = make_unique<DiskImage>();
            size_t                 bit   = 0;
            int                    qt    = 0;



            image->ResizeTrack (kPlainSlot,  kTrackBits);
            image->ResizeTrack (kMarkedSlot, kTrackBits);

            for (bit = 0; bit < kTrackBits; bit++)
            {
                image->WriteBit (kPlainSlot,  bit, (Byte) ((kPlainNibble  >> (kBitsPerNibble - 1 - bit % kBitsPerNibble)) & 1));
                image->WriteBit (kMarkedSlot, bit, (Byte) ((kMarkedNibble >> (kBitsPerNibble - 1 - bit % kBitsPerNibble)) & 1));
            }

            image->ClearQuarterTrackMap();

            for (qt = 0; qt < DiskImage::kQuarterTrackCount; qt++)
            {
                image->SetQuarterTrackSlot (qt, (qt == markedQt) ? kMarkedSlot : kPlainSlot);
            }

            image->ClearDirty();
            image->SetLoadedForTest (true, false);

            return image;
        }



        ////////////////////////////////////////////////////////////////////////
        //
        //  ReadNibble
        //
        //  Spins the disk past a few nibbles, then returns the next complete
        //  nibble in the data latch.
        //
        ////////////////////////////////////////////////////////////////////////

        static Byte ReadNibble (Disk2Controller & ctrl)
        {
            Byte  value = 0;
            int   cell  = 0;



            ctrl.Tick (Disk2NibbleEngine::kCyclesPerBit * kBitsPerNibble * kSettleNibbles);

            for (cell = 0; cell < kMaxWaitCells; cell++)
            {
                ctrl.Tick (Disk2NibbleEngine::kCyclesPerBit);
                value = ctrl.Read (kQ6Off);

                if ((value & kLatchMsb) == 0)
                {
                    break;
                }
            }

            for (cell = 0; cell < kMaxWaitCells; cell++)
            {
                ctrl.Tick (Disk2NibbleEngine::kCyclesPerBit);
                value = ctrl.Read (kQ6Off);

                if ((value & kLatchMsb) != 0)
                {
                    break;
                }
            }

            return value;
        }



        ////////////////////////////////////////////////////////////////////////
        //
        //  StepHalfTracks
        //
        //  Steps the selected drive's head a half track at a time, outward
        //  for a positive count, by energizing and releasing the next phase.
        //
        ////////////////////////////////////////////////////////////////////////

        static void StepHalfTracks (Disk2Controller & ctrl, int halfTracks)
        {
            constexpr int  kPhaseMask = 3;
            int            step       = 0;
            int            direction  = (halfTracks > 0) ? 1 : -1;
            int            count      = std::abs (halfTracks);
            int            phase      = 0;



            for (step = 0; step < count; step++)
            {
                phase = ((ctrl.GetLines().GetQuarterTrack() / 2) + direction) & kPhaseMask;

                (void) ctrl.Read (static_cast<Word> (kSlot6Base + 1 + phase * 2));
                (void) ctrl.Read (static_cast<Word> (kSlot6Base + phase * 2));
            }
        }



        ////////////////////////////////////////////////////////////////////////
        //
        //  Each fault alone through DriveFaultModel
        //
        ////////////////////////////////////////////////////////////////////////

        TEST_METHOD (DefaultModelHasNoEffect)
        {
            DriveFaultModel  model;
            FaultHeadState   state;



            state = model.AdvanceHead (state, 0, 2);
            state = model.AdvanceHead (state, 2, 0);

            Assert::IsFalse (model.HasSpeedOffset());
            Assert::IsFalse (model.HasBitFaults());
            Assert::AreEqual (0, model.GetReadLagCells());
            Assert::AreEqual (kNominalCellNs, model.GetCellNs (kNominalCellNs));
            Assert::AreEqual (0, model.GetEffectiveQuarterTrack (0, state));
            Assert::AreEqual<int> (1, model.FilterReadBit (0, 0, 1));
            Assert::IsTrue (model.IsWritable (0, 0));
        }

        TEST_METHOD (SpeedOffsetSetsReadLagAndCellLength)
        {
            constexpr double    kSlowRpm      = 297.0;
            constexpr double    kFastRpm      = 303.0;
            constexpr int       kSlowLagCells = 12;
            constexpr int       kFastLagCells = -13;
            constexpr uint32_t  kSlowCellNs   = 4040;
            DriveFaultModel     model;



            model.SetSpeedRpm (kSlowRpm);
            Assert::IsTrue (model.HasSpeedOffset());
            Assert::AreEqual (kSlowLagCells, model.GetReadLagCells());
            Assert::AreEqual (kSlowCellNs, model.GetCellNs (kNominalCellNs));

            model.SetSpeedRpm (kFastRpm);
            Assert::AreEqual (kFastLagCells, model.GetReadLagCells(), L"a fast drive drops clocks");

            model.SetSpeedRpm (DriveFaultModel::kNominalRpm);
            Assert::IsFalse (model.HasSpeedOffset(), L"300 RPM is nominal");
        }

        TEST_METHOD (HeadOffsetMovesTheHeadAndStopsAtTrackZero)
        {
            constexpr int    kStepper = 8;
            constexpr int    kOffset  = 2;
            DriveFaultModel  model;
            FaultHeadState   state;



            model.SetHeadOffset (kOffset);
            Assert::AreEqual (kStepper + kOffset, model.GetEffectiveQuarterTrack (kStepper, state));

            model.SetHeadOffset (-kOffset);
            Assert::AreEqual (0, model.GetEffectiveQuarterTrack (1, state));
        }

        //  Without half tracks a head reads its own quarter track. With them
        //  it reads the nearer whole track, and halfway between two it reads
        //  the lower with the higher as the second track.
        TEST_METHOD (HalfTracks_ReadTheNearerTrack_AndBothHalfway)
        {
            DriveFaultModel  model;
            int              track      = 0;
            int              splitTrack = 0;



            model.GetReadTracks (66, track, splitTrack);
            Assert::AreEqual (66, track, L"off: the position");
            Assert::AreEqual (-1, splitTrack, L"off: no second track");

            model.SetHalfTracks (true);

            model.GetReadTracks (65, track, splitTrack);
            Assert::AreEqual (64, track, L"a quarter above track 16");
            Assert::AreEqual (-1, splitTrack);

            model.GetReadTracks (67, track, splitTrack);
            Assert::AreEqual (68, track, L"a quarter below track 17");
            Assert::AreEqual (-1, splitTrack);

            model.GetReadTracks (66, track, splitTrack);
            Assert::AreEqual (64, track, L"halfway: track 16");
            Assert::AreEqual (68, splitTrack, L"halfway: and track 17");
        }

        TEST_METHOD (ShortStepLandsOneQuarterStepShortFromEitherSide)
        {
            constexpr int    kShortQt = 8;
            DriveFaultModel  model;
            FaultHeadState   state;



            model.SetShortStep (kShortQt);

            state = model.AdvanceHead (state, kShortQt - 2, kShortQt);
            Assert::AreEqual (kShortQt - 1, model.GetEffectiveQuarterTrack (kShortQt, state), L"arriving outward");

            state = model.AdvanceHead (state, kShortQt, kShortQt + 2);
            Assert::AreEqual (kShortQt + 2, model.GetEffectiveQuarterTrack (kShortQt + 2, state), L"leaving");

            state = model.AdvanceHead (state, kShortQt + 2, kShortQt);
            Assert::AreEqual (kShortQt + 1, model.GetEffectiveQuarterTrack (kShortQt, state), L"arriving inward");
        }

        TEST_METHOD (BacklashLagsAfterAReversalUntilTheNextReversal)
        {
            DriveFaultModel  model;
            DriveFaultModel  noBacklash;
            FaultHeadState   state;
            FaultHeadState   plain;



            model.SetBacklash (true);

            state = model.AdvanceHead (state, 0, 2);
            state = model.AdvanceHead (state, 2, 4);
            Assert::AreEqual (4, model.GetEffectiveQuarterTrack (4, state), L"no lag without a reversal");

            state = model.AdvanceHead (state, 4, 2);
            Assert::AreEqual (4, model.GetEffectiveQuarterTrack (2, state), L"the first half track down doesn't move the head");

            state = model.AdvanceHead (state, 2, 0);
            Assert::AreEqual (2, model.GetEffectiveQuarterTrack (0, state), L"lags on every step down");

            state = model.AdvanceHead (state, 0, 1);
            Assert::AreEqual (2, model.GetEffectiveQuarterTrack (1, state), L"the first quarter step up doesn't move the head");

            state = model.AdvanceHead (state, 1, 2);
            Assert::AreEqual (2, model.GetEffectiveQuarterTrack (2, state), L"nor does the second");

            state = model.AdvanceHead (state, 2, 3);
            Assert::AreEqual (3, model.GetEffectiveQuarterTrack (3, state), L"no lag going up");

            plain = noBacklash.AdvanceHead (plain, 0, 4);
            plain = noBacklash.AdvanceHead (plain, 4, 2);
            Assert::AreEqual (2, noBacklash.GetEffectiveQuarterTrack (2, plain));
        }

        TEST_METHOD (ReadFaultFlipsAFractionOfBitsInItsRange)
        {
            constexpr int     kFirstQt  = 4;
            constexpr int     kLastQt   = 7;
            constexpr double  kFraction = 0.25;
            constexpr int     kBits     = 10000;
            constexpr int     kLowest   = 2000;
            constexpr int     kHighest  = 3000;
            DriveFaultModel   model;
            DriveFaultModel   repeat;
            int               flips     = 0;
            int               outside   = 0;
            int               differ    = 0;
            int               i         = 0;
            uint8_t           bit       = 0;



            model.SetReadFault (kFirstQt, kLastQt, kFraction);
            model.SetSeed (kSeed);
            repeat = model;

            Assert::IsTrue (model.HasBitFaults());

            for (i = 0; i < kBits; i++)
            {
                bit      = model.FilterReadBit (kFirstQt, (size_t) i, 1);
                flips   += (bit == 0) ? 1 : 0;
                differ  += (bit != repeat.FilterReadBit (kFirstQt, (size_t) i, 1)) ? 1 : 0;
                outside += (model.FilterReadBit (kLastQt + 1, (size_t) i, 1) == 0) ? 1 : 0;
            }

            Assert::IsTrue (flips > kLowest && flips < kHighest, L"about a quarter flip");
            Assert::AreEqual (0, outside, L"no flips outside the range");
            Assert::AreEqual (0, differ,  L"one seed reads the same flips");
        }

        TEST_METHOD (BadSpotReadsNoiseAndRejectsWritesInItsRange)
        {
            constexpr int     kSpotQt    = 12;
            constexpr size_t  kSpotStart = 100;
            constexpr size_t  kSpotBits  = 50;
            constexpr int     kSamples   = 1000;
            DriveFaultModel   model;
            int               ones       = 0;
            int               i          = 0;



            model.AddBadSpot ({ kSpotQt, kSpotStart, kSpotBits });
            model.SetSeed (kSeed);

            Assert::IsTrue  (model.HasBitFaults());
            Assert::IsFalse (model.IsInBadSpot (kSpotQt, kSpotStart - 1));
            Assert::IsTrue  (model.IsInBadSpot (kSpotQt, kSpotStart));
            Assert::IsTrue  (model.IsInBadSpot (kSpotQt, kSpotStart + kSpotBits - 1));
            Assert::IsFalse (model.IsInBadSpot (kSpotQt, kSpotStart + kSpotBits));
            Assert::IsFalse (model.IsInBadSpot (kSpotQt + 1, kSpotStart));
            Assert::IsFalse (model.IsWritable  (kSpotQt, kSpotStart));
            Assert::IsTrue  (model.IsWritable  (kSpotQt, kSpotStart + kSpotBits));

            for (i = 0; i < kSamples; i++)
            {
                ones += model.FilterReadBit (kSpotQt, kSpotStart, 1);
            }

            Assert::IsTrue (ones > 0 && ones < kSamples, L"a bad spot reads both values");
            Assert::AreEqual<int> (1, model.FilterReadBit (kSpotQt, kSpotStart + kSpotBits, 1));
        }



        ////////////////////////////////////////////////////////////////////////
        //
        //  Faults through Disk2Controller
        //
        ////////////////////////////////////////////////////////////////////////

        TEST_METHOD (ControllerHeadOffsetReadsTheOffsetQuarterTrack)
        {
            constexpr int                 kMarkedQt = 1;
            unique_ptr<Disk2Controller>   ctrl      = make_unique<Disk2Controller> (kSlot);
            unique_ptr<DiskImage>         image     = MakeImage (kMarkedQt);
            DriveFaultModel               faults;



            ctrl->SetExternalDisk (0, image.get());
            (void) ctrl->Read (kMotorOn);
            Assert::AreEqual (kPlainNibble, ReadNibble (*ctrl), L"no offset reads quarter track 0");

            faults.SetHeadOffset (kMarkedQt);
            ctrl->SetDriveFaults (0, faults);

            Assert::AreEqual (0, ctrl->GetLines().GetQuarterTrack(), L"the stepper stays at 0");
            Assert::AreEqual (kMarkedQt, ctrl->GetDrive (0).GetEngine().GetCurrentTrack());
            Assert::AreEqual (kMarkedNibble, ReadNibble (*ctrl), L"the offset head reads quarter track 1");
        }

        TEST_METHOD (ControllerShortStepReadsOneQuarterTrackShort)
        {
            constexpr int                 kShortQt   = 8;
            constexpr int                 kHalfSteps = kShortQt / 2;
            unique_ptr<Disk2Controller>   ctrl       = make_unique<Disk2Controller> (kSlot);
            unique_ptr<DiskImage>         image      = MakeImage (kShortQt - 1);
            DriveFaultModel               faults;



            faults.SetShortStep (kShortQt);
            ctrl->SetExternalDisk (0, image.get());
            ctrl->SetDriveFaults (0, faults);
            (void) ctrl->Read (kMotorOn);

            StepHalfTracks (*ctrl, kHalfSteps);

            Assert::AreEqual (kShortQt, ctrl->GetLines().GetQuarterTrack());
            Assert::AreEqual (kMarkedNibble, ReadNibble (*ctrl), L"the head stopped at quarter track 7");

            StepHalfTracks (*ctrl, 1);
            Assert::AreEqual (kPlainNibble, ReadNibble (*ctrl), L"the next step lands normally");
        }

        TEST_METHOD (ControllerBacklashReadsBehindAfterAReversal)
        {
            constexpr int                 kOutQt     = 8;
            constexpr int                 kHalfSteps = kOutQt / 2;
            unique_ptr<Disk2Controller>   ctrl       = make_unique<Disk2Controller> (kSlot);
            unique_ptr<DiskImage>         image      = MakeImage (kOutQt - 2);
            DriveFaultModel               faults;



            faults.SetBacklash (true);
            ctrl->SetExternalDisk (0, image.get());
            ctrl->SetDriveFaults (0, faults);
            (void) ctrl->Read (kMotorOn);

            StepHalfTracks (*ctrl, kHalfSteps);
            Assert::AreEqual (kPlainNibble, ReadNibble (*ctrl), L"on quarter track 8");

            StepHalfTracks (*ctrl, -1);
            Assert::AreEqual (kOutQt - 2, ctrl->GetLines().GetQuarterTrack());
            Assert::AreEqual (kPlainNibble, ReadNibble (*ctrl), L"after the reversal the head is on quarter track 8");

            StepHalfTracks (*ctrl, -1);
            Assert::AreEqual (kOutQt - 2, ctrl->GetDrive (0).GetEngine().GetCurrentTrack(), L"the next inward step is half a track behind");
            Assert::AreEqual (kMarkedNibble, ReadNibble (*ctrl));
        }

        TEST_METHOD (ControllerBadSpotReadsNoiseOnDiskII)
        {
            constexpr int                 kNibbles = 32;
            unique_ptr<Disk2Controller>   ctrl     = make_unique<Disk2Controller> (kSlot);
            unique_ptr<DiskImage>         image    = MakeImage (kNoMark);
            DriveFaultModel               faults;
            int                           plain    = 0;
            int                           noisy    = 0;
            int                           i        = 0;



            ctrl->SetExternalDisk (0, image.get());
            (void) ctrl->Read (kMotorOn);

            for (i = 0; i < kNibbles; i++)
            {
                plain += (ReadNibble (*ctrl) != kPlainNibble) ? 1 : 0;
            }

            faults.AddBadSpot ({ 0, 0, kTrackBits });
            faults.SetSeed (kSeed);
            ctrl->SetDriveFaults (0, faults);

            for (i = 0; i < kNibbles; i++)
            {
                noisy += (ReadNibble (*ctrl) != kPlainNibble) ? 1 : 0;
            }

            Assert::AreEqual (0, plain, L"without the fault every nibble is 0xFF");
            Assert::IsTrue (noisy > 0, L"the bad spot reads other nibbles");
        }

        TEST_METHOD (ControllerBadSpotReadsNoiseOnlyInsideItsBitsOnIwmCells)
        {
            constexpr size_t              kSpotOffset = 64;
            constexpr size_t              kSpotBits   = 128;
            unique_ptr<Disk2Controller>   ctrl        = make_unique<Disk2Controller> (kSlot);
            unique_ptr<DiskImage>         image       = MakeImage (kNoMark);
            DriveFaultModel               faults;
            size_t                        start       = 0;
            size_t                        cell        = 0;
            int                           zerosBefore = 0;
            int                           zerosInside = 0;
            uint8_t                       pulse       = 0;



            ctrl->SetExternalDisk (0, image.get());
            start = ctrl->GetDrive (0).GetEngine().GetBitPosition();

            faults.AddBadSpot ({ 0, start + kSpotOffset, kSpotBits });
            faults.SetSeed (kSeed);
            ctrl->SetDriveFaults (0, faults);

            for (cell = 0; cell < kSpotOffset + kSpotBits; cell++)
            {
                pulse = ctrl->GetDrive (0).GetEngine().StepCell (false, 0);

                if (cell < (size_t) Disk2NibbleEngine::kHeadWindowCells)
                {
                    continue;
                }

                if (cell < kSpotOffset)
                {
                    zerosBefore += (pulse == 0) ? 1 : 0;
                }
                else
                {
                    zerosInside += (pulse == 0) ? 1 : 0;
                }
            }

            Assert::AreEqual (0, zerosBefore, L"bits before the spot, past the read window's first cells, read as written");
            Assert::IsTrue (zerosInside > 0, L"bits inside the spot read as noise");
        }

        TEST_METHOD (ControllerBadSpotDoesNotTakeWrites)
        {
            constexpr size_t              kSpotBits  = 16;
            constexpr size_t              kWriteBits = 32;
            unique_ptr<DiskImage>         image      = MakeImage (kNoMark);
            unique_ptr<Disk2Controller>   ctrl       = make_unique<Disk2Controller> (kSlot);   // freed before the image, as it ends its write there
            DriveFaultModel               faults;
            size_t                        start      = 0;
            size_t                        bit        = 0;
            int                           slot       = 0;



            ctrl->SetExternalDisk (0, image.get());
            start = ctrl->GetDrive (0).GetEngine().GetBitPosition();

            faults.AddBadSpot ({ 0, start, kSpotBits });
            ctrl->SetDriveFaults (0, faults);

            for (bit = 0; bit < kWriteBits; bit++)
            {
                (void) ctrl->GetDrive (0).GetEngine().StepCell (true, 0);
            }

            slot = image->ResolveQuarterTrack (0);

            for (bit = 0; bit < kWriteBits; bit++)
            {
                Assert::AreEqual<int> ((bit < kSpotBits) ? 1 : 0, image->ReadBit (slot, start + bit));
            }
        }

        TEST_METHOD (ControllerSpeedOffsetSetsTheDrivesReadLag)
        {
            constexpr double              kFastRpm     = 330.0;
            constexpr uint32_t            kCycles      = 280;
            constexpr size_t              kNominalBits = kCycles / Disk2NibbleEngine::kCyclesPerBit;
            unique_ptr<Disk2Controller>   ctrl         = make_unique<Disk2Controller> (kSlot);
            unique_ptr<DiskImage>         image        = MakeImage (kNoMark);
            DriveFaultModel               faults;
            size_t                        before       = 0;
            size_t                        advanced     = 0;



            faults.SetSpeedRpm (kFastRpm);
            ctrl->SetExternalDisk (0, image.get());
            ctrl->SetDriveLag (false);
            ctrl->SetDriveFaults (0, faults);

            Assert::AreEqual (faults.GetReadLagCells(), ctrl->GetDrive (0).GetEngine().GetReadLagCells());
            Assert::AreEqual (0, ctrl->GetDrive (1).GetEngine().GetReadLagCells(), L"the other drive is nominal");

            ctrl->SetDriveLag (true);
            Assert::AreEqual (faults.GetReadLagCells(), ctrl->GetDrive (0).GetEngine().GetReadLagCells(), L"the speed fault replaces the drive lag");

            (void) ctrl->Read (kMotorOn);
            before = ctrl->GetDrive (0).GetEngine().GetBitPosition();
            ctrl->Tick (kCycles);
            advanced = (ctrl->GetDrive (0).GetEngine().GetBitPosition() + kTrackBits - before) % kTrackBits;

            Assert::IsTrue (advanced > kNominalBits, L"a fast drive passes more bits in the same time");
        }
    };
}
