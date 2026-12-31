#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestPageModel.h"
#include "../CassoLink/Diagnostics/AlignmentFixtures.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Diagnostics/QuarterTrackScan.h"
#include "CassoLink/Diagnostics/StepperTest.h"
#include "CassoLink/Diagnostics/TrackCaptureTest.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRunFixtures
//
//  Drive test page models in each state a test run ends in, built in memory.
//
////////////////////////////////////////////////////////////////////////////////

class DriveRunFixtures
{
public:
    enum class End { Complete, Canceled, Failed };

    static constexpr Byte  kBothDrives     = 0x03;
    static constexpr int   kSecondDrive    = 2;
    static constexpr Byte  kSlot           = 6;
    static constexpr int   kCaptureTrack   = 3;
    static constexpr int   kCaptureQuarter = 2;
    static constexpr int   kFailingSector  = 5;
    static constexpr int   kSheddingStep   = 2;
    static constexpr int   kVerifiedTrack  = 3;
    static constexpr Byte  kSteppedTrack   = 4;
    static constexpr Byte  kGoodFields     = 16;


    static CassoLinkStatus  MakeStatus (Byte error = CassoLinkHost::kErrorNone)
    {
        CassoLinkStatus  status;



        status.error = error;
        return status;
    }


    //  The speed test on drive 2 with two readings, ended as `end`.
    static DriveTestPageModel  MakeSpeed (End end)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        model.SelectIndex (1);
        model.SetSlot (kSlot);
        model.Start();
        model.AddReading (1000, 299.0);
        model.AddReading (2000, 301.0);

        Finish (model, end);
        return model;
    }


    //  The verify on drive 2 with the second pattern and the neighbor check,
    //  one track's results with a missing sector, ended as `end`.
    //  A verify of three passes whose failures on a track that passed the
    //  first pass rise to kSheddingFailures, so the oxide rule is met, left
    //  formatted as ProDOS with every track of that pass verified.
    static DriveTestPageModel  MakeShedding()
    {
        constexpr int  kThreePasses = 2;    // kPassChoices[2] is 3 passes
        constexpr int  kShedTrack   = 1;

        DriveTestPageModel                                           model;
        std::array<VerifyResult, TrackVerifyTest::kSectorsPerTrack>  results;



        model.SetDriveMap       (kBothDrives);
        model.SetSlot           (kSlot);
        model.SelectPassIndex   (kThreePasses);
        model.SelectLeaveFormat (DriveTestKind::Verify, (int) VerifyLeaveFormat::ProDos);
        model.StartVerify();

        for (int pass = 1; pass <= 3; pass++)
        {
            for (int track = 0; track < TrackVerifyTest::kTrackCount; track++)
            {
                results.fill (VerifyResult::Pass);

                for (int sector = 0; track == kShedTrack && sector < (pass - 1) * kSheddingStep; sector++)
                {
                    results[(size_t) sector] = VerifyResult::BadDataChecksum;
                }

                model.AddTrackResults (pass, track, results);
            }
        }

        results.fill (VerifyResult::Pass);

        for (int track = 0; track < TrackVerifyTest::kTrackCount; track++)
        {
            model.AddTrackResults (DriveTestPageModel::kLeavePass, track, results);
        }

        Finish (model, End::Complete);
        return model;
    }


    static DriveTestPageModel  MakeVerify (End end)
    {
        DriveTestPageModel                                                   model;
        std::array<VerifyResult, TrackVerifyTest::kSectorsPerTrack>          results;



        results.fill (VerifyResult::Pass);
        results[kFailingSector] = VerifyResult::Missing;

        model.SetDriveMap (kBothDrives);
        model.SelectIndex (1);
        model.SetSlot (kSlot);
        model.SelectPattern (2);
        model.SetNeighborCheck (true);
        model.StartVerify();
        model.AddTrackResults (1, kVerifiedTrack, results);

        Finish (model, end);
        return model;
    }


    //  The stepper test on drive 2 with track 4 read at each place it was
    //  tried, and its first quarter track read from above and below, ended as
    //  `end`.
    static DriveTestPageModel  MakeStepper (End end)
    {
        DriveTestPageModel  model;
        Byte                at    = (Byte) (kSteppedTrack * StepperTest::kPositionsPerTrack);



        model.SetDriveMap (kBothDrives);
        model.SelectIndex (1);
        model.SetSlot (kSlot);
        model.StartStepper();
        model.AddStepReplies ({ { kSteppedTrack, kGoodFields, at, kGoodFields, at, kGoodFields, at },
                                { at, kGoodFields, at, kGoodFields, at, kGoodFields, at,
                                      kGoodFields, at, kGoodFields, at, kGoodFields, at } });

        Finish (model, end);
        return model;
    }


    //  The alignment test on drive 2 with a head that is centered, or off
    //  center by `fromBelow` and `fromAbove` quarter steps, ended as `end`.
    static DriveTestPageModel  MakeAlignment (End end, double fromBelow = 0.0, double fromAbove = 0.0)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        model.SelectIndex (1);
        model.SetSlot (kSlot);
        model.StartAlignment();
        model.AddStepReplies (AlignmentFixtures::MakeReplies (AlignmentFixtures::MakeRun (fromBelow, fromAbove)));

        Finish (model, end);
        return model;
    }


    //  The alignment test on drive 2 with a disk it can't use.
    static DriveTestPageModel  MakeUnusableAlignment()
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        model.SelectIndex (1);
        model.SetSlot (kSlot);
        model.StartAlignment();
        model.AddStepReplies (AlignmentFixtures::MakeReplies (AlignmentFixtures::MakeUnusableRun()));

        Finish (model, End::Complete);
        return model;
    }


    //  The capture of track 3 plus a half on drive 2, ended as `end`.
    static DriveTestPageModel  MakeCapture (End end)
    {
        DriveTestPageModel  model;
        TrackCaptureResult  result;
        HRESULT             hr = S_OK;



        result.position    = kCaptureTrack * QuarterTrackScan::kPositionsPerTrack + kCaptureQuarter;
        result.woz         = { 0x57, 0x4F, 0x5A, 0x32 };
        result.nibbleCount = 6656;
        result.bitCount    = 51200;

        model.SetDriveMap (kBothDrives);
        model.SelectIndex (1);
        model.SetSlot (kSlot);
        model.SelectCaptureTrack (kCaptureTrack);
        model.SelectCaptureQuarter (kCaptureQuarter);
        model.StartCapture();

        hr = (end == End::Canceled) ? HRESULT_FROM_WIN32 (ERROR_CANCELLED) : (end == End::Failed) ? HRESULT_FROM_WIN32 (ERROR_INVALID_DATA) : S_OK;

        model.FinishCapture (hr, (end == End::Complete) ? result : TrackCaptureResult {});
        return model;
    }


private:
    static void  Finish (DriveTestPageModel & model, End end)
    {
        switch (end)
        {
            case End::Complete: model.Finish (S_OK, MakeStatus());                                          break;
            case End::Canceled: model.Finish (HRESULT_FROM_WIN32 (ERROR_CANCELLED), MakeStatus());          break;
            case End::Failed:   model.Finish (HRESULT_FROM_WIN32 (ERROR_NOT_CONNECTED), MakeStatus());      break;
        }
    }
};
