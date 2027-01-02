#include "Pch.h"

#include "CassoLink/Session/CassoLinkCapture.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Session/CaptureStamp.h"
#include "CassoLink/Session/CaptureStream.h"
#include "CassoLink/Session/CassoLinkDiskTransfer.h"
#include "CassoLink/Session/TrackCrosstalk.h"
#include "Devices/Disk/DiskFieldFormat.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/Rw18Format.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "CassoLink/LinkProgram.h"
#include "Update/ZipArchive.h"
#include "Version.h"

#include "BuildCommit.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::Capture
//
//  The whole tracks first, so each other position has its neighbors'
//  streams to compare its first read with, and so the gaps to read are
//  known.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkCapture::Capture (CassoLinkHost & host, Byte drive, std::span<const Byte> module, const std::string & imageDate,
                                   const ProgressFn & progress, Result & outResult, int lastTrack, const StopFn & stop)
{
    HRESULT                hr        = S_OK;
    HRESULT                built     = S_OK;
    std::vector<Position>  positions;
    std::vector<bool>      standard;
    std::map<int, Stream>  wholes;     // each whole track's stream, made once for pass 2
    int                    last      = std::clamp (lastTrack, 0, kTracks - 1) * 4;
    Run                    run       { host, drive, module, progress, outResult };
    auto                   whole     = [&positions, &wholes] (int position) -> const Stream &
    {
        auto  found    = wholes.find (position);
        bool  unstable = false;

        if (found == wholes.end())
        {
            found = wholes.emplace (position, Stream()).first;
            MakeStream (positions[(size_t) position / 4], found->second, unstable);
        }

        return found->second;
    };



    outResult               = Result();
    outResult.captureModule = (module.size() > s_kModuleVersionAt) ? module[s_kModuleVersionAt] : 0;
    run.started             = GetTickCount64();
    run.stop    = stop;
    run.planned = (last / 4 + 1) * kWholeReads;
    run.tracks  = last / 4 + 1;

    for (int position = 0; position <= last; position += 4)
    {
        Position  read;
        Stream    previous;
        bool      unstable      = false;
        bool      made          = false;
        bool      isStandard    = false;
        bool      unsure        = false;
        bool      needsZeroBits = false;
        bool      plain         = false;
        int       before        = run.done;

        //  Each whole track after the first waits on a marker on the one
        //  before, so the tracks can be placed relative to each other. The
        //  first waits on a marker on itself, so the drive's revolution can
        //  be timed (TimeRevolution).
        if (positions.empty())
        {
            read.syncFrom = position;
        }
        else
        {
            hr = Analyze (run, [&] () { made = MakeStream (positions.back(), previous, unstable); });
            CHR (hr);
        }

        if (made)
        {
            FindMarker (previous.bytes, read.syncMarker);
            read.syncFrom = read.syncMarker.empty() ? -1 : positions.back().position;
            wholes.emplace (positions.back().position, std::move (previous));
        }

        hr = ReadPosition (run, position, kWholeReads, read);
        CHR (hr);

        hr = Analyze (run, [&] () { isStandard = IsStandardTrack (read); });
        CHR (hr);

        hr = Analyze (run, [&] () { unsure = IsUnsure (read, isStandard); needsZeroBits = NeedsZeroBitReads (read); });
        CHR (hr);

        //  A plain track's whole reads settle its stream, so it isn't read
        //  again.
        hr = Analyze (run, [&] () { plain = IsPlainTrack (read); });
        CHR (hr);

        if (!plain && needsZeroBits)
        {
            hr = ReadZeroBits (run, read);
            CHR (hr);
        }
        else if (!plain && unsure)
        {
            hr = ReadUnsure (run, isStandard, read);
            CHR (hr);
        }

        if (!plain)
        {
            hr = ReadUnsettled (run, read);
            CHR (hr);
        }

        run.isIwm = run.isIwm || needsZeroBits;

        standard.push_back (isStandard);
        positions.push_back (std::move (read));

        run.tracksDone++;
        run.trackReads += run.done - before;

        //  The gap below this track is read when either track beside it isn't
        //  standard, so its three positions count as soon as both are known.
        if (standard.size() >= 2 && !(standard[standard.size() - 2] && standard.back()))
        {
            run.planned += 3;
            run.gaps    += 3;
        }
    }

    run.pass = 2;

    for (int position = 1; position <= last; position++)
    {
        Position  read;
        Stream    stream;
        bool      unstable = false;
        bool      separate = false;
        int       lower    = position / 4 * 4;
        int       upper    = std::min (lower + 4, last);

        if (position % 4 == 0)
        {
            continue;
        }

        outResult.betweenTotal++;

        if (standard[(size_t) lower / 4] && standard[(size_t) upper / 4])
        {
            continue;
        }

        outResult.betweenRead++;

        read = Position();

        int  before = run.done;

        hr = ReadPosition (run, position, 1, read);
        CHR (hr);

        //  A position with a separate stream is read again. So is a half
        //  track with any stream: a head there is as far from one whole track
        //  as from the other, so a stream that repeats may have been written
        //  there, as each arc of Choplifter's spiral is, and one read of it
        //  has nothing to correct a misread byte from.
        hr = Analyze (run, [&] () { separate = MakeStream (read, stream, unstable) && (position % 4 == 2 || (!IsSameStream (stream.bytes, whole (lower).bytes) && !IsSameStream (stream.bytes, whole (upper).bytes))); });
        CHR (hr);

        if (separate)
        {
            bool  unsure     = false;
            bool  isStandard = false;



            run.planned += kWholeReads;

            hr = ReadPosition (run, position, kWholeReads, read);
            CHR (hr);

            //  Between the tracks of a disk a //c reads, nothing counts a
            //  byte's zero bits, so a position there isn't read again.
            hr = Analyze (run, [&] () { isStandard = IsStandardTrack (read); unsure = !run.isIwm && IsUnsure (read, isStandard); });
            CHR (hr);

            if (unsure)
            {
                hr = ReadUnsure (run, isStandard, read);
                CHR (hr);
            }
        }

        run.gapsDone++;
        run.gapReads += run.done - before;

        positions.push_back (std::move (read));
    }

    hr = Analyze (run, [&] () { built = BuildWoz (positions, last, imageDate, drive, outResult); });
    CHR (hr);

    hr = built;
    CHR (hr);

    outResult.positions = std::move (positions);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::SerializeReads
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::SerializeReads (const std::vector<Position> & positions, std::vector<Byte> & outFile)
{
    auto  put = [&outFile] (uint32_t value, int bytes)
    {
        for (int each = 0; each < bytes; each++)
        {
            outFile.push_back ((Byte) (value >> (each * 8)));
        }
    };



    outFile.assign (std::begin (s_kReadsMagic), std::end (s_kReadsMagic));
    put (s_kReadsVersion, 2);
    put ((uint32_t) positions.size(), 4);

    for (const Position & position : positions)
    {
        put ((uint32_t) position.position, 2);
        put ((uint32_t) position.reads.size(), 4);
        put ((uint32_t) (uint16_t) position.syncFrom, 2);
        put ((uint32_t) position.syncMarker.size(), 1);
        outFile.insert (outFile.end(), position.syncMarker.begin(), position.syncMarker.end());
        put (position.writeProtected ? 1 : 0, 1);

        for (size_t read = 0; read < position.reads.size(); read++)
        {
            put ((read < position.delays.size()) ? position.delays[read] : 0, 1);
            put ((uint32_t) position.reads[read].size(), 4);
            outFile.insert (outFile.end(), position.reads[read].begin(), position.reads[read].end());
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::DescribeResult
//
//  The WOZ's notes, one line: where the capture came from, the first
//  s_kNotedSectors sectors taken from another read and the count of the
//  rest, the tracks with weak bits, and those left out of the image.
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkCapture::DescribeResult (const Result & result, Byte drive)
{
    std::string  notes = std::format ("Raw capture by Casso Explorer from drive {} over CassoLink.", drive);
    std::string  weak;
    std::string  leftOut;



    auto  getTrack = [] (int position)
    {
        return (position % 4 == 0) ? std::to_string (position / 4) : std::format ("{:.2f}", position / 4.0);
    };

    for (size_t each = 0; each < result.replaced.size() && each < s_kNotedSectors; each++)
    {
        notes += std::format (" Track {} sector {} taken from another read.", getTrack (result.replaced[each].first), result.replaced[each].second);
    }

    if (result.replaced.size() > s_kNotedSectors)
    {
        notes += std::format (" {} more sectors taken from another read.", result.replaced.size() - s_kNotedSectors);
    }

    for (int position : result.weak)
    {
        weak += (weak.empty() ? "" : ", ") + getTrack (position);
    }

    if (!weak.empty())
    {
        notes += std::format (" Weak bits on {} {}.", result.weak.size() == 1 ? "track" : "tracks", weak);
    }

    for (int position : result.leftOut)
    {
        leftOut += (leftOut.empty() ? "" : ", ") + getTrack (position);
    }

    if (!leftOut.empty())
    {
        bool  isOne = result.leftOut.size() == 1;

        notes += std::format (" {} {} could not be read consistently and {} not added to the image.", isOne ? "Track" : "Tracks", leftOut, isOne ? "was" : "were");
    }

    return notes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::FormatMarks
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkCapture::FormatMarks (const Result & result)
{
    std::string  weak;
    std::string  replaced;
    std::string  differs;
    std::string  leftOut;
    std::string  marks;



    auto  getTrack = [] (int position)
    {
        return (position % 4 == 0) ? std::to_string (position / 4) : std::format ("{:.2f}", position / 4.0);
    };

    auto  add = [&marks] (const char * label, const std::string & list)
    {
        if (!list.empty())
        {
            marks += (marks.empty() ? "" : "; ") + std::string (label) + " " + list;
        }
    };

    for (int position : result.weak)
    {
        weak += (weak.empty() ? "" : ", ") + getTrack (position);
    }

    for (const auto & [position, sector] : result.replaced)
    {
        replaced += (replaced.empty() ? "" : ", ") + getTrack (position) + "." + std::to_string (sector);
    }

    for (int position : result.unstable)
    {
        differs += (differs.empty() ? "" : ", ") + getTrack (position);
    }

    for (int position : result.leftOut)
    {
        leftOut += (leftOut.empty() ? "" : ", ") + getTrack (position);
    }

    add ("weak", weak);
    add ("replaced", replaced);
    add ("differs", differs);
    add ("left out", leftOut);

    return marks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::ParseReads
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkCapture::ParseReads (std::span<const Byte> file, std::vector<Position> & outPositions)
{
    HRESULT   hr      = S_OK;
    size_t    at      = 0;
    uint32_t  count   = 0;
    uint32_t  version = 0;
    bool      valid   = file.size() >= sizeof (s_kReadsMagic) + 6 && std::equal (std::begin (s_kReadsMagic), std::end (s_kReadsMagic), file.begin());
    auto      get     = [&file, &at, &valid] (int bytes)
    {
        uint32_t  value = 0;

        valid = valid && at + (size_t) bytes <= file.size();

        for (int each = 0; valid && each < bytes; each++)
        {
            value |= (uint32_t) file[at++] << (each * 8);
        }

        return value;
    };



    outPositions.clear();

    at      = sizeof (s_kReadsMagic);
    version = get (2);
    valid   = valid && version >= 1 && version <= s_kReadsVersion;
    count   = get (4);

    for (uint32_t each = 0; valid && each < count; each++)
    {
        Position  position;
        uint32_t  reads = 0;

        position.position = (int) get (2);
        reads             = get (4);

        if (version >= 2)
        {
            uint32_t  marker = 0;

            position.syncFrom = (int) (int16_t) get (2);
            marker            = get (1);
            valid             = valid && at + marker <= file.size();

            if (valid)
            {
                position.syncMarker.assign (file.begin() + (ptrdiff_t) at, file.begin() + (ptrdiff_t) (at + marker));
                at += marker;
            }
        }

        if (version >= 3)
        {
            position.writeProtected = get (1) != 0;
        }

        for (uint32_t read = 0; valid && read < reads; read++)
        {
            Byte      delay  = (Byte) get (1);
            uint32_t  length = get (4);

            valid = valid && at + length <= file.size();

            if (valid)
            {
                position.delays.push_back (delay);
                position.reads.emplace_back (file.begin() + (ptrdiff_t) at, file.begin() + (ptrdiff_t) (at + length));
                at += length;
            }
        }

        outPositions.push_back (std::move (position));
    }

    valid = valid && at == file.size();
    CBREx (valid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::ProbeHasData
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkCapture::ProbeHasData (CassoLinkHost & host, Byte drive, std::span<const Byte> module, bool & outHasData)
{
    static constexpr int  kProbeTracks[] = { 0, 17, 3 };
    HRESULT               hr             = S_OK;
    Result                result;
    ProgressFn            none;
    Run                   run            { host, drive, module, none, result };
    std::vector<Byte>     bytes;
    size_t                start          = 0;
    size_t                length         = 0;
    bool                  missed         = false;



    outHasData = false;

    for (int track : kProbeTracks)
    {
        hr = ReadOnce (run, track * 4, 0, 1, 1, CassoLinkHost::kNoSync, {}, bytes, missed);
        BAIL_OUT_IF (hr == s_kNoDisk, S_OK);
        CHR (hr);

        outHasData = FindReference (bytes, start, length) && length != 0;
        BAIL_OUT_IF (outHasData, S_OK);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::TimeDrive
//
//  Track 0 read as a capture's first track is: its second read starts a fixed
//  number of the Apple's cycles after a marker from its first passes, so
//  where that read lands in the track is the revolution in cycles
//  (TimeRevolution). The PC's clock isn't part of it, so a serial adapter
//  that passes a byte on late doesn't change it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkCapture::TimeDrive (CassoLinkHost & host, Byte drive, std::span<const Byte> module, double & outCycles)
{
    HRESULT     hr     = S_OK;
    Result      result;
    ProgressFn  none;
    Run         run    { host, drive, module, none, result };
    Position    track;



    outCycles      = 0.0;
    run.planned    = kWholeReads;
    track.syncFrom = 0;

    hr = ReadPosition (run, 0, kWholeReads, track);
    BAIL_OUT_IF (hr == s_kNoDisk, S_OK);
    CHR (hr);

    outCycles = TimeTrack (track);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::TimeTrack
//
////////////////////////////////////////////////////////////////////////////////

double CassoLinkCapture::TimeTrack (const Position & position)
{
    std::map<int, Stream>  streams;
    bool                   unstable = false;



    if (!MakeStream (position, streams[position.position], unstable))
    {
        return 0.0;
    }

    return TimeRevolution ({ position }, streams);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::ProbeRevolution
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkCapture::ProbeRevolution (CassoLinkHost & host, Byte drive, std::span<const Byte> module, std::span<const Byte> previous, std::vector<Byte> & outRevolution, bool & outSame)
{
    HRESULT            hr      = S_OK;
    Result             result;
    ProgressFn         none;
    Run                run     { host, drive, module, none, result };
    std::vector<Byte>  bytes;
    std::vector<Byte>  twice;
    std::vector<int>   map;
    std::vector<bool>  stretch;
    size_t             start   = 0;
    size_t             length  = 0;
    size_t             differ  = 0;
    bool               missed  = false;
    bool               isFound = false;



    outRevolution.clear();
    outSame = false;

    hr = ReadOnce (run, 0, 0, 1, 1, CassoLinkHost::kNoSync, {}, bytes, missed);
    BAIL_OUT_IF (hr == s_kNoDisk, S_OK);
    CHR (hr);

    isFound = FindReference (bytes, start, length) && length != 0;
    BAIL_OUT_IF (!isFound, S_OK);

    outRevolution.assign (bytes.begin() + (ptrdiff_t) start, bytes.begin() + (ptrdiff_t) (start + length));

    BAIL_OUT_IF (previous.size() < kAlignBytes || previous.size() > length + s_kBand || length > previous.size() + s_kBand, S_OK);

    twice.assign (outRevolution.begin(), outRevolution.end());
    twice.insert (twice.end(), outRevolution.begin(), outRevolution.end());

    for (size_t from : FindAnchors (previous, twice))
    {
        outSame = outSame || (Align (previous, twice, from, map, differ, stretch) && differ * s_kProbeShare <= previous.size());
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::ReadOnce
//
//  The module is loaded again before the read when a read of the drive
//  overwrote it. The Apple's bar has the capture's share done.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkCapture::ReadOnce (Run & run, int position, Byte delay, int read, int reads, Byte syncPosition, std::span<const Byte> marker, std::vector<Byte> & outBytes, bool & outMissed)
{
    HRESULT          hr       = S_OK;
    CassoLinkStatus  status;
    CaptureTiming    timing;
    Progress         report;
    ULONGLONG        elapsed  = 0;
    Byte             after    = 0;



    outMissed = false;

    //  The Apple's bar has the share the capture has once this read is done,
    //  so the last read draws it full.
    after = (Byte) std::max (run.percent, std::min (100, (run.done + 1) * 100 / std::max (run.planned, run.done + 1)));

    //  A request the line drops is made again, after the line is recovered,
    //  with the module loaded again when the program no longer has it.
    for (int attempt = 0; attempt < s_kReadAttempts; attempt++)
    {
        if (attempt > 0)
        {
            hr = run.host.RecoverLine();
            CHR (hr);
        }

        hr = run.host.EnsureModule (run.module);

        if (SUCCEEDED (hr))
        {
            hr = run.host.CaptureQuarterTrack (run.drive, (Byte) position, delay, after, after, syncPosition, marker, outBytes, status, timing, &run.turn);
        }

        if (SUCCEEDED (hr) || hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED))
        {
            break;
        }
    }

    CHR (hr);

    //  A marker that didn't pass: the caller reads again without one.
    outMissed = syncPosition != CassoLinkHost::kNoSync && status.error == CassoLinkHost::kErrorNotFound;
    BAIL_OUT_IF (outMissed, S_OK);

    //  With no marker to wait on, not found is a drive that didn't return a
    //  nibble: no disk.
    CBREx (status.error != CassoLinkHost::kErrorNotFound, s_kNoDisk);
    CBREx (status.error == 0, HRESULT_FROM_WIN32 (ERROR_READ_FAULT));

    run.writeProtected = run.writeProtected || status.done == CassoLinkHost::kCaptureProtected;

    run.done++;
    run.result.reads++;
    run.result.diskMs      += timing.diskMs;
    run.result.lineMs      += timing.lineMs;
    run.result.sentBytes   += timing.sentBytes;
    run.result.storedBytes += outBytes.size();

    //  The share never goes back, though the plan grows when a position has a
    //  separate stream, and it is 100 only when the capture ends.
    run.percent = std::max (run.percent, std::min (99, run.done * 100 / std::max (run.planned, run.done)));
    elapsed     = GetTickCount64() - run.started;

    report.position    = position;
    report.read        = read;
    report.reads       = reads;
    report.pass        = run.pass;
    report.percent     = run.percent;
    report.secondsLeft = (run.done >= s_kPaceReads) ? (double) elapsed / 1000.0 / run.done * EstimateReadsLeft (run) : -1.0;

    if (run.progress)
    {
        run.progress (report);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::EstimateReadsLeft
//
//  The tracks left at the reads per track so far, and the positions between
//  tracks at the reads per position so far, with one read each before any is
//  done. Before the second pass, the positions between the tracks left are
//  expected at the share found so far.
//
////////////////////////////////////////////////////////////////////////////////

int CassoLinkCapture::EstimateReadsLeft (const Run & run)
{
    double  perTrack   = run.tracksDone > 0 ? (double) run.trackReads / run.tracksDone : (double) kWholeReads;
    double  perGap     = run.gapsDone > 0 ? (double) run.gapReads / run.gapsDone : 1.0;
    int     tracksLeft = run.tracks - run.tracksDone;
    int     current    = run.done - run.trackReads - run.gapReads;
    double  gaps       = run.gaps;
    double  left       = 0.0;



    if (run.pass == 1 && run.tracksDone > 1)
    {
        gaps += (double) run.gaps / (run.tracksDone - 1) * tracksLeft;
    }

    //  The reads of the track or position in progress are part of its share.
    left = perTrack * tracksLeft + perGap * (gaps - run.gapsDone) - current;

    return std::max (0, (int) (left + 0.5));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::ReadPosition
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkCapture::ReadPosition (Run & run, int position, int reads, Position & outPosition)
{
    HRESULT  hr = S_OK;



    run.position         = position;
    outPosition.position = position;
    outPosition.reads.clear();
    outPosition.delays.clear();

    for (int read = 0; read < reads; read++)
    {
        bool  stopped = run.stop && run.stop();

        CBREx (!stopped, HRESULT_FROM_WIN32 (ERROR_CANCELLED));

        //  A capture's first read takes the arm to track 0 first, as the
        //  program's record of its place can be wrong.
        std::vector<Byte>  bytes;
        Byte               delay   = kWholeDelays[read % kWholeReads];
        Byte               request = (Byte) (delay | ((position == 0 && read == 0) ? CassoLinkHost::kRecalibrate : 0));
        bool               self    = outPosition.syncFrom == position;
        bool               sync    = outPosition.syncFrom >= 0 && read == (self ? 1 : 0) && !outPosition.syncMarker.empty();
        bool               missed  = false;

        hr = ReadOnce (run, position, request, read + 1, reads, sync ? (Byte) outPosition.syncFrom : CassoLinkHost::kNoSync,
                       sync ? std::span<const Byte> (outPosition.syncMarker) : std::span<const Byte>(), bytes, missed);
        CHR (hr);

        if (missed)
        {
            outPosition.syncFrom = -1;

            hr = ReadOnce (run, position, delay, read + 1, reads, CassoLinkHost::kNoSync, {}, bytes, missed);
            CHR (hr);
        }

        //  For a track that waits on a marker on itself, the marker is taken
        //  from its first read.
        if (self && read == 0)
        {
            size_t             start  = 0;
            size_t             length = 0;
            std::vector<Byte>  revolution;

            if (FindReference (bytes, start, length))
            {
                revolution.assign (bytes.begin() + (ptrdiff_t) start, bytes.begin() + (ptrdiff_t) (start + length));
                FindGapMarker (revolution, outPosition.syncMarker);
            }

            outPosition.syncFrom = outPosition.syncMarker.empty() ? -1 : position;
        }

        outPosition.reads.push_back (std::move (bytes));
        outPosition.delays.push_back (delay);
        outPosition.writeProtected = run.writeProtected;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::ReadMore
//
//  `reads` more reads of a position, at 8, 12 and 8 cycles as a whole
//  track's are, waiting on no marker,
//  after the reads it has. Progress is reported as a running count for the
//  position.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkCapture::ReadMore (Run & run, int reads, Position & ioPosition, bool zeroBits)
{
    HRESULT  hr     = S_OK;
    int      before = (int) ioPosition.reads.size();



    run.position = ioPosition.position;

    for (int read = 0; read < reads; read++)
    {
        std::vector<Byte>  bytes;
        Byte               delay   = zeroBits ? kZeroBitDelay : kWholeDelays[read % kWholeReads];
        bool               stopped = run.stop && run.stop();
        bool               missed  = false;

        CBREx (!stopped, HRESULT_FROM_WIN32 (ERROR_CANCELLED));

        hr = ReadOnce (run, ioPosition.position, delay, before + read + 1, before + reads, CassoLinkHost::kNoSync, {}, bytes, missed);
        CHR (hr);

        ioPosition.reads.push_back (std::move (bytes));
        ioPosition.delays.push_back (delay);
        ioPosition.writeProtected = run.writeProtected;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::Analyze
//
//  `work`, the PC's analysis between reads, on another thread, with a busy
//  Idle and heartbeats sent meanwhile (CassoLinkHost::AnswerBusy). The program
//  counts the PC as gone after a few seconds with nothing from it, and then
//  turns the motor off, so the next read waits for the disk to come up to
//  speed. An analysis that takes
//  s_kSlowMs or more is logged with its position, and so is a wait that
//  long for the rest of a packet after it.
//
//  With an Apple that runs only while the host reads, the work runs on this
//  thread: the Apple's time doesn't pass during it, so the next read starts
//  where it would whatever the PC's speed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkCapture::Analyze (Run & run, const std::function<void()> & work)
{
    HRESULT                 hr       = S_OK;
    std::atomic<bool>       finished { false };
    ULONGLONG               began    = GetTickCount64();
    std::atomic<ULONGLONG>  doneAt   { 0 };
    std::thread             worker;
    ULONGLONG               worked   = 0;
    ULONGLONG               waited   = 0;



    if (run.host.IsClockedByReads())
    {
        work();
        doneAt = GetTickCount64();
    }
    else
    {
        worker = std::thread ([&work, &finished, &doneAt] () { work(); doneAt = GetTickCount64(); finished = true; });

        while (!finished)
        {
            hr = run.host.AnswerBusy (s_kBusyPollMs);
            CHR (hr);
        }
    }

Error:
    if (worker.joinable())
    {
        worker.join();
    }

    worked = doneAt - began;
    waited = GetTickCount64() - doneAt;

    if (worked >= s_kSlowMs)
    {
        run.host.ReportActivity (std::format ("Analyzing the reads of track {} took {:.1f} s", CassoLinkDiskTransfer::FormatPosition (run.position), (double) worked / 1000.0));
    }

    if (waited >= s_kSlowMs)
    {
        run.host.ReportActivity (std::format ("After analyzing the reads of track {}, the PC waited {:.1f} s for the rest of a packet from the computer", CassoLinkDiskTransfer::FormatPosition (run.position), (double) waited / 1000.0));
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::IsStandardTrack
//
//  Whether every sector of a 13 or 16-sector track has its address field
//  for the track in the stream. A weak stretch, a read that doesn't align
//  or a data field that doesn't decode isn't counted against it: with every
//  address field of the tracks on both sides intact, nothing was written
//  between them. The Witness has 28 tracks whose data fields don't decode
//  as DOS 3.3's do, and reading between them doubled its capture's time.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::IsStandardTrack (const Position & position)
{
    Stream  stream;
    bool    unstable  = false;
    bool    thirteen  = false;
    int     addressed = 0;
    bool    hasStream = MakeStream (position, stream, unstable);



    if (hasStream)
    {
        CountSectors (stream.bytes, position.position / 4, thirteen, addressed);
    }

    return hasStream && addressed == (thirteen ? 13 : 16);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::IsUnsure
//
//  Whether a position has zero bits its reads don't settle, so it is read
//  again: bytes whose zero bits the reads don't settle, as a protection's
//  timing bytes or a run of FF that is data can be; on a standard track,
//  only bytes in its data fields count, as the bytes after a field's epilog
//  are often followed by zero bits. So is a track aligned as noisy, read
//  with a quiet baseline, even with a read that doesn't align, and a track
//  whose reads don't align but whose first read repeats in part: a track
//  with stretches the drive reads as noise can frame most reads otherwise
//  than the first, and more reads align it.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::IsUnsure (const Position & position, bool isStandard)
{
    Stream  stream;
    bool    unstable = false;
    size_t  start    = 0;
    size_t  length   = 0;



    if (!MakeStream (position, stream, unstable, true))
    {
        return !position.reads.empty() && FindNoisyStart (position.reads[0], start, length);
    }

    return (stream.noisy && stream.quiet) || (isStandard ? stream.unsureData : stream.unsure) >= s_kUnsureBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::IsTimed
//
//  Whether a position's zero bits are timed (TimeZeros), or its reads don't
//  align though its first read repeats in part, so a timing awaits reads
//  that align.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::IsTimed (const Position & position)
{
    Stream  stream;
    bool    unstable = false;
    size_t  start    = 0;
    size_t  length   = 0;



    if (!MakeStream (position, stream, unstable, true))
    {
        return !position.reads.empty() && FindNoisyStart (position.reads[0], start, length);
    }

    return !stream.timed.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::NeedsZeroBitReads
//
//  Whether a //c's IWM read a position: its reads at 8 cycles mark the
//  bytes with no zero bits after them too often to count a byte's zero bits
//  (IsQuiet). The stream is made from the reads as they are, never as a
//  plain track's, which IsPlainTrack judges by this.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::NeedsZeroBitReads (const Position & position)
{
    Stream  stream;
    bool    unstable = false;



    return MakeStream (position, stream, unstable, true, true) && !stream.quiet;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::IsPlainTrack
//
//  Only the first kWholeReads reads count, so a capture with reads at
//  kZeroBitDelay after them is judged as one without. Whether an IWM read
//  the track is tested last, as its stream takes longest to make.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::IsPlainTrack (const Position & position)
{
    Position  first;
    uint8_t   syncZeros = 0;
    bool      plain     = CheckPlainReads (position, syncZeros);



    if (plain)
    {
        CutToWholeReads (position, first);

        plain = NeedsZeroBitReads (first);
    }

    return plain;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::CutToWholeReads
//
//  A position with only the first kWholeReads reads and their delays, as a
//  new capture of a plain track has.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::CutToWholeReads (const Position & position, Position & outFirst)
{
    size_t  reads = std::min (position.reads.size(), (size_t) kWholeReads);



    outFirst          = Position();
    outFirst.position = position.position;
    outFirst.reads.assign  (position.reads.begin(), position.reads.begin() + (ptrdiff_t) reads);
    outFirst.delays.assign (position.delays.begin(), position.delays.begin() + (ptrdiff_t) std::min (position.delays.size(), reads));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::CheckPlainReads
//
//  Whether a whole track's first kWholeReads reads are each a plain track's
//  revolution (ReadPlainTurn) of the same format with the same data fields,
//  and settle the zero bits after each sync byte that ends a gap, which are
//  outSyncZeros.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::CheckPlainReads (const Position & position, uint8_t & outSyncZeros)
{
    PlainTurn  turns[kWholeReads];
    bool       plain = position.position % 4 == 0 && position.reads.size() >= kWholeReads;



    for (size_t read = 0; plain && read < kWholeReads; read++)
    {
        plain = ReadPlainTurn (position.reads[read], position.position / 4, turns[read]) && turns[read].kind == turns[0].kind && turns[read].sectors == turns[0].sectors;
    }

    plain        = plain && AreEarlierMarked (position, turns);
    outSyncZeros = plain ? CountPlainZeros (position, turns) : 0;

    return plain && outSyncZeros > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::AreEarlierMarked
//
//  Whether the reads at 8 cycles mark each gap's earlier run of sync bytes
//  (IsPlainGap) as sync bytes: s_kLeastEarlierMarked of those bytes or
//  more. An FF with no zero bits after it is the same byte in a whole read
//  but isn't marked, and written with zero bits it would make the track
//  longer. True for a track with no earlier run, and false when a track
//  with one has no read at 8 cycles.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::AreEarlierMarked (const Position & position, std::span<const PlainTurn> turns)
{
    static constexpr Byte  kShortDelay = 0;
    double                 marked      = 0.0;
    double                 judged      = 0.0;
    bool                   hasEarlier  = false;



    for (size_t read = 0; read < turns.size(); read++)
    {
        bool  isShort = read < position.delays.size() && position.delays[read] == kShortDelay;

        for (size_t at = 0; at < turns[read].earlier.size() && at < turns[read].revolution.size(); at++)
        {
            bool  isEarlier = turns[read].earlier[at];

            hasEarlier = hasEarlier || isEarlier;
            judged    += isEarlier && isShort ? 1.0 : 0.0;
            marked    += isEarlier && isShort && turns[read].revolution[at] < 0x80 ? 1.0 : 0.0;
        }
    }

    return !hasEarlier || (judged > 0.0 && marked >= judged * s_kLeastEarlierMarked);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::CountPlainZeros
//
//  The zero bits after each sync byte that ends a gap of a plain track:
//  s_kPlainSyncZeros on a 16-sector track. DOS 3.2 writes one after each,
//  and later programs that write 13-sector disks write two, so a 13-sector
//  track's are measured, from the share of all those bytes that the reads
//  at 12 cycles mark. 0 when the share is between the two counts' or there
//  is no such read.
//
////////////////////////////////////////////////////////////////////////////////

uint8_t CassoLinkCapture::CountPlainZeros (const Position & position, std::span<const PlainTurn> turns)
{
    static constexpr Byte  kLongDelay = 1;
    double                 marked     = 0.0;
    double                 syncs      = 0.0;
    uint8_t                zeros      = 0;



    if (turns[0].kind == DiskFieldKind::Sixteen)
    {
        return s_kPlainSyncZeros;
    }

    for (size_t read = 0; read < turns.size() && read < position.delays.size(); read++)
    {
        for (size_t at = 0; position.delays[read] == kLongDelay && at < turns[read].revolution.size(); at++)
        {
            bool  isSync = turns[read].syncs[at];

            syncs  += isSync ? 1.0 : 0.0;
            marked += isSync && turns[read].revolution[at] < 0x80 ? 1.0 : 0.0;
        }
    }

    if (syncs > 0.0 && marked <= syncs * s_kMostOneZeroSyncs)
    {
        zeros = 1;
    }
    else if (syncs > 0.0 && marked >= syncs * s_kLeastTwoZeroSyncs)
    {
        zeros = 2;
    }

    return zeros;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::ReadPlainTurn
//
//  A read's revolution (FindReference) when it is a plain track's: exactly
//  s_kPlainSectors 16-sector address fields or s_kPlainSectors13 13-sector
//  ones, and none of the other format's or RDOS's, each for a sector of the
//  track not seen before, its checksum right, ending DE AA, and followed by
//  a data field that decodes and ends DE AA, with a plain gap after each
//  field (IsPlainGap). A 13-sector track's gap before sector 0, where its
//  format began and ended, can have the bytes an earlier format left there,
//  up to 394 on a real DOS 3.2.1 master. outTurn has the format; each
//  sector's data field, by its number; the sync bytes that end each gap; and
//  each gap's junk and its first byte's place, the gap after sector n's
//  address field at 2n and after its data field at 2n + 1. False for any
//  other revolution, and for a read that doesn't repeat.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::ReadPlainTurn (std::span<const Byte> read, int track, PlainTurn & outTurn)
{
    static constexpr size_t  kSectorAt = 7;         // the sector number in an address field
    static constexpr Byte    kZero     = 0xAA;      // each 4-and-4 byte of a 0
    size_t                   length    = 0;
    std::vector<Byte>        bytes;
    std::vector<size_t>      fields;
    DataFieldDecode          sector;
    size_t                   sectors   = 0;
    size_t                   body      = 0;
    bool                     plain     = FindReference (read, outTurn.start, length);



    outTurn.revolution.clear();
    outTurn.syncs.assign (length, false);
    outTurn.earlier.assign (length, false);

    if (plain)
    {
        outTurn.revolution.assign (read.begin() + (ptrdiff_t) outTurn.start, read.begin() + (ptrdiff_t) (outTurn.start + length));
    }

    //  Twice around, so a field across the revolution's end is whole.
    for (int turn = 0; turn < 2; turn++)
    {
        for (Byte value : outTurn.revolution)
        {
            bytes.push_back (value | 0x80);
        }
    }

    for (size_t at = 0; plain && at < length; at++)
    {
        plain = bytes[at] != s_kRdosProlog0 || bytes[at + 1] != s_kProlog1 || bytes[at + 2] != s_kRdosAddress;

        for (DiskFieldKind kind : { DiskFieldKind::Sixteen, DiskFieldKind::Thirteen })
        {
            if (IsAddressAt (bytes, at, kind))
            {
                outTurn.kind = fields.empty() ? kind : outTurn.kind;
                plain        = plain && kind == outTurn.kind;

                fields.push_back (at);
            }
        }
    }

    sectors = outTurn.kind == DiskFieldKind::Thirteen ? s_kPlainSectors13 : s_kPlainSectors;
    body    = (size_t) DiskFieldFormat::GetBodyLength (outTurn.kind);
    plain   = plain && fields.size() == sectors;

    outTurn.sectors.assign (sectors, {});
    outTurn.junk.assign (2 * sectors, {});
    outTurn.junkAt.assign (2 * sectors, 0);

    for (size_t each = 0; plain && each < fields.size(); each++)
    {
        size_t  at     = fields[each];
        size_t  next   = (each + 1 < fields.size()) ? fields[each + 1] : fields[0] + length;
        auto    decode = [&bytes, at] (size_t field) { return (Byte) (((bytes[at + 3 + field * 2] << 1) | 1) & bytes[at + 4 + field * 2]); };
        Byte    number = decode (2);
        size_t  data   = FindDataField (bytes, at, outTurn.kind);
        size_t  end    = data + body + 1;
        size_t  ending = at + s_kMarkerBytes;
        size_t  junk   = s_kPlainJunk;

        plain = (Byte) (decode (0) ^ decode (1) ^ number) == decode (3) && decode (1) == track && number < sectors && outTurn.sectors[number].empty() &&
                data != SIZE_MAX && end + s_kEndingBytes <= next && bytes[ending] == s_kEpilog0 && bytes[ending + 1] == s_kEpilog1;

        if (!plain)
        {
            continue;
        }

        //  Fewer than a data field's bytes, so no whole field is taken as
        //  leftover.
        if (outTurn.kind == DiskFieldKind::Thirteen && bytes[next + kSectorAt] == kZero && bytes[next + kSectorAt + 1] == kZero)
        {
            junk = s_kPrologBytes + body + s_kEndingBytes;
        }

        DiskFieldFormat::DecodeData (outTurn.kind, std::span<const Byte> (&bytes[data], body), bytes[data + body], sector);

        plain = sector.isChecksumGood && sector.invalidNibbles.empty() && bytes[end] == s_kEpilog0 && bytes[end + 1] == s_kEpilog1 &&
                IsPlainGap (bytes, ending + s_kEndingBytes, data - s_kPrologBytes, length, s_kPlainJunk, outTurn, 2 * number) &&
                IsPlainGap (bytes, end + s_kEndingBytes, next, length, junk, outTurn, 2 * number + 1);

        if (plain)
        {
            outTurn.sectors[number].assign (bytes.begin() + (ptrdiff_t) data, bytes.begin() + (ptrdiff_t) end);
        }
    }

    return plain;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::IsPlainGap
//
//  Whether the bytes from `from` to `to`, a gap between two fields, are at
//  most mostJunk bytes of any value, the junk, and then s_kPlainSyncs
//  sync bytes or more. Those sync bytes are marked in ioTurn's syncs, and
//  the junk and its first byte's place are ioTurn's at `gap`, by their place
//  in a revolution `length` bytes long.
//
//  A gap with more bytes than that before its last sync bytes is plain when
//  it has an earlier run of s_kPlainSyncs sync bytes or more, and the bytes
//  outside the two runs are at most mostJunk. A format that ends in the
//  gap it began with, as CassoLink's does, has a sector's whole gap there,
//  then the bytes where the write ended, then the rest of the first gap.
//  The earlier run is marked in ioTurn's syncs and its earlier too, and the
//  junk is the bytes between the runs.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::IsPlainGap (std::span<const Byte> bytes, size_t from, size_t to, size_t length, size_t mostJunk, PlainTurn & ioTurn, size_t gap)
{
    size_t  syncs   = 0;
    size_t  earlier = 0;
    size_t  run     = 0;
    size_t  junkAt  = from;
    bool    plain   = false;



    while (to > from + syncs && bytes[to - syncs - 1] == s_kSyncByte)
    {
        syncs++;
    }

    plain = from <= to && syncs >= s_kPlainSyncs;

    if (plain && to - from - syncs > mostJunk)
    {
        earlier = from;

        while (earlier < to - syncs && run < s_kPlainSyncs)
        {
            run = (bytes[earlier] == s_kSyncByte) ? run + 1 : 0;
            earlier++;
        }

        while (earlier < to - syncs && bytes[earlier] == s_kSyncByte)
        {
            run++;
            earlier++;
        }

        junkAt = earlier;
        plain  = run >= s_kPlainSyncs && to - from - syncs - run <= mostJunk;
    }

    for (size_t at = to - syncs; plain && at < to; at++)
    {
        ioTurn.syncs[at % length] = true;
    }

    for (size_t at = junkAt - run; plain && at < junkAt; at++)
    {
        ioTurn.syncs[at % length]   = true;
        ioTurn.earlier[at % length] = true;
    }

    if (plain)
    {
        ioTurn.junk[gap].assign (bytes.begin() + (ptrdiff_t) junkAt, bytes.begin() + (ptrdiff_t) (to - syncs));
        ioTurn.junkAt[gap] = junkAt % length;
    }

    return plain;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::ReadZeroBits
//
//  kZeroBitReads more reads of a whole track a //c read, at kZeroBitDelay, and
//  kZeroBitReads more when the track is unsure: when a byte outside the sync
//  bytes is marked in only one catch, as a byte followed by a zero bit is
//  marked there in about three catches of eight and a byte with none in
//  about one of a hundred thousand, so two marks count a zero bit and one
//  mark is unsure; or when a byte's share of marks is near the track's
//  cutoff between one zero bit and two (IsNearCutoff).
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkCapture::ReadZeroBits (Run & run, Position & ioPosition)
{
    HRESULT  hr     = S_OK;
    bool     unsure = false;



    run.planned += kZeroBitReads;

    hr = ReadMore (run, kZeroBitReads, ioPosition, true);
    CHR (hr);

    hr = Analyze (run, [&] ()
    {
        Stream  stream;
        bool    unstable = false;

        unsure = MakeStream (ioPosition, stream, unstable, true) && stream.unsure > 0;
    });
    CHR (hr);

    if (unsure)
    {
        run.planned += kZeroBitReads;

        hr = ReadMore (run, kZeroBitReads, ioPosition, true);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::ReadUnsettled
//
//  kWholeReads more reads of a whole track whose reads don't settle its
//  stream (IsUnsettled), up to s_kRereads times: a read that skipped bytes
//  aligns with no other, and with more reads, most of them align to one
//  (BuildStream).
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkCapture::ReadUnsettled (Run & run, Position & ioPosition)
{
    HRESULT  hr        = S_OK;
    bool     unsettled = true;



    for (int again = 0; unsettled && again < s_kRereads; again++)
    {
        hr = Analyze (run, [&] () { unsettled = IsUnsettled (ioPosition); });
        CHR (hr);

        if (unsettled)
        {
            run.planned += kWholeReads;

            hr = ReadMore (run, kWholeReads, ioPosition);
            CHR (hr);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::IsUnsettled
//
//  Whether a whole track's stream is unstable and doesn't decode every
//  sector, standard or RW18 (HasEverySector), as BuildWoz reports a track,
//  or a read other than the first repeats when the first doesn't: the first
//  read then skipped bytes. A track none of whose reads repeat is
//  unformatted, and more reads don't change that.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::IsUnsettled (const Position & position)
{
    Stream  stream;
    bool    unstable  = false;
    size_t  start     = 0;
    size_t  length    = 0;
    bool    made      = MakeStream (position, stream, unstable);
    bool    unsettled = false;



    if (made)
    {
        unsettled = unstable && !HasEverySector (stream.bytes, position.position / 4);
    }
    else
    {
        unsettled = std::any_of (position.reads.begin(), position.reads.end(), [&start, &length] (const std::vector<Byte> & read) { return FindReference (read, start, length); });
    }

    return unsettled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::ReadUnsure
//
//  s_kTimingReads more reads of an unsure position, and s_kTimingReads more
//  for a whole track other than a standard one whose zero bits are then
//  timed (IsTimed): with fewer reads, a timing can fit every read and be
//  wrong. A position between tracks isn't read the second time, as the reads
//  of one with no sync bytes match a neighbor's bytes,
//  and most such positions read a neighbor or nothing.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkCapture::ReadUnsure (Run & run, bool isStandard, Position & ioPosition)
{
    HRESULT  hr    = S_OK;
    bool     timed = false;



    run.planned += s_kTimingReads;

    hr = ReadMore (run, s_kTimingReads, ioPosition);
    CHR (hr);

    hr = Analyze (run, [&] () { timed = !isStandard && ioPosition.position % 4 == 0 && IsTimed (ioPosition); });
    CHR (hr);

    if (timed)
    {
        run.planned += s_kTimingReads;

        hr = ReadMore (run, s_kTimingReads, ioPosition);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::CountSectors
//
//  The sectors of a revolution with an address field for the track, its
//  checksum right, and a data field's prolog after it; a 16-sector data
//  field must also decode, and its prolog can be D5 BB, as Archon's. A field across the revolution's end is found in
//  the revolution's start, which follows its end on the disk. outThirteen
//  is set by the first address field found, and outAddressed is the
//  sectors with an address field for the track, whether or not their data
//  decodes.
//
////////////////////////////////////////////////////////////////////////////////

int CassoLinkCapture::CountSectors (std::span<const Byte> revolution, int track, bool & outThirteen, int & outAddressed)
{
    std::vector<Byte>  bytes;
    DataFieldDecode    sector;
    std::set<int>      found;
    std::set<int>      addressed;
    bool               kindKnown = false;
    size_t             wrap      = std::min (revolution.size(), (size_t) NibbleFormat::kDataNibbleCount + 2 * s_kDataWithin);



    outThirteen = false;

    for (Byte value : revolution)
    {
        bytes.push_back (value | 0x80);
    }

    bytes.insert (bytes.end(), bytes.begin(), bytes.begin() + (ptrdiff_t) wrap);

    for (size_t at = 0; at + 11 < bytes.size() && at < revolution.size(); at++)
    {
        bool    is16    = bytes[at] == s_kProlog0     && bytes[at + 1] == s_kProlog1 && bytes[at + 2] == s_kAddress16;
        bool    is13    = (bytes[at] == s_kProlog0    && bytes[at + 1] == s_kProlog1 && bytes[at + 2] == s_kAddress13) ||
                          (bytes[at] == s_kRdosProlog0 && bytes[at + 1] == s_kProlog1 && bytes[at + 2] == s_kRdosAddress);
        auto    decode  = [&bytes, at] (size_t field) { return (Byte) (((bytes[at + 3 + field * 2] << 1) | 1) & bytes[at + 4 + field * 2]); };
        Byte    volume  = 0;
        Byte    onTrack = 0;
        Byte    number  = 0;
        size_t  data    = 0;
        bool    hasData = false;

        if (!is16 && !is13)
        {
            continue;
        }

        volume  = decode (0);
        onTrack = decode (1);
        number  = decode (2);

        if ((volume ^ onTrack ^ number) != decode (3) || onTrack != track || number >= (is13 ? 13 : 16))
        {
            continue;
        }

        addressed.insert (number);

        if (!kindKnown)
        {
            kindKnown   = true;
            outThirteen = is13;
        }

        for (data = at + 11; data + 3 + NibbleFormat::kDataNibbleCount <= bytes.size() && data < at + 11 + s_kDataWithin && !hasData; data++)
        {
            bool  standard = bytes[data + 1] == s_kProlog1 && bytes[data + 2] == s_kData;
            bool  other    = is16 && bytes[data + 1] == s_kOtherProlog1;

            hasData = bytes[data] == s_kProlog0 && (standard || other);
        }

        //  The loop has gone one past the prolog.
        if (hasData && is16)
        {
            DiskFieldFormat::DecodeData (DiskFieldKind::Sixteen, std::span<const Byte> (&bytes[data + 2], DiskFieldFormat::kBodyLength62), bytes[data + 2 + DiskFieldFormat::kBodyLength62], sector);
            hasData = sector.isChecksumGood && sector.invalidNibbles.empty();
        }

        if (hasData && is13 == outThirteen)
        {
            found.insert (number);
        }
    }

    outAddressed = (int) addressed.size();

    return (int) found.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::CountRw18Sectors
//
//  The RW18 sectors of a revolution whose address field's check value is
//  right and whose data field ends in D4 and decodes with a good checksum,
//  each sector number counted once. The address field's track number isn't
//  compared with the physical track, as some titles store a track's data
//  under another track's number. A field across the revolution's end is found
//  in the revolution's start, which follows its end on the disk.
//
////////////////////////////////////////////////////////////////////////////////

int CassoLinkCapture::CountRw18Sectors (std::span<const Byte> revolution)
{
    static constexpr size_t  kSectorAt  = Rw18Format::kMarkNibbles + 1;
    static constexpr size_t  kCheckAt   = kSectorAt + 1;
    static constexpr size_t  kEndAt     = Rw18Format::kAddressLength - 1;
    static constexpr size_t  kMostBytes = Rw18Format::kAddressLength + Rw18Format::kIdSearchNibbles + Rw18Format::kDataLength;



    std::vector<Byte>  bytes;
    Rw18SectorDecode   sector;
    std::set<int>      found;
    size_t             wrap = std::min (revolution.size(), kMostBytes);



    for (Byte value : revolution)
    {
        bytes.push_back (value | 0x80);
    }

    bytes.insert (bytes.end(), bytes.begin(), bytes.begin() + (ptrdiff_t) wrap);

    for (size_t at = 0; at + kMostBytes <= bytes.size() && at < revolution.size(); at++)
    {
        Byte    track   = 0;
        Byte    number  = 0;
        Byte    check   = 0;
        size_t  data    = at + Rw18Format::kAddressLength;
        size_t  last    = data + Rw18Format::kIdSearchNibbles;
        bool    hasData = false;

        if (bytes[at] != Rw18Format::kMark0 || bytes[at + 1] != Rw18Format::kMark1 || bytes[at + kEndAt] != Rw18Format::kAddressEnd)
        {
            continue;
        }

        track  = DiskFieldFormat::TranslateNibble (DiskFieldKind::Sixteen, bytes[at + Rw18Format::kMarkNibbles]);
        number = DiskFieldFormat::TranslateNibble (DiskFieldKind::Sixteen, bytes[at + kSectorAt]);
        check  = DiskFieldFormat::TranslateNibble (DiskFieldKind::Sixteen, bytes[at + kCheckAt]);

        if (track == DiskFieldFormat::kNotInTable || number == DiskFieldFormat::kNotInTable || check == DiskFieldFormat::kNotInTable)
        {
            continue;
        }

        if ((track ^ number ^ check) != 0 || number >= Rw18Format::kSectors)
        {
            continue;
        }

        while (!hasData && data <= last)
        {
            hasData = bytes[data + Rw18Format::kDataLength - 1] == Rw18Format::kDataEnd;
            data   += hasData ? 0 : 1;
        }

        if (!hasData)
        {
            continue;
        }

        //  The body follows the ID nibble, and the checksum nibble the body.
        Rw18Format::DecodeSector (std::span<const Byte> (&bytes[data + 1], Rw18Format::kBodyNibbles), bytes[data + 1 + Rw18Format::kBodyNibbles], sector);

        if (sector.isChecksumGood && sector.invalidNibbles.empty())
        {
            found.insert (number);
        }
    }

    return (int) found.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::HasEverySector
//
//  Whether every sector of a revolution decodes, as a standard 13 or
//  16-sector track or as an RW18 track.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::HasEverySector (std::span<const Byte> revolution, int track)
{
    bool  thirteen  = false;
    int   addressed = 0;
    int   sectors   = CountSectors (revolution, track, thirteen, addressed);



    return sectors == (thirteen ? 13 : 16) || CountRw18Sectors (revolution) == Rw18Format::kSectors;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::IsCrosstalk
//
//  Whether a revolution read between two tracks has address fields for
//  either one with sectors whose data fields don't decode.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::IsCrosstalk (std::span<const Byte> revolution, int position)
{
    bool  crosstalk = false;



    for (int track : { position / 4, position / 4 + 1 })
    {
        bool  thirteen  = false;
        int   addressed = 0;
        int   good      = CountSectors (revolution, track, thirteen, addressed);

        crosstalk = crosstalk || addressed > good;
    }

    return crosstalk;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::HasData
//
//  Whether a whole track has data, even if no two reads of it match: a read
//  has an address field for the track with its checksum right, or
//  s_kDataRuns runs of s_kDataSyncs sync bytes or more, each ended by another
//  byte. The noise a drive reads from an unformatted track has neither, and
//  neither does an empty drive's one value repeated. Always false for a
//  position between tracks: a head there reads the tracks beside it.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::HasData (const Position & position)
{
    bool  hasData = false;



    if (position.position % 4 != 0)
    {
        return false;
    }

    for (const std::vector<Byte> & read : position.reads)
    {
        bool    thirteen  = false;
        int     addressed = 0;
        size_t  run       = 0;
        size_t  runs      = 0;

        for (Byte value : read)
        {
            bool  isSync = (value | 0x80) == s_kSyncByte;

            runs += (!isSync && run >= s_kDataSyncs) ? 1 : 0;
            run   = isSync ? run + 1 : 0;
        }

        CountSectors (read, position.position / 4, thirteen, addressed);

        hasData = hasData || runs >= s_kDataRuns || addressed > 0;
    }

    return hasData;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::FindMarker
//
//  The first address field in a revolution whose s_kMarkerBytes bytes are
//  nowhere else in it, as the marker a read of the next track waits on;
//  empty on a track without such a field.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::FindMarker (const std::vector<Byte> & revolution, std::vector<Byte> & outMarker)
{
    std::vector<Byte>  bytes;



    outMarker.clear();

    for (Byte value : revolution)
    {
        bytes.push_back (value | 0x80);
    }

    for (size_t at = 0; outMarker.empty() && at + s_kMarkerBytes <= bytes.size(); at++)
    {
        std::span<const Byte>  field (bytes.data() + at, s_kMarkerBytes);
        size_t                 count = 0;

        if (bytes[at] != s_kProlog0 || bytes[at + 1] != s_kProlog1 || (bytes[at + 2] != s_kAddress16 && bytes[at + 2] != s_kAddress13))
        {
            continue;
        }

        for (size_t other = 0; other + s_kMarkerBytes <= bytes.size(); other++)
        {
            count += std::equal (field.begin(), field.end(), bytes.begin() + (ptrdiff_t) other) ? 1 : 0;
        }

        if (count == 1)
        {
            outMarker.assign (field.begin(), field.end());
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::GetBitOffset
//
//  The bits of a stream before one of its bytes, as ToBits writes them.
//
////////////////////////////////////////////////////////////////////////////////

size_t CassoLinkCapture::GetBitOffset (const Stream & stream, size_t byte)
{
    return byte < stream.starts.size() ? stream.starts[byte] : stream.bits.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::Write32
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::Write32 (std::vector<Byte> & bytes, size_t at, uint32_t value)
{
    for (size_t each = 0; each < 4; each++)
    {
        bytes[at + each] = (Byte) (value >> (each * 8));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::TimeRevolution
//
//  The cycles a revolution of the drive takes, from the track whose second
//  read waited on a marker on that track: the read started s_kSelfSyncCycles
//  after the marker passed, and the bits from the read's first byte to the
//  marker passing again took s_kBitCycles each. The marker is the address
//  field before the track's gap (FindGapMarker), so the gap passes during
//  the delay and every bit counted is data: a gap's length in the stream
//  isn't its time on the disk. 0 when no track waited on itself, the
//  result is more than s_kRevolutionSpread from the track's bits or more
//  than s_kTurnSpread from s_kTurnCycles, or the bits counted cross a
//  stretch read as noise, whose length in the stream is only an estimate
//  (FitNoise). Choplifter's track 0 has such a stretch.
//
////////////////////////////////////////////////////////////////////////////////

double CassoLinkCapture::TimeRevolution (const std::vector<Position> & positions, const std::map<int, Stream> & streams)
{
    double  cycles = 0.0;



    for (const Position & position : positions)
    {
        auto                         mine = streams.find (position.position);
        std::vector<Byte>            bytes;
        std::vector<Byte>            read;
        std::vector<Byte>::iterator  inStream;
        std::vector<Byte>::iterator  inRead;

        if (cycles > 0.0 || position.syncFrom != position.position || position.reads.size() < 2 || position.syncMarker.empty() || mine == streams.end())
        {
            continue;
        }

        for (Byte value : mine->second.bytes)
        {
            bytes.push_back (value | 0x80);
        }

        for (Byte value : position.reads[1])
        {
            read.push_back (value | 0x80);
        }

        inStream = std::search (bytes.begin(), bytes.end(), position.syncMarker.begin(), position.syncMarker.end());
        inRead   = std::search (read.begin(),  read.end(),  position.syncMarker.begin(), position.syncMarker.end());

        if (inStream == bytes.end() || inRead == read.end())
        {
            continue;
        }

        const Stream  & stream   = mine->second;
        size_t          length   = stream.bytes.size();
        size_t          end      = ((size_t) (inStream - bytes.begin()) + position.syncMarker.size()) % length;
        size_t          before   = ((size_t) (inRead - read.begin()) + position.syncMarker.size()) % length;
        size_t          first    = (end + length - before) % length;
        double          bits     = (double) stream.bits.size();
        double          ahead    = (double) GetBitOffset (stream, end) - (double) GetBitOffset (stream, first);
        double          expected = s_kBitCycles * bits;
        double          measured = 0.0;
        bool            noise    = false;

        ahead    = ahead <= 0.0 ? ahead + bits : ahead;
        measured = s_kSelfSyncCycles + s_kBitCycles * ahead;

        for (size_t at = first; stream.noisy && at != end && !noise; at = (at + 1) % length)
        {
            noise = stream.weak[at];
        }

        if (!noise && std::abs (measured - expected) <= s_kRevolutionSpread * expected && std::abs (measured - s_kTurnCycles) <= s_kTurnSpread * s_kTurnCycles)
        {
            cycles = measured;
        }
    }

    return cycles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::PlaceTracks
//
//  Each whole track's rotation: the bits its stream is turned by in the WOZ,
//  so that a bit's place in every track is the same angle. Track 0 isn't
//  turned. A track whose first read waited on a marker on the track before
//  is placed by it: the marker's last bit is at that track's angle for it,
//  the read's first byte s_kSyncCycles later, a revolution being the
//  drive's measured cycles (TimeRevolution), or the track's bits at
//  s_kBitCycles each when it wasn't measured, and the stream's first byte
//  the bits of the read's bytes before it after that. A track without one,
//  or whose first read doesn't align to its stream (BuildStream), starts at
//  angle 0, and the tracks aren't synchronized.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::PlaceTracks (const std::vector<Position> & positions, const std::map<int, Stream> & streams, double revolution, std::map<int, size_t> & outRotations, bool & outSynchronized)
{
    std::map<int, double>  angles;     // each placed track's angle of its stream's first bit



    outRotations.clear();
    outSynchronized = true;

    for (const Position & position : positions)
    {
        auto    mine     = streams.find (position.position);
        auto    previous = streams.find (position.syncFrom);
        auto    placed   = angles.find (position.syncFrom);
        double  angle    = 0.0;

        if (position.position % 4 != 0 || mine == streams.end())
        {
            continue;
        }

        if (position.syncFrom >= 0 && position.syncFrom != position.position && previous != streams.end() && placed != angles.end() && mine->second.placed)
        {
            const Stream                 & before = previous->second;
            const Stream                 & stream = mine->second;
            std::vector<Byte>              bytes;
            std::vector<Byte>::iterator    found;
            double                         marker = 0.0;
            double                         bits   = (double) stream.bits.size();
            double                         cycles = revolution > 0.0 ? revolution : s_kBitCycles * bits;
            size_t                         lead   = (stream.bytes.size() - stream.start % std::max<size_t> (stream.bytes.size(), 1)) % std::max<size_t> (stream.bytes.size(), 1);

            for (Byte value : before.bytes)
            {
                bytes.push_back (value | 0x80);
            }

            found = std::search (bytes.begin(), bytes.end(), position.syncMarker.begin(), position.syncMarker.end());

            if (found != bytes.end())
            {
                size_t  last = (size_t) (found - bytes.begin()) + position.syncMarker.size();

                marker = placed->second + (double) (GetBitOffset (before, last - 1) + 8) / (double) before.bits.size();
                angle  = marker + s_kSyncCycles / cycles + (bits - (double) GetBitOffset (stream, lead)) / bits;
            }
            else
            {
                outSynchronized = false;
            }
        }
        else if (position.position != 0)
        {
            outSynchronized = false;
        }

        angle -= std::floor (angle);
        angles[position.position]       = angle;
        outRotations[position.position] = (size_t) std::lround (angle * (double) mine->second.bits.size()) % std::max<size_t> (mine->second.bits.size(), 1);
    }

    //  A position between whole tracks, such as the half track of a ring
    //  that Lode Runner writes sectors on, is turned so that bytes it reads
    //  from the whole track below it, or else above, are at that track's
    //  angle for them.
    for (const auto & [position, stream] : streams)
    {
        int     below = position - position % 4;
        size_t  bits  = stream.bits.size();

        if (position % 4 == 0 || bits == 0)
        {
            continue;
        }

        for (int whole : { below, below + 4 })
        {
            auto    neighbor = streams.find (whole);
            auto    placed   = angles.find (whole);
            size_t  inWhole  = 0;
            size_t  inMine   = 0;
            double  angle    = 0.0;

            if (neighbor == streams.end() || placed == angles.end() || neighbor->second.bits.empty() || !FindSharedBytes (neighbor->second.bytes, stream.bytes, inWhole, inMine))
            {
                continue;
            }

            angle  = placed->second + (double) GetBitOffset (neighbor->second, inWhole) / (double) neighbor->second.bits.size() - (double) GetBitOffset (stream, inMine) / (double) bits;
            angle -= std::floor (angle);

            outRotations[position] = (size_t) std::lround (angle * (double) bits) % bits;
            break;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::FindSharedBytes
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::FindSharedBytes (std::span<const Byte> whole, std::span<const Byte> other, size_t & outWhole, size_t & outOther)
{
    std::vector<Byte>  twice;



    outWhole = 0;
    outOther = 0;

    for (size_t pass = 0; pass < 2; pass++)
    {
        for (Byte value : other)
        {
            twice.push_back (value | 0x80);
        }
    }

    for (size_t start = 0; start + s_kSharedBytes <= whole.size(); start += s_kSharedStep)
    {
        std::vector<Byte>  window;
        std::set<Byte>     values;
        auto               found = twice.end();
        size_t             count = 0;

        for (size_t at = start; at < start + s_kSharedBytes; at++)
        {
            window.push_back (whole[at] | 0x80);
            values.insert (whole[at] | 0x80);
        }

        if (values.size() < s_kSharedValues)
        {
            continue;
        }

        for (auto at = std::search (twice.begin(), twice.end(), window.begin(), window.end()); at != twice.end(); at = std::search (at + 1, twice.end(), window.begin(), window.end()))
        {
            if ((size_t) (at - twice.begin()) < other.size())
            {
                found = (count == 0) ? at : found;
                count++;
            }
        }

        if (count == 1)
        {
            outWhole = start;
            outOther = (size_t) (found - twice.begin());

            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::MergeReads
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::MergeReads (std::vector<Position> & ioPositions, const std::vector<Position> & earlier)
{
    for (const Position & before : earlier)
    {
        auto  found = std::find_if (ioPositions.begin(), ioPositions.end(), [&before] (const Position & each) { return each.position == before.position; });

        if (found == ioPositions.end())
        {
            ioPositions.push_back (before);
            continue;
        }

        found->reads.insert (found->reads.end(), before.reads.begin(), before.reads.end());
        found->delays.insert (found->delays.end(), before.delays.begin(), before.delays.end());
    }

    std::sort (ioPositions.begin(), ioPositions.end(), [] (const Position & a, const Position & b) { return a.position < b.position; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::FormatBuild
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkCapture::FormatBuild()
{
    return std::format ("Casso {} ({})", VERSION_STRING, CASSO_BUILD_COMMIT);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::FormatLinkVersions
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkCapture::FormatLinkVersions (Byte captureModule)
{
    std::string  versions;



    if (captureModule != 0)
    {
        versions = std::format ("program {}, capture module {}", LinkProgram::kProgramVersion, captureModule);
    }

    return versions;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::BuildWoz
//
//  Each whole track's stream, then each other position's: a separate one when
//  it has one, or that of a whole track beside it when it is a read of the
//  track (FindWholeTrack). A position up to one past lastPosition that wasn't
//  read has a standard disk's entry: a quarter track its nearer whole track's
//  stream, a half track none. A whole track with data but no stream isn't in
//  the image, and the result lists it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkCapture::BuildWoz (const std::vector<Position> & positions, int lastPosition, const std::string & imageDate, Byte drive, Result & outResult)
{
    HRESULT                 hr      = S_OK;
    DiskImage               image;
    std::map<int, Stream>   streams;
    std::map<int, int>      slots;
    std::map<int, int>      wholes;
    std::set<int>           read;
    std::map<int, size_t>   rotations;
    WozLoader::Edits        edits;
    int                     slot    = 0;



    outResult.woz.clear();
    outResult.unstable.clear();
    outResult.weak.clear();
    outResult.streams.clear();
    outResult.leftOut.clear();
    outResult.replaced.clear();

    for (const Position & position : positions)
    {
        Stream  stream;
        bool    unstable  = false;
        bool    hasWeak   = false;
        size_t  weakBytes = 0;

        read.insert (position.position);

        if (!MakeStream (position, stream, unstable))
        {
            if (HasData (position))
            {
                outResult.leftOut.push_back (position.position);
            }

            continue;
        }

        weakBytes       = (size_t) std::count (stream.weak.begin(), stream.weak.end(), true);
        hasWeak         = weakBytes > 0;
        stream.separate = position.position % 4 == 2 && position.reads.size() >= (size_t) kWholeReads;

        //  A head between two tracks reads both at once: its reads differ, or
        //  it has a neighbor's address fields with data fields that don't
        //  decode. Such a stream is dropped, and the position has a standard
        //  disk's entry. A stream a protection wrote there repeats cleanly,
        //  but for its stretches with no flux, which the drive reads as noise.
        if (position.position % 4 != 0 && (unstable || (!stream.noisy && weakBytes * s_kCrosstalkShare > stream.bytes.size()) || IsCrosstalk (stream.bytes, position.position)))
        {
            read.erase (position.position);
            continue;
        }

        //  A read that doesn't align isn't reported for a track whose every
        //  sector decodes: the checksums vouch for the stream, and a track of
        //  empty sectors, each like the next, has little to align a read by.
        if (unstable)
        {
            unstable = !HasEverySector (stream.bytes, position.position / 4);
        }

        if (unstable)
        {
            outResult.unstable.push_back (position.position);
        }

        if (hasWeak)
        {
            outResult.weak.push_back (position.position);
        }

        for (int sector : stream.replaced)
        {
            outResult.replaced.push_back ({ position.position, sector });
        }

        streams.emplace (position.position, std::move (stream));
    }

    UniteSyncZeros (streams);

    outResult.revolutionCycles = TimeRevolution (positions, streams);

    //  With no revolution timed, a track aligned as noisy is fitted to a
    //  drive's usual turn: FitNoise's estimate of a stretch is further off
    //  than any drive's speed is.
    for (auto & [position, stream] : streams)
    {
        double  cycles = outResult.revolutionCycles > 0.0 ? outResult.revolutionCycles : stream.noisy ? s_kTurnCycles : 0.0;

        FitGap (stream, cycles / s_kBitCycles);
    }

    PlaceTracks (positions, streams, outResult.revolutionCycles, rotations, outResult.synchronized);

    image.ClearQuarterTrackMap();

    for (auto & [position, stream] : streams)
    {
        int  whole = FindWholeTrack (streams, outResult.unstable, position);

        if (whole >= 0)
        {
            wholes[position] = whole;
            RemoveNotes (position, outResult);
            continue;
        }

        slots[position] = slot++;
    }

    image.EnsureTrackSlots (slot);

    for (auto & [position, stream] : streams)
    {
        auto  found   = slots.find (position);
        int   target  = (found != slots.end()) ? found->second : slots[wholes[position]];

        if (found != slots.end())
        {
            std::vector<Byte> &  packed = image.GetTrackBitsForWrite (target);

            image.ResizeTrack (target, stream.bits.size());
            std::fill (packed.begin(), packed.end(), (Byte) 0);

            size_t  turn = rotations.contains (position) ? rotations[position] : 0;

            for (size_t bit = 0; bit < stream.bits.size(); bit++)
            {
                size_t  to = (bit + turn) % stream.bits.size();

                packed[to / 8] |= (Byte) (stream.bits[bit] << (7 - to % 8));
            }

            outResult.streams.push_back (position);
        }

        image.SetQuarterTrackSlot (position, target);
    }

    for (int position = 1; position <= lastPosition + 1 && position < CassoLinkCodec::kQuarterTracks; position++)
    {
        int   nearer = (position % 4 == 1) ? position - 1 : position + 1;
        auto  found  = slots.find (nearer);

        if (position % 4 == 0 || position % 4 == 2 || read.contains (position) || found == slots.end())
        {
            continue;
        }

        image.SetQuarterTrackSlot (position, found->second);
    }

    //  A half track dropped as read across two tracks, between two quarter
    //  tracks a protection wrote, each with its own stream: a head there
    //  reads their data, and a loader can step there to read it, so it reads
    //  the lower one's stream rather than random bits.
    for (int position = 2; position + 1 < CassoLinkCodec::kQuarterTracks; position += 4)
    {
        auto  lower = slots.find (position - 1);

        if (read.contains (position) || streams.contains (position) || lower == slots.end() || !slots.contains (position + 1) || !std::ranges::any_of (positions, [position] (const Position & each) { return each.position == position; }))
        {
            continue;
        }

        image.SetQuarterTrackSlot (position, lower->second);
    }

    hr = WozLoader::Serialize (image, outResult.woz);
    CHR (hr);

    //  The boot sector format is track 0's: a 13-sector disk boots only from
    //  a Disk II with the 13-sector boot ROM.
    if (auto  zero = streams.find (0);  zero != streams.end())
    {
        bool  thirteen  = false;
        int   addressed = 0;

        CountSectors (zero->second.bytes, 0, thirteen, addressed);

        edits.bootSectorFormat = addressed == 0 ? WozLoader::kBootSectorUnknown : thirteen ? WozLoader::kBootSector13 : WozLoader::kBootSector16;
    }

    edits.meta.push_back ({ "image_date", imageDate });
    edits.meta.push_back ({ "notes", DescribeResult (outResult, drive) });
    edits.meta.push_back ({ s_kBuildKey, FormatBuild() });

    if (outResult.captureModule != 0)
    {
        edits.meta.push_back ({ s_kLinkKey, FormatLinkVersions (outResult.captureModule) });
    }

    hr = WozLoader::ApplyEdits (outResult.woz, edits);
    CHR (hr);

    //  The INFO chunk's synchronized and write-protected flags, which
    //  Serialize writes as 0, and the header's CRC of everything after the
    //  header again. A program that writes to the disk it runs from takes
    //  another path when the write fails, as Wizardry I's does after its title.
    outResult.writeProtected = std::any_of (positions.begin(), positions.end(), [] (const Position & position) { return position.writeProtected; });

    if (outResult.woz.size() > s_kInfoSynchronized)
    {
        outResult.woz[s_kInfoSynchronized] = outResult.synchronized   ? 1 : 0;
        outResult.woz[s_kInfoProtected]    = outResult.writeProtected ? 1 : 0;
        Write32 (outResult.woz, s_kWozCrcOffset, ZipArchive::ComputeCrc32 (std::span<const Byte> (outResult.woz).subspan (s_kWozHeaderBytes)));
    }

    hr = CaptureStamp::AddToWoz (positions, outResult, imageDate, outResult.woz);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::FindWholeTrack
//
//  The whole track below or above a position that the position reads; -1 for
//  a whole track's position or one with a separate stream. The first with
//  nearly the same stream is used, except for a half track read kWholeReads
//  times. Next is one that the position is a noisy read of (TrackCrosstalk),
//  the one with more of its bits when both are. A track whose reads don't
//  align isn't used for a noisy read, since its stream is a single read's.
//
////////////////////////////////////////////////////////////////////////////////

int CassoLinkCapture::FindWholeTrack (const std::map<int, Stream> & streams, const std::vector<int> & unstable, int position)
{
    auto       mine      = streams.find (position);
    const int  sides[]   = { position / 4 * 4, position / 4 * 4 + 4 };
    int        nearest   = -1;
    double     mostShare = 0.0;



    if (position % 4 == 0 || mine == streams.end())
    {
        return -1;
    }

    for (int whole : sides)
    {
        auto  found = streams.find (whole);

        if (!mine->second.separate && found != streams.end() && IsSameStream (mine->second.bytes, found->second.bytes))
        {
            return whole;
        }
    }

    for (int whole : sides)
    {
        auto    found = streams.find (whole);
        double  share = 0.0;

        if (found == streams.end() || std::ranges::find (unstable, whole) != unstable.end())
        {
            continue;
        }

        if (TrackCrosstalk::IsReadOf (mine->second.bits, found->second.bits, share) && share > mostShare)
        {
            nearest   = whole;
            mostShare = share;
        }
    }

    return nearest;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::RemoveNotes
//
//  Removes a position's weak bits and replaced sectors from the result, as
//  the image doesn't have its stream.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::RemoveNotes (int position, Result & ioResult)
{
    std::erase (ioResult.weak, position);
    std::erase_if (ioResult.replaced, [position] (const std::pair<int, int> & each) { return each.first == position; });
}
