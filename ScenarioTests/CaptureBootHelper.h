#pragma once

#include "Pch.h"

#include "Devices/Disk/DiskImage.h"
#include "DiskCheck/BootCheck.h"

class TestMachine;





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureBootHelper
//
//  A few tracks of a game image captured raw over the link from an emulated
//  //c, and the disk booted with those tracks from the capture and the others
//  from the image. The capture test classes use it.
//
////////////////////////////////////////////////////////////////////////////////

class CaptureBootHelper
{
public:
    using Bits = std::vector<uint8_t>;     // a track, a bit to a byte

    static constexpr int  kQuarters = DiskImage::kQuarterTracksPerWholeTrack;

    //  Tracks captured, from the image's track `first`: by quarter track
    //  from `first`, the stream at each position that has one, rotated to
    //  start where the image's track does.
    struct Tracks
    {
        int                  first = 0;
        int                  last  = 0;
        int                  reads = 0;
        std::map<int, Bits>  streams;
    };

    //  Empty for a position with no track.
    static Bits               GetBits                (const DiskImage & image, int quarterTrack);

    //  A game image's bytes; the test fails when the PC doesn't have it.
    static std::vector<Byte>  RequireGame            (const wchar_t * name);

    static HRESULT            BuildFromFixtures      (const std::string & machineId, BootCheck::Built & outBuilt, std::string & outError);

    //  The whole disk captured, and the capture's boot verdict.
    static void               CaptureGame            (const wchar_t * name, uint32_t seed, int & outFound, int & outTracks, BootVerdict & outVerdict);

    //  With a seed, each request is delayed (DelayedByteStream), so the reads
    //  start at other angles.
    static void               CaptureTracks          (const DiskImage & original, int first, int last, uint32_t seed, Tracks & outTracks);

    //  The WOZ of the image with the captured tracks in place of its tracks.
    static std::vector<Byte>  ReplaceTracks          (const DiskImage & original, const Tracks & tracks);

    static BootVerdict        Boot                   (const std::vector<Byte> & woz, TestMachine & machine);

    //  Each seed in Release, and the first in Debug, where a capture is slow.
    static void               AssertTracksBoot       (const wchar_t * name, int first, int last, std::span<const uint32_t> seeds);

    static void               AssertCapturedAndBoots (const wchar_t * name, uint32_t seed = 0);

private:
#ifdef NDEBUG
    static constexpr bool  s_kCapturesAllSeeds = true;
#else
    static constexpr bool  s_kCapturesAllSeeds = false;
#endif

    static constexpr size_t  s_kWindow = 512;      // the bits RotateTo matches

    static Bits               RotateTo               (const Bits & captured, const Bits & track);
    static std::vector<Byte>  BuildWoz               (const std::vector<std::pair<Bits, std::vector<int>>> & streams);
};
