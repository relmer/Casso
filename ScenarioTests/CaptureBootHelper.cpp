#include "Pch.h"

#include "CaptureBootHelper.h"
#include "DelayedByteStream.h"
#include "EhmTestHelper.h"
#include "GuestSession.h"
#include "TestMachine.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/ProgramRig.h"
#include "CassoLink/Session/CassoLinkCapture.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureBootHelper::GetBits
//
////////////////////////////////////////////////////////////////////////////////

std::vector<uint8_t> CaptureBootHelper::GetBits (const DiskImage & image, int quarterTrack)
{
    std::vector<uint8_t>  bits;
    int                   slot = image.ResolveQuarterTrack (quarterTrack);



    for (size_t at = 0; slot >= 0 && at < image.GetTrackBitCount (slot); at++)
    {
        bits.push_back (image.ReadBit (slot, at));
    }

    return bits;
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
    std::vector<Byte>          source  = GuestSession::FindGameImage (name);
    std::vector<Byte>          module;
    DiskImage                  original;
    DiskImage                  captured;
    CassoLinkCapture::Result   result;
    BootReport                 report;
    std::string                machine;
    std::vector<std::string>   missing;



    outFound  = 0;
    outTracks = 0;

    Assert::IsFalse (source.empty(), (std::wstring (name) + L" is in the game images").c_str());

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
        bool  hasData = !GetBits (original, quarter).empty();

        outTracks += hasData ? 1 : 0;
        outFound  += (hasData && !GetBits (captured, quarter).empty()) ? 1 : 0;
    }

    AssertSucceeded (BootCheck::Run (result.woz, DiskFormat::Woz, "Apple //e enhanced", {}, BuildFromFixtures, report, machine, missing));

    outVerdict = report.verdict;

    Logger::WriteMessage (std::format ("{} (seed {}): {} of {} whole tracks captured, {} weak, {} unstable, {} reads; boot {}\n", TextEncoding::WideToUtf8 (name), seed, outFound, outTracks,
                                       result.weak.size(), result.unstable.size(), result.reads, BootProbe::GetVerdictName (outVerdict)).c_str());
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
