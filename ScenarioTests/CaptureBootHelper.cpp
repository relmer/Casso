#include "Pch.h"

#include "CaptureBootHelper.h"
#include "DelayedByteStream.h"
#include "EhmTestHelper.h"
#include "GuestSession.h"
#include "TestMachine.h"
#include "CassoLink/CaptureTestTracks.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/ProgramPreload.h"
#include "CassoLink/ProgramRig.h"
#include "CassoLink/Session/CassoLinkCapture.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureBootHelper::GetBits
//
////////////////////////////////////////////////////////////////////////////////

CaptureBootHelper::Bits CaptureBootHelper::GetBits (const DiskImage & image, int quarterTrack)
{
    Bits  bits;
    int   slot = image.ResolveQuarterTrack (quarterTrack);



    for (size_t at = 0; slot >= 0 && at < image.GetTrackBitCount (slot); at++)
    {
        bits.push_back (image.ReadBit (slot, at));
    }

    return bits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureBootHelper::RequireGame
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> CaptureBootHelper::RequireGame (const wchar_t * name)
{
    std::vector<Byte>  source = GuestSession::FindGameImage (name);



    Assert::IsFalse (source.empty(), (std::wstring (name) + L" is missing. This test needs it in the Casso Disks folder in Documents.").c_str());

    return source;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureBootHelper::BuildFromFixtures
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CaptureBootHelper::BuildFromFixtures (const std::string & machineId, BootCheck::Built & outBuilt, std::string & outError)
{
    std::shared_ptr<TestMachine>  machine = std::make_shared<TestMachine> (machineId);



    outError.clear();

    outBuilt.builder = &machine->GetBuilder();
    outBuilt.host    = machine;

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureBootHelper::CaptureGame
//
//  A copy-protected disk captured raw on an emulated //c: returns how
//  many of its whole tracks with data are in the capture and how many
//  it has, and the capture's boot verdict. Its sectors aren't compared,
//  as its tracks aren't standard.
//  With a seed, each request is delayed (DelayedByteStream), so the reads
//  start at other angles.
//
////////////////////////////////////////////////////////////////////////////////

void CaptureBootHelper::CaptureGame (const wchar_t * name, uint32_t seed, int & outFound, int & outTracks, BootVerdict & outVerdict)
{
    std::vector<Byte>          source  = RequireGame (name);
    std::vector<Byte>          module;
    DiskImage                  original;
    DiskImage                  captured;
    CassoLinkCapture::Result   result;
    BootReport                 report;
    std::string                machine;
    std::vector<std::string>   missing;



    outFound  = 0;
    outTracks = 0;

    ProgramRig  rig (std::vector<Byte> (143360, 0));

    if (seed != 0)
    {
        rig.host = std::make_unique<CassoLinkHost> (std::make_shared<DelayedByteStream> (rig.machine, rig.stream, seed), rig.folder, [] () { return std::array<Byte, 4> {}; });
    }

    AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (ProgramRig::kSlot, 0, "", DiskFormat::Woz, source));
    AssertSucceeded (WozLoader::Load (source, original));
    AssertSucceeded (LinkProgram::BuildCaptureModule (module));
    AssertSucceeded (CassoLinkCapture::Capture (*rig.host, 1, module, "2026-11-17T00:00:00Z", {}, result));
    AssertSucceeded (WozLoader::Load (result.woz, captured));

    for (int quarter = 0; quarter <= CassoLinkCapture::kLastPosition; quarter += 4)
    {
        Bits  fromSource = GetBits (original, quarter);
        Bits  got        = GetBits (captured, quarter);
        bool  hasData    = !fromSource.empty();

        outTracks += hasData ? 1 : 0;
        outFound  += (hasData && !got.empty()) ? 1 : 0;

        if (hasData && !got.empty() && RotateTo (got, fromSource) != fromSource)
        {
            Logger::WriteMessage (std::format ("  track {}: source {} bits, capture {} bits, not a rotation\n", quarter / 4, fromSource.size(), got.size()).c_str());
        }
    }

    AssertSucceeded (BootCheck::Run (result.woz, DiskFormat::Woz, "Apple //e enhanced", {}, BuildFromFixtures, report, machine, missing));

    outVerdict = report.verdict;

    Logger::WriteMessage (std::format ("{} (seed {}): {} of {} whole tracks captured, {} weak, {} unstable, {} reads; boot {}\n", TextEncoding::WideToUtf8 (name), seed, outFound, outTracks,
                                       result.weak.size(), result.unstable.size(), result.reads, BootProbe::GetVerdictName (outVerdict)).c_str());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureBootHelper::BuildWoz
//
//  Each stream with the quarter tracks it is at.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> CaptureBootHelper::BuildWoz (const std::vector<std::pair<Bits, std::vector<int>>> & streams)
{
    std::vector<WozSyntheticTrack>  tracks;
    std::vector<Byte>               woz;



    for (const auto & [bits, quarters] : streams)
    {
        tracks.push_back (CaptureTestTracks::MakeTrack (bits, quarters));
    }

    AssertSucceeded (WozLoader::BuildSyntheticV21 (tracks, woz));

    return woz;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureBootHelper::CaptureTracks
//
//  The image's tracks are at track 0 and up on the disk captured, so only
//  they are read.
//
////////////////////////////////////////////////////////////////////////////////

void CaptureBootHelper::CaptureTracks (const DiskImage & original, int first, int last, uint32_t seed, Tracks & outTracks)
{
    std::map<int, std::vector<int>>                   quartersOf;
    std::vector<std::pair<Bits, std::vector<int>>>    streams;
    std::vector<Byte>                                 module;
    DiskImage                                         captured;
    CassoLinkCapture::Result                          result;
    int                                               end = (last - first) * kQuarters;



    for (int position = 0; position < end + kQuarters; position++)
    {
        int  slot = original.ResolveQuarterTrack (first * kQuarters + position);

        if (slot >= 0)
        {
            quartersOf[slot].push_back (position);
        }
    }

    for (const auto & [slot, quarters] : quartersOf)
    {
        streams.push_back ({ GetBits (original, first * kQuarters + quarters.front()), quarters });
    }

    ProgramRig  rig ({});

    AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (ProgramRig::kSlot, 0, "", DiskFormat::Woz, BuildWoz (streams)));
    rig.machine.GetCpu()->EnableTrace (0);
    ProgramPreload::Load (rig.machine, *rig.pcEnd);

    if (seed != 0)
    {
        rig.host = std::make_unique<CassoLinkHost> (std::make_shared<DelayedByteStream> (rig.machine, rig.stream, seed), rig.folder, [] () { return std::array<Byte, 4> {}; });
    }

    AssertSucceeded (LinkProgram::BuildCaptureModule (module));
    AssertSucceeded (CassoLinkCapture::Capture (*rig.host, 1, module, "2026-11-17T00:00:00Z", {}, result, last - first));
    AssertSucceeded (WozLoader::Load (result.woz, captured));

    outTracks       = Tracks();
    outTracks.first = first;
    outTracks.last  = last;
    outTracks.reads = result.reads;

    for (int position = 0; position <= end; position++)
    {
        Bits  track = GetBits (original, first * kQuarters + position);
        Bits  got   = GetBits (captured, position);

        if (!got.empty())
        {
            outTracks.streams[position] = track.empty() ? got : RotateTo (got, track);
        }
    }

    Logger::WriteMessage (std::format ("tracks {} to {} (seed {}): {} streams, {} weak, {} unstable, {} reads\n",
                                       first, last, seed, result.streams.size(), result.weak.size(), result.unstable.size(), result.reads).c_str());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureBootHelper::RotateTo
//
//  A captured track starts at any angle. The first s_kWindow bits of it that
//  are once in the image's track are the angle between the two. Empty when
//  no part of it is in the image's track.
//
////////////////////////////////////////////////////////////////////////////////

CaptureBootHelper::Bits CaptureBootHelper::RotateTo (const Bits & captured, const Bits & track)
{
    Bits    twice  = track;
    Bits    turned = captured;
    size_t  from   = 0;



    twice.insert (twice.end(), track.begin(), track.end());

    for (size_t at = 0; at + s_kWindow <= captured.size(); at += s_kWindow)
    {
        auto  window = captured.begin() + (ptrdiff_t) at;
        auto  end    = twice.begin() + (ptrdiff_t) (track.size() + s_kWindow - 1);
        auto  found  = std::search (twice.begin(), end, window, window + s_kWindow);

        if (found != end && std::search (found + 1, end, window, window + s_kWindow) == end)
        {
            from = (at + captured.size() - (size_t) (found - twice.begin()) % captured.size()) % captured.size();
            std::rotate (turned.begin(), turned.begin() + (ptrdiff_t) from, turned.end());
            return turned;
        }
    }

    return {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureBootHelper::ReplaceTracks
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> CaptureBootHelper::ReplaceTracks (const DiskImage & original, const Tracks & tracks)
{
    std::vector<std::pair<Bits, std::vector<int>>>  streams;
    std::map<int, size_t>                           keptAt;      // by the image's slot
    std::map<int, size_t>                           capturedAt;  // by the captured position
    int                                             low  = tracks.first * kQuarters;
    int                                             high = tracks.last  * kQuarters;



    for (int quarter = 0; quarter < DiskImage::kQuarterTrackCount; quarter++)
    {
        int                     slot     = original.ResolveQuarterTrack (quarter);
        int                     position = quarter - low;
        std::map<int, size_t> * places   = &keptAt;
        int                     key      = slot;

        if (slot < 0 && (quarter < low || quarter > high))
        {
            continue;
        }

        //  The quarter tracks beside the first and last tracks have those
        //  tracks' streams.
        position = (quarter < low  && slot == original.ResolveQuarterTrack (low))  ? 0          : position;
        position = (quarter > high && slot == original.ResolveQuarterTrack (high)) ? high - low : position;

        if (position >= 0 && position <= high - low)
        {
            places = &capturedAt;
            key    = position;

            if (!tracks.streams.contains (position))
            {
                continue;
            }
        }

        if (!places->contains (key))
        {
            (*places)[key] = streams.size();
            streams.push_back ({ places == &capturedAt ? tracks.streams.at (position) : GetBits (original, quarter), {} });
        }

        streams[places->at (key)].second.push_back (quarter);
    }

    return BuildWoz (streams);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureBootHelper::Boot
//
//  The run ends at the first slice BootProbe judges booted.
//
////////////////////////////////////////////////////////////////////////////////

BootVerdict CaptureBootHelper::Boot (const std::vector<Byte> & woz, TestMachine & machine)
{
    BootProbe::Limits  limits;
    BootReport         report;



    limits.bootedSlices = 1;
    machine.GetCpu()->EnableTrace (0);

    AssertSucceeded (BootProbe::Probe (machine, machine.GetBuilder(), woz, DiskFormat::Woz, limits, report));
    Logger::WriteMessage (std::format ("boot {}: {}\n", BootProbe::GetVerdictName (report.verdict), report.reason).c_str());

    return report.verdict;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureBootHelper::AssertTracksBoot
//
////////////////////////////////////////////////////////////////////////////////

void CaptureBootHelper::AssertTracksBoot (const wchar_t * name, int first, int last, std::span<const uint32_t> seeds)
{
    DiskImage  original;



    AssertSucceeded (WozLoader::Load (RequireGame (name), original));
    Assert::IsFalse (seeds.empty(), L"A capture was requested");

    for (uint32_t seed : seeds.first (s_kCapturesAllSeeds ? seeds.size() : 1))
    {
        Tracks        tracks;
        TestMachine   machine (BootCheck::kEnhanced);
        std::wstring  label = std::format (L"{} tracks {} to {} (seed {})", name, first, last, seed);

        CaptureTracks (original, first, last, seed, tracks);

        for (int position = 0; position <= (last - first) * kQuarters; position += kQuarters)
        {
            Assert::IsFalse (GetBits (original, first * kQuarters + position).empty(), (label + L": the image has the track").c_str());
            Assert::IsTrue  (tracks.streams.contains (position) && !tracks.streams.at (position).empty(), (label + L": the track is in the capture").c_str());
        }

        Assert::IsTrue (Boot (ReplaceTracks (original, tracks), machine) == BootVerdict::Booted, (label + L": the disk boots with the captured tracks").c_str());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureBootHelper::AssertCapturedAndBoots
//
//  A copy-protected disk captured, every whole track with data in the
//  capture, and the capture booted, as the disk is.
//
////////////////////////////////////////////////////////////////////////////////

void CaptureBootHelper::AssertCapturedAndBoots (const wchar_t * name, uint32_t seed)
{
    int           found   = 0;
    int           tracks  = 0;
    BootVerdict   verdict = BootVerdict::Unclear;
    std::wstring  label   = std::format (L"{} (seed {})", name, seed);



    CaptureGame (name, seed, found, tracks, verdict);

    Assert::AreEqual (tracks, found, (label + L": every whole track with data is in the capture").c_str());
    Assert::IsTrue   (verdict == BootVerdict::Booted, (label + L": the capture boots").c_str());
}
