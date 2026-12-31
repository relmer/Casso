#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/AlignmentTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentFixtures
//
//  Alignment test runs built in memory: a head at an offset from the
//  center of each track, the CMDSTALIGNR payloads that make up a run, and a
//  disk with nothing the test can read.
//
////////////////////////////////////////////////////////////////////////////////

class AlignmentFixtures
{
public:
    static constexpr int  kFullFields = 64;


    //  A read at `head` quarter steps from the track's center: every field
    //  from the track up to 1.5 quarter steps away, every field from the
    //  neighbor past 2.5, and between them the neighbor's share rising
    //  linearly, as a real head changes between tracks close to halfway.
    static AlignRead  MakeRead (double head)
    {
        constexpr double  kChangeStart = 1.5;
        AlignRead         read;
        double            share        = std::clamp (std::fabs (head) - kChangeStart, 0.0, 1.0);
        int               away         = (int) std::lround (share * kFullFields);



        read.isMade      = true;
        read.prologues   = kFullFields;
        read.trackFields = kFullFields - away;

        (head > 0 ? read.higherFields : read.lowerFields) = away;

        return read;
    }


    //  A run of a drive whose head sits `fromBelow` quarter steps off center
    //  when it comes up to a position, and `fromAbove` when it comes down.
    //  Track 0 has no reads below it.
    static AlignmentRun  MakeRun (double fromBelow, double fromAbove)
    {
        AlignmentRun  run;



        AlignmentTest::InitRun (run);

        for (AlignTrack & track : run.tracks)
        {
            track.isTested = true;

            for (size_t offset = 0; offset < AlignTrack::kOffsetCount; offset++)
            {
                int  position = (int) offset - AlignmentTest::kHalfway;



                if (track.track == 0 && position < 0)
                {
                    continue;
                }

                track.fromBelow[offset] = MakeRead (position + fromBelow);
                track.fromAbove[offset] = MakeRead (position + fromAbove);
            }
        }

        run.track0Last = MakeRead (0.0);

        return run;
    }


    //  A run with no read made, which is a disk the test can't use.
    static AlignmentRun  MakeUnusableRun()
    {
        AlignmentRun  run;



        AlignmentTest::InitRun (run);

        return run;
    }


    //  The CMDSTALIGNR payloads of a run: a track's reads for each test
    //  track, then the read of track 0 at the end.
    static std::vector<std::vector<Byte>>  MakeReplies (const AlignmentRun & run)
    {
        std::vector<std::vector<Byte>>  replies;
        std::vector<Byte>               area;
        std::vector<Byte>               payload;



        AlignmentTest::BuildResults (run, 1, 6, 1, area);

        for (size_t index = 0; index < AlignmentTest::kTrackCount; index++)
        {
            size_t  at = AlignmentTest::kOffsetTracks + index * AlignmentTest::kTrackSize;



            payload.assign (1, (Byte) AlignmentTest::kTestTracks[index]);
            payload.insert (payload.end(), area.begin() + (std::ptrdiff_t) at, area.begin() + (std::ptrdiff_t) (at + AlignmentTest::kTrackSize));

            replies.push_back (payload);
        }

        payload.assign (1, AlignmentTest::kEndTrack);
        payload.insert (payload.end(), area.begin() + (std::ptrdiff_t) AlignmentTest::kOffsetTrack0,
                        area.begin() + (std::ptrdiff_t) (AlignmentTest::kOffsetTrack0 + AlignmentTest::kReadSize));

        replies.push_back (payload);

        return replies;
    }
};
