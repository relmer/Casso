#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CassoLink/Session/TrackMeasures.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/TrackLayoutWriter.h"
#include "ProgramRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TrackMeasuresProgramTests
//
//  Measure track run by the program on an emulated //c, and the layouts the
//  host computes from its measures, against a WOZ built to known layouts.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (TrackMeasuresProgramTests)
{
public:

    using Image = std::vector<Byte>;

    //  The share of a turn from one track's sector 0 to the next's.
    static double  GetOffset (const TrackLayout & before, const TrackLayout & after)
    {
        double  share = (double) after.sector0 / after.bits - (double) before.sector0 / before.bits;



        return share < 0.0 ? share + 1.0 : share;
    }

    //  A WOZ built with sector 0 at a different place on each track, as a
    //  real disk's, measured track by track: each track's nibbles in a turn
    //  come back, and each offset from the track before is within 3 nibbles.
    TEST_METHOD (Measures_OfABuiltWoz_GiveBackItsLayouts)
    {
        static constexpr int        kBits          = 51244;
        static constexpr int        kNibbles       = 6337;
        static constexpr long long  kToleranceBits = 3 * 8;
        Image                                     sectors (NibbleFormat::kImageByteSize);
        std::vector<TrackLayout>                  built;
        std::vector<TrackLayout>                  measured;
        std::vector<CassoLinkHost::TrackMeasure>  measures;
        Image                                     woz;



        for (size_t at = 0; at < sectors.size(); at++)
        {
            sectors[at] = (Byte) (at * 13 + at / 256);
        }

        for (int track = 0; track < NibbleFormat::kTrackCount; track++)
        {
            built.push_back (TrackLayout { 0, kNibbles, kBits, (track * 30763LL + 4111) % kBits });
        }

        AssertSucceeded (TrackLayoutWriter::BuildWoz (sectors, built, woz));

        ProgramRig  rig (Image (NibbleFormat::kImageByteSize, 0));

        //  The measures are converted to bits at the nominal cell.
        rig.machine.GetRefs().diskController->SetDriveLag (false);

        AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (ProgramRig::kSlot, 0, "", DiskFormat::Woz, woz));

        for (int track = 0; track < NibbleFormat::kTrackCount; track++)
        {
            CassoLinkHost::TrackMeasure  measure;
            CassoLinkStatus              status;

            AssertSucceeded (rig.host->MeasureTrack (1, (Byte) track, measure, status));
            Assert::AreEqual ((Byte) 0, status.error);

            measures.push_back (measure);
        }

        measured = TrackMeasures::ToLayouts (measures, kBits);

        for (int track = 0; track < NibbleFormat::kTrackCount; track++)
        {
            const TrackLayout  & layout = measured[(size_t) track];

            Assert::IsTrue (std::abs (layout.nibbles - kNibbles) <= 2, std::format (L"Track {} has {} nibbles in a turn", track, layout.nibbles).c_str());
            Assert::AreEqual ((Byte) 0, layout.volume);

            if (track > 0)
            {
                long long  error = llround ((GetOffset (measured[(size_t) track - 1], layout) - GetOffset (built[(size_t) track - 1], built[(size_t) track])) * kBits);

                Assert::IsTrue (std::abs (error) <= kToleranceBits, std::format (L"Track {}'s offset is {} bits off", track, error).c_str());
            }
        }
    }
};
