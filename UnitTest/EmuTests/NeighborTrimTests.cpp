#include "Pch.h"

#include "Devices/Disk/DiskImage.h"
#include "FluxTestImages.h"
#include "Machines/Apple2/Common/Disk2Controller.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  NeighborTrimTests
//
//  The trim of the data a half track away when a write ends, on a Disk II
//  card and on the //c's IWM. The head is at track 2.5 and tracks 2 and 3
//  are full of 1 bits, so a run of 0 bits on track 3 is a trimmed stretch.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (NeighborTrimTests)
{
public:

    static constexpr int       kSlot         = 6;
    static constexpr Word      kPhases       = 0xC0E0;
    static constexpr Word      kMotorOff     = 0xC0E8;
    static constexpr Word      kMotorOn      = 0xC0E9;
    static constexpr Word      kDrive2       = 0xC0EB;
    static constexpr Word      kQ6Low        = 0xC0EC;
    static constexpr Word      kQ6High       = 0xC0ED;
    static constexpr Word      kQ7Low        = 0xC0EE;
    static constexpr Word      kQ7High       = 0xC0EF;
    static constexpr int       kUpperTrack   = 3;
    static constexpr int       kLowerTrack   = 2;
    static constexpr size_t    kTrackBits    = 4096;
    static constexpr uint32_t  kByteCycles   = 32;
    static constexpr int       kWriteBytes   = 32;
    static constexpr size_t    kWriteCells   = kWriteBytes * 8;
    static constexpr uint32_t  kGapCycles    = 4000;
    static constexpr uint32_t  kFewCells     = 40;
    static constexpr uint32_t  kPastSpindown = 3'000'000;


    enum class Port
    {
        Card,
        Iwm,
    };


    //  A stretch of 0 bits: its first cell and its length.
    struct Run
    {
        size_t  first = 0;
        size_t  count = 0;
    };


    struct Rig
    {
        std::unique_ptr<DiskImage>        disk;
        std::unique_ptr<Disk2Controller>  controller;
        vector<Run>                       written;
    };


    //  The motor is on and drive 1's head is at track 2.5.
    static Rig MakeRig (Port port, bool isLowerFlux = false)
    {
        constexpr int  kPhaseOrder[] = { 1, 2, 3, 0, 1 };
        constexpr int  kHalfTrack    = 10;
        Rig            rig;
        vector<Byte>   ones (kTrackBits / 8, 0xFF);



        rig.disk       = std::make_unique<DiskImage>();
        rig.controller = std::make_unique<Disk2Controller> (kSlot);

        for (int track = kLowerTrack; track <= kUpperTrack; track++)
        {
            rig.disk->ResizeTrack (track, kTrackBits);
            rig.disk->GetTrackBitsForWrite (track) = ones;
        }

        if (isLowerFlux)
        {
            rig.disk->SetFluxTrack (kLowerTrack, FluxTestImages::BitsToNominalFlux (ones, kTrackBits));
        }

        rig.controller->SetIwmMode (port == Port::Iwm);
        rig.controller->SetDriveLag (false);
        rig.controller->SetExternalDisk (0, rig.disk.get());
        rig.controller->Read (kMotorOn);

        for (int phase : kPhaseOrder)
        {
            StepHead (rig, phase);
        }

        Assert::AreEqual (kHalfTrack, rig.controller->GetDrive (0).GetEngine().GetCurrentTrack(), L"the head is at track 2.5");
        Assert::AreEqual (isLowerFlux, rig.controller->GetDrive (0).GetEngine().IsOnFluxTrack());

        return rig;
    }


    static void StepHead (Rig & rig, int phase)
    {
        Word  off = static_cast<Word> (kPhases + phase * 2);



        rig.controller->Read (off + 1);
        rig.controller->Read (off);
    }


    //  Adds a write of kWriteCells cells that starts where the head is.
    static void ExpectWrite (Rig & rig)
    {
        double  angle = rig.controller->GetDrive (0).GetEngine().GetAngle();



        rig.written.push_back ({ static_cast<size_t> (angle * kTrackBits), kWriteCells });
    }


    //  Writes kWriteBytes bytes. Q7 is high after the last.
    static void WriteBytes (Rig & rig)
    {
        rig.controller->Read (kQ6High);
        rig.controller->Read (kQ7Low);

        ExpectWrite (rig);
        rig.controller->Write (kQ7High, 0xFF);

        for (int i = 0; i < kWriteBytes; i++)
        {
            rig.controller->Write (kQ6High, 0xFF);
            rig.controller->Read  (kQ6Low);
            rig.controller->Tick  (kByteCycles);
        }
    }


    //  Two whole writes, with part of a turn between them and after them.
    static void WriteTwice (Rig & rig)
    {
        for (int i = 0; i < 2; i++)
        {
            rig.controller->Tick (kGapCycles);
            WriteBytes (rig);
            rig.controller->Read (kQ7Low);
        }

        rig.controller->Tick (kFewCells);
    }


    static vector<Run> GetTrimmed (const Rig & rig)
    {
        vector<Run>  runs;
        size_t       length = 0;



        for (size_t at = 0; at < kTrackBits; at++)
        {
            if (rig.disk->ReadBit (kUpperTrack, at) == 0)
            {
                length++;
                continue;
            }

            if (length > 0)
            {
                runs.push_back ({ at - length, length });
            }

            length = 0;
        }

        if (length > 0)
        {
            runs.push_back ({ kTrackBits - length, length });
        }

        return runs;
    }


    //  The trimmed stretches are the written ones, to within the cells the
    //  write's first and last switch accesses are between.
    static void AssertTrimmedAsWritten (const Rig & rig)
    {
        constexpr double  kSlack  = 2;
        vector<Run>       trimmed = GetTrimmed (rig);
        std::wstring      list;



        for (const Run & run : trimmed)
        {
            list += std::format (L"[{} +{}] ", run.first, run.count);
        }

        for (const Run & run : rig.written)
        {
            list += std::format (L"written [{} +{}] ", run.first, run.count);
        }

        Assert::IsFalse  (rig.written.empty());
        Assert::AreEqual (rig.written.size(), trimmed.size(), list.c_str());

        for (size_t i = 0; i < trimmed.size(); i++)
        {
            Assert::AreEqual ((double) rig.written[i].first, (double) trimmed[i].first, kSlack, list.c_str());
            Assert::AreEqual ((double) rig.written[i].count, (double) trimmed[i].count, kSlack, list.c_str());
        }
    }


    TEST_METHOD (TwoWritesOnOneTrack_TrimTwoStretches_OnACard)
    {
        Rig  rig = MakeRig (Port::Card);



        WriteTwice (rig);
        AssertTrimmedAsWritten (rig);
    }


    TEST_METHOD (TwoWritesOnOneTrack_TrimTwoStretches_OnA2c)
    {
        Rig  rig = MakeRig (Port::Iwm);



        WriteTwice (rig);
        AssertTrimmedAsWritten (rig);
    }


    TEST_METHOD (TwoWritesThenASeek_TrimTwoStretches_OnA2c)
    {
        Rig  rig = MakeRig (Port::Iwm);



        WriteTwice (rig);
        StepHead (rig, 2);
        AssertTrimmedAsWritten (rig);
    }


    TEST_METHOD (TwoWritesOnAFluxTrack_TrimTwoStretches_OnACard)
    {
        Rig  rig = MakeRig (Port::Card, true);



        WriteTwice (rig);
        AssertTrimmedAsWritten (rig);
    }


    TEST_METHOD (TwoWritesOnAFluxTrack_TrimTwoStretches_OnA2c)
    {
        Rig  rig = MakeRig (Port::Iwm, true);



        WriteTwice (rig);
        AssertTrimmedAsWritten (rig);
    }


    //  The seek comes before the first cell after the write.
    TEST_METHOD (OneWriteThenASeek_TrimsItsStretch)
    {
        for (Port port : { Port::Card, Port::Iwm })
        {
            Rig  rig = MakeRig (port);



            rig.controller->Tick (kGapCycles);
            WriteBytes (rig);
            rig.controller->Read (kQ7Low);
            StepHead (rig, 2);
            AssertTrimmedAsWritten (rig);
        }
    }


    //  The IWM stops writing at the motor switch, with Q7 high and the drive
    //  enabled for the timer's delay. The motor switch on again starts another
    //  write.
    TEST_METHOD (MotorOff_EndsAWrite_OnA2c)
    {
        Rig  rig = MakeRig (Port::Iwm);



        rig.controller->Tick (kGapCycles);
        WriteBytes (rig);
        rig.controller->Read (kMotorOff);
        rig.controller->Tick (kFewCells);
        AssertTrimmedAsWritten (rig);

        rig.controller->Tick (kGapCycles);
        rig.controller->Read (kMotorOn);
        ExpectWrite (rig);
        rig.controller->Tick (kWriteBytes * kByteCycles);
        rig.controller->Read (kMotorOff);
        rig.controller->Tick (kFewCells);
        AssertTrimmedAsWritten (rig);
    }


    //  With the IWM's timer off, the motor switch disables the drive at once,
    //  and no cell passes after the write.
    TEST_METHOD (MotorOffWithoutTheTimer_EndsAWrite_OnA2c)
    {
        constexpr Byte   kNoTimer = 0x04;
        Rig              rig      = MakeRig (Port::Iwm);



        rig.controller->Read  (kMotorOff);
        rig.controller->Tick  (kPastSpindown);
        rig.controller->Read  (kQ6High);
        rig.controller->Write (kQ7High, kNoTimer);
        rig.controller->Read  (kQ7Low);
        rig.controller->Read  (kMotorOn);
        WriteBytes (rig);
        rig.controller->Read  (kMotorOff);

        Assert::IsFalse (rig.controller->GetLines().IsMotorOn());
        AssertTrimmedAsWritten (rig);
    }


    //  The motor-off callback saves the disk, so the trim comes first.
    TEST_METHOD (TheTrim_IsInTheImage_WhenTheMotorStops)
    {
        for (Port port : { Port::Card, Port::Iwm })
        {
            Rig     rig     = MakeRig (port);
            size_t  trimmed = 0;



            rig.controller->GetSignals().SetMotorOffFlushCallback ([&] { trimmed = GetTrimmed (rig).size(); });
            WriteBytes (rig);
            rig.controller->Read (kMotorOff);
            rig.controller->Tick (kPastSpindown);

            Assert::IsFalse  (rig.controller->GetLines().IsMotorOn());
            Assert::AreEqual (size_t (1), trimmed, (port == Port::Card) ? L"a card" : L"a //c");
        }
    }


    TEST_METHOD (SelectingTheOtherDrive_EndsAWrite)
    {
        for (Port port : { Port::Card, Port::Iwm })
        {
            Rig  rig = MakeRig (port);



            rig.controller->Tick (kGapCycles);
            WriteBytes (rig);
            rig.controller->Read (kDrive2);
            AssertTrimmedAsWritten (rig);
        }
    }
};
