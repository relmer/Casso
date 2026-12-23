#pragma once

#include "Pch.h"

#include "CassoLink/CassoLinkHost.h"
#include "Machines/Apple2/Common/TrackLayoutWriter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TrackMeasures
//
//  A disk's track layouts from Measure track on each track, in order from
//  track 0, for TrackLayoutWriter. bitsPerTurn is the drive's revolution in
//  cycles over 4, a bit's cycles on an emulated drive.
//
//  Track 0's sector 0 begins at bit 0. Each later track's begins the share
//  of a turn after the track before's that the step's time covers, kStepBits
//  of bitsPerTurn, plus the share of the nibbles counted from the step. A
//  track's bits are its nibbles at TrackLayoutWriter's default bits for a
//  nibble: the disk's length, whatever the speed of the drive that read
//  it. A drive 2% slow has 2% more of its bits in a turn, not the disk.
//  The program reads past a nibble or two after each address field it
//  compares, so kTurnNibbles is added to the nibbles it counts in a turn.
//  The step takes kStepCycles on every Apple and in every build of the
//  program, a //c Plus and a IIgs included, as the measure module steps the
//  arm with its cycles counted at 1 MHz. kReadBits and kTurnNibbles are
//  calibrated on an emulated //c so that a WOZ TrackLayoutWriter
//  builds from a disk's measures measures as the disk did. Against a raw
//  capture of Wizardry I's boot disk, the offsets are within 8 nibbles of
//  the capture's, around a constant 11. Pure: no I/O, no Win32.
//
////////////////////////////////////////////////////////////////////////////////

class TrackMeasures
{
public:
    static std::vector<TrackLayout>  ToLayouts (const std::vector<CassoLinkHost::TrackMeasure> & measures, int bitsPerTurn);

    //  A turn's bits on a drive with this revolution; kDefaultBits for none
    //  or for one far from 300 rpm.
    static int  GetBitsPerTurn (double revolutionMs);

    static constexpr int        kCyclesPerBit = 4;
    static constexpr uint64_t   kStepCycles   = 50342;        // a call of msstep in the measure module, from its JSR to its RTS
    static constexpr long long  kReadBits     = 45;           // from sector 0's field to the step, and from the step to the first nibble counted
    static constexpr long long  kStepBits     = (long long) kStepCycles / kCyclesPerBit + kReadBits;
    static constexpr int        kTurnNibbles  = 4;
    static constexpr double     kCyclesPerMs  = 1020.484;     // the Apple's clock
    static constexpr double     kNominalMs    = 200.0;        // a revolution at 300 rpm
    static constexpr double     kMaxDeviation = 0.05;
};
