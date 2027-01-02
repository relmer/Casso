#pragma once

#include "Pch.h"

class DiagnosticReport;

enum class DriveHealth : Byte;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveGraphKind, DriveCheckGraph
//
//  The graph on a check's tile. A bar is a scale with a colored band for each
//  range of the result's health, and a marker at the measured value. Tracks is
//  a strip with the health of each track, from track 0. text has the findings
//  that aren't on the graph.
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveGraphKind : Byte
{
    None,
    Bar,
    Tracks
};



struct DriveGraphBand
{
    double       low    = 0.0;
    double       high   = 0.0;
    DriveHealth  health = DriveHealth {};
};



struct DriveGraphTick
{
    double        value = 0.0;
    std::wstring  text;
};



struct DriveCheckGraph
{
    DriveGraphKind               kind  = DriveGraphKind::None;
    double                       value = 0.0;
    std::wstring                 valueText;
    std::wstring                 lowText;
    std::wstring                 highText;
    std::vector<DriveGraphBand>  bands;
    std::vector<DriveGraphTick>  ticks;
    std::vector<DriveHealth>     tracks;
    std::wstring                 text;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckGraphs
//
//  The graph of a saved result: a bar for speed and alignment, and the tracks
//  for the stepper and read/write tests. A report with no result, and an
//  alignment whose centering can't be measured, have no graph.
//
////////////////////////////////////////////////////////////////////////////////

class DriveCheckGraphs
{
public:
    static constexpr double  kLowestRpm     = 296.0;
    static constexpr double  kHighestRpm    = 304.0;
    static constexpr double  kOffsetLimit   = 2.0;

    static DriveCheckGraph  Get (const DiagnosticReport & report);

private:
    static constexpr double  kPercent = 100.0;

    static HRESULT  GetSpeed     (const DiagnosticReport & report, DriveCheckGraph & outGraph);
    static HRESULT  GetStepper   (const DiagnosticReport & report, DriveCheckGraph & outGraph);
    static HRESULT  GetReadWrite (const DiagnosticReport & report, DriveCheckGraph & outGraph);
    static HRESULT  GetAlignment (const DiagnosticReport & report, DriveCheckGraph & outGraph);

    static void  RaiseTrack (std::vector<DriveHealth> & ioTracks, size_t track, DriveHealth health);
};
