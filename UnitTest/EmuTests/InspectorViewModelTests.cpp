#include "Pch.h"

#include "../EhmTestHelper.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Devices/Disk/Inspector/DiskAnalyzer.h"
#include "Devices/Disk/Inspector/TrackAnalyzer.h"
#include "Ui/DiskInspector/InspectorViewModel.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorViewModelTests
//
//  Selection (FR-038, FR-039), the platter's zoom and pan (FR-025), and the
//  state lasting only while the window shows one disk (FR-080).
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (InspectorViewModelTests)
{
public:

    static void AnalyzeDsk (DiskAnalysis & out)
    {
        vector<Byte>  sectors (NibbleFormat::kImageByteSize, 0);
        DiskImage     image;



        AssertSucceeded (Nibblizer::NibblizeDsk (sectors, image));
        DiskAnalyzer::Analyze (DiskCopy::MakeFromImage (image, 7, "test", 0, false), DecodeSettings::MakeStandard(), out);
    }



    //  The analysis is built once for the class. Each test copies it.
    static const DiskAnalysis & GetDsk()
    {
        static DiskAnalysis  s_analysis;
        static bool          s_isBuilt  = false;



        if (!s_isBuilt)
        {
            AnalyzeDsk (s_analysis);
            s_isBuilt = true;
        }

        return s_analysis;
    }



    TEST_CLASS_INITIALIZE (BuildSharedInput)
    {
        (void) GetDsk();
    }



    TEST_METHOD (ATrackChosenOnItsOwnSelectsItsFirstSectorInPassingOrder)
    {
        DiskAnalysis        analysis;
        InspectorViewModel  model;



        analysis = GetDsk();
        model.SetDisk     (7);
        model.SetAnalysis (&analysis);
        model.SelectQuarterTrack (4 * 17);

        Assert::AreEqual (68, model.GetQuarterTrack());
        Assert::IsNotNull (model.GetSector());
        Assert::AreEqual (0, model.GetSector()->passingIndex);

        model.SelectQuarterTrack (DiskImage::kQuarterTrackCount - 1);
        Assert::AreEqual (analysis.entries[DiskImage::kQuarterTrackCount - 1].slot < 0, model.GetSector() == nullptr, L"a quarter track that plays no record has no sector");
    }



    TEST_METHOD (ATrackWithNoStandardSectorsShowsWholeInTheStrip)
    {
        DiskAnalysis                    analysis;
        DiskAnalysis                    pending;
        InspectorViewModel              model;
        int                             slot   = 0;
        std::shared_ptr<TrackAnalysis>  track;



        analysis = GetDsk();
        slot                  = analysis.entries[0].slot;
        track                 = std::make_shared<TrackAnalysis> (*analysis.tracks[slot]);
        track->sectorsFound   = 0;
        analysis.tracks[slot] = track;

        model.SetDisk     (7);
        model.SetAnalysis (&pending);
        Assert::AreEqual (InspectorViewModel::kDefaultStripSpan, model.GetStripSpan(), L"no track analyzed yet");

        model.SetAnalysis (&analysis);
        Assert::AreEqual (1.0, model.GetStripSpan(), L"the first track, once analyzed");

        model.SelectQuarterTrack (8);
        Assert::AreEqual (InspectorViewModel::kDefaultStripSpan, model.GetStripSpan(), L"a track with sectors returns to the usual span");

        model.SelectQuarterTrack (0);
        Assert::AreEqual (1.0, model.GetStripSpan(), L"a track chosen later");
    }



    TEST_METHOD (RangesExtendFromWhereTheyStartedInEitherDirection)
    {
        DiskAnalysis        analysis;
        InspectorViewModel  model;



        analysis = GetDsk();
        model.SetDisk     (7);
        model.SetAnalysis (&analysis);
        model.SelectNibbles (0, 100, 1);
        model.ExtendNibbles (110);

        Assert::AreEqual (100, model.GetFirstNibble());
        Assert::AreEqual (11,  model.GetNibbleCount());

        model.ExtendNibbles (95);

        Assert::AreEqual (95, model.GetFirstNibble(), L"back past the start, the range turns around it");
        Assert::AreEqual (6,  model.GetNibbleCount());

        model.SelectAllNibbles();

        Assert::AreEqual (0, model.GetFirstNibble());
        Assert::AreEqual (static_cast<int> (model.GetTrack()->framed.nibbles.size()), model.GetNibbleCount());
    }



    TEST_METHOD (BytesSelectWithinTheSectorAndClearWithANewSector)
    {
        DiskAnalysis        analysis;
        InspectorViewModel  model;



        analysis = GetDsk();
        model.SetDisk     (7);
        model.SetAnalysis (&analysis);
        model.SelectSector (0, 2);
        model.SelectBytes  (0x40, 1, true);
        model.ExtendBytes  (0x3C);

        Assert::AreEqual (0x3C, model.GetFirstByte());
        Assert::AreEqual (5,    model.GetByteCount());
        Assert::IsTrue   (model.IsTextColumn());

        model.SelectAllBytes();
        Assert::AreEqual (256, model.GetByteCount());

        model.SelectSector (0, 3);
        Assert::AreEqual (0, model.GetByteCount());
    }


    TEST_METHOD (ClickingANibbleSelectsItsSector)
    {
        DiskAnalysis           analysis;
        InspectorViewModel     model;
        const TrackAnalysis *  track    = nullptr;
        int                    nibble   = 0;



        analysis = GetDsk();
        model.SetDisk     (7);
        model.SetAnalysis (&analysis);
        model.SelectQuarterTrack (0);

        track  = model.GetTrack();
        nibble = track->fields[track->sectors[5].dataField].bodyNibble + 10;
        model.SelectNibbles (0, nibble, 1);

        Assert::AreEqual (5, model.GetSectorIndex());
        Assert::AreEqual (nibble, model.GetFirstNibble());
    }



    TEST_METHOD (ARangeFromAGapSelectsTheSectorItRunsIntoAndItsBytes)
    {
        DiskAnalysis           analysis;
        InspectorViewModel     model;
        const TrackAnalysis *  track = nullptr;
        int                    first = 0;
        int                    end   = 0;
        int                    bytes = -1;
        int                    count = 0;



        analysis = GetDsk();
        model.SetDisk     (7);
        model.SetAnalysis (&analysis);
        model.SelectQuarterTrack (0);

        //  From the gap before sector 1's address field into its data, past the
        //  86 nibbles that have only the bytes' low bits.
        track = model.GetTrack();
        first = track->fields[track->sectors[1].addressField].firstNibble - 2;
        end   = track->fields[track->sectors[1].dataField].bodyNibble + 120;
        model.SelectNibbles (0, first, end - first);

        Assert::AreEqual (1, model.GetSectorIndex(), L"the range runs into sector 1");
        Assert::IsTrue   (model.GetBytesOfNibbles (bytes, count), L"and covers some of its bytes");
        Assert::IsTrue   (bytes == 0 && count > 0);
    }



    TEST_METHOD (ReanalysisKeepsTheSectorNearestTheSameCell)
    {
        DiskAnalysis        analysis;
        DiskAnalysis        again;
        InspectorViewModel  model;



        analysis = GetDsk();
        again = GetDsk();

        //  A new analysis object for each record, as a reanalysis makes.
        for (std::shared_ptr<const TrackAnalysis> & track : again.tracks)
        {
            track = track ? std::make_shared<const TrackAnalysis> (*track) : track;
        }

        model.SetDisk     (7);
        model.SetAnalysis (&analysis);
        model.SelectSector (8, 9);

        model.SetAnalysis (&again);
        Assert::AreEqual (9, model.GetSectorIndex());

        model.SetDisk (8);
        Assert::AreEqual (0, model.GetQuarterTrack(), L"another disk starts over");
        Assert::AreEqual (-1, model.GetSectorIndex());
    }



    TEST_METHOD (ZoomKeepsThePointUnderThePointerAndFitRecenters)
    {
        InspectorViewModel           model;
        InspectorViewModel::Point    anchor   = { 0.5, -0.5 };
        InspectorViewModel::Point    before;
        InspectorViewModel::Point    after;



        model.ZoomAbout (4.0, anchor);
        Assert::AreEqual (4.0, model.GetZoom());

        before = model.GetDiskPoint (0, 0.1);
        model.ZoomAbout (8.0, before);
        after  = model.GetDiskPoint (0, 0.1);

        Assert::AreEqual (before.x, after.x, 1e-9);
        Assert::AreEqual (before.y, after.y, 1e-9);

        model.ZoomAbout (1000000.0, anchor);
        Assert::AreEqual (InspectorViewModel::kMaxZoom, model.GetZoom());
        Assert::IsTrue   (InspectorViewModel::kMaxZoom >= 600.0, L"the platter zooms to at least 600 times");

        model.ZoomAbout (0.5, anchor);
        Assert::IsTrue (model.IsAtFit());
        Assert::AreEqual (0.0, model.GetPan().x);
        Assert::AreEqual (0.0, model.GetPan().y);
    }



    TEST_METHOD (SetViewTakesAnotherModelsZoomAndPan)
    {
        InspectorViewModel  a;
        InspectorViewModel  b;



        a.ZoomAbout (6.0, { 0.4, -0.3 });
        b.SetView (a.GetView());

        Assert::AreEqual (a.GetZoom(),  b.GetZoom());
        Assert::AreEqual (a.GetPan().x, b.GetPan().x, 1e-12);
        Assert::AreEqual (a.GetPan().y, b.GetPan().y, 1e-12);

        b.SetView ({ 0.25, { 3.0, 3.0 } });
        Assert::IsTrue (b.IsAtFit(), L"a zoom below fit is fit");
    }



    TEST_METHOD (PanningStopsWithTheDisksEdgeAtTheCenter)
    {
        InspectorViewModel  model;



        model.PanBy ({ 5.0, 0.0 });
        Assert::AreEqual (0.0, model.GetPan().x, L"no pan at fit");

        model.ZoomAbout (3.0, { 0.0, 0.0 });
        model.PanBy ({ 50.0, -50.0 });

        Assert::AreEqual ( 3.0, model.GetPan().x);
        Assert::AreEqual (-3.0, model.GetPan().y);
    }



    TEST_METHOD (ASelectionMovesTheStripButNotThePlatter)
    {
        DiskAnalysis                analysis;
        InspectorViewModel          model;
        InspectorViewModel::Point   pan;



        analysis = GetDsk();
        model.SetDisk     (7);
        model.SetAnalysis (&analysis);
        model.ZoomAbout   (50.0, model.GetDiskPoint (0, 0.0));
        pan = model.GetPan();
        model.SelectSector (0, 8);

        Assert::AreEqual (50.0,  model.GetZoom(), L"the zoom does not change");
        Assert::AreEqual (pan.x, model.GetPan().x, L"no pan before a flight");
        Assert::AreEqual (pan.y, model.GetPan().y);
        Assert::IsTrue   (model.GetStripStart() > 0.25, L"the strip moved to the sector");
    }



    //  The chord's middle at the center, and the chord three quarters of the
    //  line through the center along it, edge to edge.
    TEST_METHOD (AChordViewCentersTheChordAtThreeQuartersOfTheView)
    {
        InspectorViewModel::View  level    = InspectorViewModel::GetChordView ({ -0.1, 0.5 }, { 0.1, 0.5 });
        InspectorViewModel::View  diagonal = InspectorViewModel::GetChordView ({ 0.0, 0.0 }, { 0.1, 0.1 });
        InspectorViewModel::View  huge     = InspectorViewModel::GetChordView ({ -0.9, 0.0 }, { 0.9, 0.0 });



        Assert::AreEqual ( 7.5,  level.zoom,  1e-9, L"0.2 wide fills 1.5 of the 2 across");
        Assert::AreEqual ( 0.0,  level.pan.x, 1e-9);
        Assert::AreEqual (-3.75, level.pan.y, 1e-9);
        Assert::AreEqual (-0.75, level.pan.x + level.zoom * -0.1, 1e-9, L"the chord's ends at -0.75 and 0.75");

        Assert::AreEqual (15.0,  diagonal.zoom, 1e-9, L"along the diagonal, the line is corner to corner");
        Assert::AreEqual (-0.75, diagonal.pan.x, 1e-9);

        Assert::AreEqual (1.0, huge.zoom, L"a chord too long gets the view at fit");
        Assert::AreEqual (0.0, huge.pan.x);
    }



    //  Between two views the zoom moves evenly in scale about the point both
    //  put in the same place; at one zoom the pan moves evenly.
    TEST_METHOD (TheViewBetweenTwoZoomsAboutTheirSharedPoint)
    {
        InspectorViewModel::View  fit;
        InspectorViewModel::View  to   = { 4.0, { -2.0, 1.0 } };
        InspectorViewModel::View  half = InspectorViewModel::GetBetweenView (fit, to, 0.5);
        InspectorViewModel::View  end  = InspectorViewModel::GetBetweenView (fit, to, 1.0);
        InspectorViewModel::View  pan  = InspectorViewModel::GetBetweenView ({ 2.0, { 0.0, 0.0 } }, { 2.0, { 1.0, -1.0 } }, 0.25);
        double                    dX   = (to.pan.x - fit.pan.x) / (fit.zoom - to.zoom);



        Assert::AreEqual (2.0,  half.zoom, 1e-9, L"halfway in scale from 1 to 4");
        Assert::AreEqual (fit.pan.x + fit.zoom * dX, half.pan.x + half.zoom * dX, 1e-9, L"the shared point does not move");
        Assert::AreEqual (to.pan.x, end.pan.x, 1e-9);
        Assert::AreEqual (to.pan.y, end.pan.y, 1e-9);
        Assert::AreEqual (0.25, pan.pan.x, 1e-9);
        Assert::AreEqual (2.0,  pan.zoom);
    }



    //  The middle of the box around a sector's piece of its ring, whose
    //  edges lie halfway to the rings either side.
    static InspectorViewModel::Point GetSectorBoxMiddle (const InspectorViewModel & model, int quarterTrack, double start, double end)
    {
        double  left   = DBL_MAX;
        double  top    = DBL_MAX;
        double  right  = -DBL_MAX;
        double  bottom = -DBL_MAX;



        for (double turn : { start, end })
        {
            InspectorViewModel::Point  on = model.GetDiskPoint (quarterTrack, turn);

            for (int side : { -1, 1 })
            {
                InspectorViewModel::Point  next = model.GetDiskPoint (quarterTrack + side, turn);
                double                     x    = (on.x + next.x) / 2;
                double                     y    = (on.y + next.y) / 2;

                left   = std::min (left, x);
                top    = std::min (top, y);
                right  = std::max (right, x);
                bottom = std::max (bottom, y);
            }
        }

        return { (left + right) / 2, (top + bottom) / 2 };
    }



    TEST_METHOD (AFlightGoesOutOnlyAsFarAsItMustThenInToTheSector)
    {
        DiskAnalysis               analysis;
        InspectorViewModel         model;
        InspectorViewModel::Point  point;
        double                     end      = 0;
        double                     start    = 0;
        double                     previous = 0;
        double                     least    = InspectorViewModel::kMaxZoom;
        bool                       isIn     = false;
        constexpr double           kLeg     = InspectorViewModel::kFlightLegMs;



        analysis = GetDsk();
        model.SetDisk     (7);
        model.SetAnalysis (&analysis);
        model.ZoomAbout   (4.0, model.GetDiskPoint (68, 0.0));
        model.SelectSector (0, 8);
        model.StartFlight (1000.0);

        //  Out, then in, never turning back on the way.
        for (double at = 1000.0; at < 1000.0 + 2 * kLeg; at += kLeg / 50)
        {
            previous = model.GetZoom();
            Assert::IsTrue (model.StepFlight (at));
            least    = std::min (least, model.GetZoom());
            isIn     = isIn || model.GetZoom() > previous + 1e-9;

            Assert::IsTrue (!isIn || model.GetZoom() >= previous - 1e-9, L"no zooming out once zooming in");
        }

        Assert::IsTrue  (least < 4.0,  L"out from where it started");
        Assert::IsTrue  (least >= 1.0, L"never past the whole disk");
        Assert::IsFalse (model.StepFlight (1000.0 + 2 * kLeg), L"landed");

        start = model.GetSelectionTurn (end);
        end   = (end < start) ? end + 1.0 : end;
        point = GetSectorBoxMiddle (model, 0, start, end);

        Assert::IsTrue (model.GetZoom() > 1.0, L"zoomed in on the sector");
        Assert::IsTrue (std::abs (point.x) < 1e-6 && std::abs (point.y) < 1e-6, L"the middle of its piece of the ring at the center, on the outermost ring");

        model.StartFlight (5000.0);
        model.PanBy ({ 0.1, 0.0 });
        Assert::IsFalse (model.IsFlying(), L"a pan ends a flight");
    }



    TEST_METHOD (AFlightToTheNextSectorZoomsOutOnlyALittle)
    {
        DiskAnalysis        analysis;
        InspectorViewModel  model;
        double              least = InspectorViewModel::kMaxZoom;
        constexpr double    kLeg  = InspectorViewModel::kFlightLegMs;



        analysis = GetDsk();
        model.SetDisk      (7);
        model.SetAnalysis  (&analysis);
        model.SelectSector (0, 0);
        model.StartFlight  (0.0);
        model.StepFlight   (4 * kLeg);

        model.SelectSector (0, 1);
        model.StartFlight  (10000.0);

        for (double at = 10000.0; at <= 10000.0 + 2 * kLeg; at += kLeg / 50)
        {
            model.StepFlight (at);
            least = std::min (least, model.GetZoom());
        }

        Assert::IsTrue  (least > 2.0, L"nowhere near the whole disk");
        Assert::IsFalse (model.IsFlying());
    }


    TEST_METHOD (WhenTheMotorStopsThePlatterCoastsToAStop)
    {
        InspectorViewModel  model;
        constexpr double    kCoast = InspectorViewModel::kCoastMs;
        constexpr double    kSpeed = InspectorViewModel::kTurnsPerMs;
        constexpr double    kAngle = 0.125;



        model.StepCoast (0.0, true);
        model.StepCoast (0.0, false);
        Assert::IsTrue (model.IsCoasting());

        model.StepCoast (kCoast / 2, false);
        Assert::AreEqual (kAngle + kSpeed * (kCoast / 2 - kCoast / 8), model.GetHeadTurn (kAngle), 1e-9, L"three quarters of full speed's distance by halfway");

        model.StepCoast (kCoast, false);
        Assert::AreEqual (kAngle + kSpeed * kCoast / 2, model.GetHeadTurn (kAngle), 1e-9, L"half of full speed's distance in all");
        Assert::IsFalse  (model.IsCoasting());

        model.StepCoast (2 * kCoast, false);
        Assert::AreEqual (kAngle + kSpeed * kCoast / 2, model.GetHeadTurn (kAngle), 1e-9, L"stopped");

        model.StepCoast (3 * kCoast, true);
        Assert::AreEqual (kAngle, model.GetHeadTurn (kAngle), 1e-9, L"back at the drive's angle once it turns");
    }


    TEST_METHOD (TheHeadStaysAtSixOClockAtFitWhetherTheDiskTurnsCoastsOrIsStopped)
    {
        InspectorViewModel  model;
        constexpr double    kCoast = InspectorViewModel::kCoastMs;
        constexpr double    kAngle = 0.125;



        //  Where the head is drawn: its turn on the disk plus the platter's.
        auto  getSide = [&] () { return model.GetHeadTurn (kAngle) + model.GetRotation(); };

        model.FollowDrive (kAngle);
        Assert::AreEqual (InspectorViewModel::kHeadSide, getSide(), 1e-9, L"before the drive has turned");

        model.StepCoast   (0.0, true);
        model.FollowDrive (kAngle);
        Assert::AreEqual  (InspectorViewModel::kHeadSide, getSide(), 1e-9, L"while the drive turns");

        for (double now : { 0.0, kCoast / 4, kCoast / 2, kCoast, 2 * kCoast })
        {
            model.StepCoast   (now, false);
            model.FollowDrive (kAngle);
            Assert::AreEqual  (InspectorViewModel::kHeadSide, getSide(), 1e-9, L"through the coast and after it");
        }
    }


    TEST_METHOD (RefitCentersTheSelectionOnAZoomedPlatterAndLeavesAPlatterAtFit)
    {
        InspectorViewModel         model;
        DiskAnalysis               analysis;
        double                     start = 0;
        double                     end   = 0;
        InspectorViewModel::Point  a;
        InspectorViewModel::Point  b;



        analysis = GetDsk();
        model.SetDisk      (7);
        model.SetAnalysis  (&analysis);
        model.SelectSector (0, 2);

        model.SetTilt        (0.5);
        model.RefitSelection();
        Assert::AreEqual     (1.0, model.GetView().zoom, 1e-9);

        model.ZoomAbout   (4.0, {});
        model.PanBy       ({ 0.5, 0.5 });
        model.SetTilt        (0.75);
        model.RefitSelection();

        start = model.GetSelectionTurn (end);
        a     = model.GetDiskPoint (0, start);
        b     = model.GetDiskPoint (0, (end < start) ? end + 1.0 : end);

        Assert::AreEqual (0.0, (a.x + b.x) / 2, 1e-9);
        Assert::AreEqual (0.0, (a.y + b.y) / 2, 1e-9);
    }


    TEST_METHOD (SelectedBytesNarrowTheSelectionToTheirNibbles)
    {
        InspectorViewModel  model;
        DiskAnalysis        analysis;
        double              sectorStart = 0;
        double              sectorEnd   = 0;
        double              byteStart   = 0;
        double              byteEnd     = 0;



        analysis = GetDsk();
        model.SetDisk      (7);
        model.SetAnalysis  (&analysis);
        model.SelectSector (0, 2);

        sectorStart = model.GetSelectionTurn (sectorEnd);

        model.SelectBytes (0x10, 4, false);

        byteStart = model.GetSelectionTurn (byteEnd);

        Assert::IsTrue (byteStart > sectorStart);
        Assert::IsTrue (byteEnd > byteStart);
        Assert::IsTrue (byteEnd < sectorEnd);
    }
};
