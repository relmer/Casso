#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/ReadTestData.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ErrorArea
//
//  Unreadable sectors that are next to each other: the tracks they are on, and
//  the part of a turn they are in, clockwise from startTurn, which is from 0 up
//  to 1. sweep is the length of that part, no more than 1.
//
////////////////////////////////////////////////////////////////////////////////

struct ErrorArea
{
    int     firstTrack = 0;
    int     lastTrack  = 0;
    double  startTurn  = 0.0;
    double  sweep      = 0.0;
    int     count      = 0;

    int  GetTrackSpan () const { return lastTrack - firstTrack + 1; }
};





////////////////////////////////////////////////////////////////////////////////
//
//  ErrorKind
//
////////////////////////////////////////////////////////////////////////////////

enum class ErrorKind : Byte
{
    None,
    Line,
    Spot,
    Ring,
    Scattered
};





////////////////////////////////////////////////////////////////////////////////
//
//  ErrorPattern
//
//  Where the errors of a read test are on the disk. The unreadable sectors are
//  used, or the weak ones when every sector was read.
//
//  Sectors within kTrackReach tracks and kSectorReach sectors of each other
//  around the disk are one group. A group on kLineTracks tracks or more is a
//  line toward the hub, since the angles are the disk's and not the sector
//  numbers. Groups near a line, on its tracks, are part of its area, as a
//  crease or a magnet marks both sides of the same place. The pattern is the
//  one most of the errors are in, and Scattered when no pattern has them.
//
////////////////////////////////////////////////////////////////////////////////

class ErrorPattern
{
public:
    static constexpr int     kTrackReach   = 2;
    static constexpr double  kSectorReach  = 1.5;
    static constexpr int     kLineTracks   = 3;
    static constexpr int     kRingSectors  = 14;
    static constexpr double  kMaxLineSweep = 0.35;
    static constexpr double  kJoinTurn     = 0.25;
    static constexpr double  kMostShare    = 0.75;

    static ErrorPattern  Find (const ReadTestData & data);

    ErrorKind                       GetKind   () const { return m_kind; }
    const std::vector<ErrorArea>  & GetAreas  () const { return m_areas; }
    const std::vector<int>        & GetTracks () const { return m_tracks; }
    bool                            IsWeak    () const { return m_isWeak; }

private:
    static constexpr double  kSectorTurn = 1.0 / NibbleFormat::kSectorsPerTrack;

    struct Error
    {
        int     track = 0;
        double  turn  = 0.0;
        int     group = -1;
    };

    static void       FillGroup  (std::vector<Error> & ioErrors, size_t from, int group);
    static ErrorArea  MakeArea   (std::vector<Error> errors);
    static bool       AreNear    (const ErrorArea & line, const ErrorArea & other);
    static ErrorKind  Classify   (const std::vector<ErrorArea> & areas, int errors, int ringErrors);
    static bool       IsLine     (const ErrorArea & area) { return area.GetTrackSpan() >= kLineTracks && area.sweep <= kMaxLineSweep; }

    ErrorKind               m_kind   = ErrorKind::None;
    std::vector<ErrorArea>  m_areas;
    std::vector<int>        m_tracks;
    bool                    m_isWeak = false;
};

