#include "Pch.h"

#include "Debugger/Reverse/KeyframeStore.h"
#include "Debugger/Reverse/ReverseController.h"
#include "Debugger/Reverse/SnapshotCompressor.h"
#include "Core/StateWriter.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Shell/FileRomSource.h"
#include "Shell/HeadlessMachineFactory.h"
#include "Shell/MachineBuilder.h"
#include "Shell/MachineHost.h"

#include "../../UnitTest/EmuTests/KeystrokeInjector.h"
#include "../../UnitTest/EmuTests/MachineIdle.h"
#include "../../UnitTest/EmuTests/TextScreenScraper.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Allocation counters
//
//  Every heap allocation the process makes goes through the replacements
//  below, so a timed window can report how many it made and how many bytes
//  they asked for. The process is single-threaded while it measures.
//
////////////////////////////////////////////////////////////////////////////////

static std::atomic<uint64_t>  s_allocCount = 0;
static std::atomic<uint64_t>  s_allocBytes = 0;
static std::atomic<uint64_t>  s_freeCount  = 0;





////////////////////////////////////////////////////////////////////////////////
//
//  operator new
//
////////////////////////////////////////////////////////////////////////////////

void * operator new (size_t size)
{
    void  * block = nullptr;



    s_allocCount.fetch_add (1, std::memory_order_relaxed);
    s_allocBytes.fetch_add (size, std::memory_order_relaxed);

    block = malloc (size ? size : 1);

    if (!block)
    {
        throw std::bad_alloc();
    }

    return block;
}





////////////////////////////////////////////////////////////////////////////////
//
//  operator delete
//
////////////////////////////////////////////////////////////////////////////////

void operator delete (void * block) noexcept
{
    if (block)
    {
        s_freeCount.fetch_add (1, std::memory_order_relaxed);
    }

    free (block);
}





////////////////////////////////////////////////////////////////////////////////
//
//  operator delete (sized)
//
////////////////////////////////////////////////////////////////////////////////

void operator delete (void * block, size_t) noexcept
{
    operator delete (block);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Workload programs
//
//  Typed at the DOS 3.3 prompt, a line at a time.
//
////////////////////////////////////////////////////////////////////////////////

static constexpr const char *  s_kHgrProgram[] =
{
    "NEW",
    "10 HGR : HCOLOR= 3 : HPLOT 0,0",
    "20 HCOLOR= RND (1) * 8 : HPLOT  TO RND (1) * 279, RND (1) * 159 : GOTO 20",
};

static constexpr const char *  s_kWriteProgram[] =
{
    "NEW",
    "10 D$ = CHR$ (4)",
    "20 PRINT D$;\"OPEN T\"",
    "30 PRINT D$;\"WRITE T\"",
    "40 FOR I = 1 TO 200: PRINT I: NEXT",
    "50 PRINT D$;\"CLOSE T\"",
    "60 PRINT D$;\"BSAVE B,A,L\"",
    "70 GOTO 20",
};





////////////////////////////////////////////////////////////////////////////////
//
//  RewindProfile
//
//  A profiling harness for reverse execution's recording cost. It builds a
//  real //e from the ROMs the emulator downloaded, boots DOS 3.3 from a copy
//  of a disk image held in memory, starts a workload, then runs a fixed
//  number of frames as fast as it can with recording on or off, or times
//  each capture step on its own. It never ships: no solution or release
//  staging refers to it.
//
////////////////////////////////////////////////////////////////////////////////

class RewindProfile
{
public:
    static int  Run (int argc, char ** argv);

private:
    struct Stats
    {
        double  minimum = 0;
        double  median  = 0;
        double  p90     = 0;
        double  maximum = 0;
        double  mean    = 0;
    };

    static constexpr uint64_t  kFrameCycles      = 17030;
    static constexpr double    kCpuHz            = 1020484.0;
    static constexpr uint64_t  kBootCycles       = 40'000'000ULL;
    static constexpr uint64_t  kLineCycles       = 3'000'000ULL;
    static constexpr uint64_t  kWarmupFrames     = 300;
    static constexpr uint64_t  kGameWarmupFrames = 1200;
    static constexpr int       kSlot6            = 6;
    static constexpr int       kDrive1           = 0;
    static constexpr Word      kBootRomEntry     = 0xC600;
    static constexpr Word      kIntCxRomOff      = 0xC006;
    static constexpr Word      kHiresStart       = 0x2000;
    static constexpr size_t    kHiresBytes       = 0x2000;
    static constexpr int       kArgWorkload      = 1;
    static constexpr int       kArgFrames        = 2;
    static constexpr int       kArgMode          = 3;
    static constexpr int       kArgDisk          = 4;
    static constexpr int       kArgRepeats       = 5;
    static constexpr int       kMinArgs          = 5;
    static constexpr double    kMicrosPerSecond  = 1e6;
    static constexpr double    kP90              = 0.9;
    static constexpr size_t    kPageBytes        = 256;

    static HRESULT   Mount         (MachineHost & host, const std::string & path);
    static HRESULT   StartWorkload (MachineHost & host, const std::string & workload);
    static HRESULT   RunTimed      (MachineHost & host, uint64_t frames, bool isRecording, int repeat);
    static HRESULT   RunMicro      (MachineHost & host, uint64_t frames);
    static uint64_t  HashHires     (MachineHost & host);
    static double    GetSeconds    ();
    static Stats     Summarize     (std::vector<double> samples);
    static void      PrintStats    (const char * label, const std::vector<double> & samples);
};





////////////////////////////////////////////////////////////////////////////////
//
//  RewindProfile::GetSeconds
//
////////////////////////////////////////////////////////////////////////////////

double RewindProfile::GetSeconds()
{
    LARGE_INTEGER  now  = {};
    LARGE_INTEGER  freq = {};



    QueryPerformanceCounter   (&now);
    QueryPerformanceFrequency (&freq);

    return (double) now.QuadPart / (double) freq.QuadPart;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RewindProfile::Summarize
//
////////////////////////////////////////////////////////////////////////////////

RewindProfile::Stats RewindProfile::Summarize (std::vector<double> samples)
{
    Stats   stats;
    double  total = 0;



    if (samples.empty())
    {
        return stats;
    }

    std::sort (samples.begin(), samples.end());

    for (double sample : samples)
    {
        total += sample;
    }

    stats.minimum = samples.front();
    stats.median  = samples[samples.size() / 2];
    stats.p90     = samples[(size_t) ((double) (samples.size() - 1) * kP90)];
    stats.maximum = samples.back();
    stats.mean    = total / (double) samples.size();

    return stats;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RewindProfile::PrintStats
//
//  Samples are in seconds; printed in microseconds.
//
////////////////////////////////////////////////////////////////////////////////

void RewindProfile::PrintStats (const char * label, const std::vector<double> & samples)
{
    Stats  stats = Summarize (samples);



    printf ("  %-28s n=%6zu  min %9.1f  median %9.1f  p90 %9.1f  max %9.1f  mean %9.1f us\n",
            label,
            samples.size(),
            stats.minimum * kMicrosPerSecond,
            stats.median  * kMicrosPerSecond,
            stats.p90     * kMicrosPerSecond,
            stats.maximum * kMicrosPerSecond,
            stats.mean    * kMicrosPerSecond);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RewindProfile::HashHires
//
//  The main-memory hires page 1, so a run can show the guest kept drawing.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t RewindProfile::HashHires (MachineHost & host)
{
    std::vector<Byte>  bytes (kHiresBytes, 0);
    size_t             i     = 0;



    for (i = 0; i < kHiresBytes; i++)
    {
        bytes[i] = host.GetMemoryBus().ReadByte ((Word) (kHiresStart + i));
    }

    return KeyframeStore::ComputeChecksum (bytes.data(), bytes.size());
}





////////////////////////////////////////////////////////////////////////////////
//
//  RewindProfile::Mount
//
//  Reads the image into memory and mounts the bytes in slot 6 drive 1, then
//  parks the processor on the boot ROM. The file is only read; a flush would
//  go to the path given, which the caller points at a scratch copy.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT RewindProfile::Mount (MachineHost & host, const std::string & path)
{
    HRESULT            hr     = S_OK;
    std::ifstream      in     (path, std::ios::binary);
    std::vector<Byte>  bytes;
    DiskImage        * image  = nullptr;
    bool               isOpen = in.is_open();
    bool               isWoz  = path.ends_with (".woz");



    CBR (isOpen);

    bytes.assign (std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>());

    host.PowerCycle();

    hr = host.GetDiskStore().MountFromBytes (kSlot6, kDrive1, path, isWoz ? DiskFormat::Woz : DiskFormat::Dsk, bytes);
    CHR (hr);

    image = host.GetDiskStore().GetImage (kSlot6, kDrive1);
    CBRA (image);

    host.GetRefs().diskController->SetExternalDisk (kDrive1, image);
    host.GetMemoryBus().WriteByte (kIntCxRomOff, 0);
    host.GetCpu()->SetPC (kBootRomEntry);
    host.GetDiskStore().SetFlushHold (true);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RewindProfile::StartWorkload
//
//  hgr: under DOS 3.3, an Applesoft loop drawing random hires lines without
//  end. write: under DOS 3.3, an Applesoft loop that writes a text file and
//  BSAVEs part of the hires page over and over, so the drive writes all the
//  time. game: a game disk left in its attract mode, machine code redrawing
//  hires memory every frame.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT RewindProfile::StartWorkload (MachineHost & host, const std::string & workload)
{
    HRESULT  hr      = S_OK;
    bool     isHgr   = workload == "hgr";
    bool     isWrite = workload == "write";
    bool     isGame  = workload == "game";



    CBR (isHgr || isWrite || isGame);

    if (isGame)
    {
        host.RunCycles (kGameWarmupFrames * kFrameCycles);
    }
    else
    {
        MachineIdle::RunUntilIdle (host, kBootCycles);

        for (const char * line : isHgr ? std::span<const char * const> (s_kHgrProgram) : std::span<const char * const> (s_kWriteProgram))
        {
            KeystrokeInjector::InjectLine (host, line, kLineCycles);
        }

        KeystrokeInjector::InjectLine (host, "RUN", kLineCycles);
    }

    host.RunCycles (kWarmupFrames * kFrameCycles);

    for (const std::string & row : TextScreenScraper::Scrape (host))
    {
        printf ("  | %s\n", row.c_str());
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RewindProfile::RunTimed
//
//  Runs the frames one at a time, timing each, with history recording at the
//  defaults or off.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT RewindProfile::RunTimed (MachineHost & host, uint64_t frames, bool isRecording, int repeat)
{
    HRESULT                             hr          = S_OK;
    std::unique_ptr<ReverseController>  controller;
    std::vector<double>                 frameTimes;
    std::vector<double>                 frameAllocs;
    std::vector<double>                 frameBytes;
    uint64_t                            countBefore = 0;
    uint64_t                            bytesBefore = 0;
    uint64_t                            hashBefore  = HashHires (host);
    uint64_t                            hashAfter   = 0;
    uint64_t                            allocs      = 0;
    uint64_t                            allocBytes  = 0;
    uint64_t                            frees       = 0;
    double                              start       = 0;
    double                              frameStart  = 0;
    double                              elapsed     = 0;
    uint64_t                            frame       = 0;
    DiskImage                         * image       = host.GetDiskStore().GetImage (kSlot6, kDrive1);



    frameTimes.reserve  ((size_t) frames);
    frameAllocs.reserve ((size_t) frames);
    frameBytes.reserve  ((size_t) frames);

    // Both modes hold the automatic flushes, so neither writes the image file
    // and the two compare the same work.
    host.GetDiskStore().SetFlushHold (true);

    if (isRecording)
    {
        controller = std::make_unique<ReverseController> (host);

        hr = controller->Start (ReverseSettings());
        CHR (hr);
    }

    allocs     = s_allocCount.load();
    allocBytes = s_allocBytes.load();
    frees      = s_freeCount.load();
    start      = GetSeconds();

    for (frame = 0; frame < frames; frame++)
    {
        countBefore = s_allocCount.load();
        bytesBefore = s_allocBytes.load();
        frameStart  = GetSeconds();

        host.RunCycles (kFrameCycles);

        frameTimes.push_back (GetSeconds() - frameStart);
        frameAllocs.push_back ((double) (s_allocCount.load() - countBefore) / kMicrosPerSecond);
        frameBytes.push_back  ((double) (s_allocBytes.load() - bytesBefore) / kMicrosPerSecond);
    }

    elapsed    = GetSeconds() - start;
    allocs     = s_allocCount.load() - allocs;
    allocBytes = s_allocBytes.load() - allocBytes;
    frees      = s_freeCount.load()  - frees;
    hashAfter  = HashHires (host);

    printf ("run %d recording=%s frames=%llu elapsed=%.3f s  %.2fx real time  %.1f us/frame\n",
            repeat,
            isRecording ? "on" : "off",
            (unsigned long long) frames,
            elapsed,
            (double) (frames * kFrameCycles) / kCpuHz / elapsed,
            elapsed / (double) frames * kMicrosPerSecond);

    PrintStats ("frame time", frameTimes);
    PrintStats ("allocs/frame (count)", frameAllocs);
    PrintStats ("alloc bytes/frame (bytes)", frameBytes);

    printf ("  allocations %llu (%llu bytes), frees %llu, hires changed=%s, disk dirty=%s\n",
            (unsigned long long) allocs,
            (unsigned long long) allocBytes,
            (unsigned long long) frees,
            hashBefore != hashAfter ? "yes" : "no",
            (image != nullptr && image->IsDirty()) ? "yes" : "no");

    if (controller)
    {
        printf ("  keyframes %zu (%zu bytes), checkpoints %zu of %zu (%zu bytes), journal %zu\n",
                controller->GetKeyframes().GetCount(),
                controller->GetKeyframes().GetByteCount(),
                controller->GetRing().GetCheckpointCount(),
                controller->GetRing().GetCheckpointLimit(),
                controller->GetRing().GetByteCount(),
                host.GetInputJournal().GetEndIndex());

        controller->Stop();
        host.GetDiskStore().SetFlushHold (true);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RewindProfile::RunMicro
//
//  Each capture step on its own, once per frame: the save with and without
//  sharing, the checksum, the XOR, the compression of a whole snapshot and
//  of a difference, and the keyframe store's whole Add.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT RewindProfile::RunMicro (MachineHost & host, uint64_t frames)
{
    HRESULT              hr        = S_OK;
    StateWriter          writer;
    StateWriter          sharing;
    KeyframeStore        store;
    SnapshotCompressor   compressor;
    KeyframeSettings     settings;
    std::vector<Byte>    whole;
    std::vector<Byte>    diff;
    std::vector<Byte>    packed;
    std::vector<double>  saveTimes;
    std::vector<double>  shareTimes;
    std::vector<double>  sumTimes;
    std::vector<double>  xorTimes;
    std::vector<double>  packWholeTimes;
    std::vector<double>  packDiffTimes;
    std::vector<double>  addTimes;
    std::vector<double>  copyTimes;
    std::vector<double>  diffPackedBytes;
    std::vector<double>  changedPages;
    uint64_t             frame     = 0;
    uint64_t             checksum  = 0;
    size_t               i         = 0;
    size_t               pages     = 0;
    double               t0        = 0;
    size_t               ownBytes  = 0;
    size_t               allocs    = 0;
    std::vector<Byte>    copy;



    store.Configure (settings);

    for (frame = 0; frame < frames; frame++)
    {
        host.RunCycles (kFrameCycles);

        t0 = GetSeconds();
        writer.Reuse (writer.TakeBytes());
        writer.SetSharing (false);
        hr = host.SaveState (writer);
        CHR (hr);
        saveTimes.push_back (GetSeconds() - t0);

        t0 = GetSeconds();
        sharing.Reuse (sharing.TakeBytes());
        sharing.SetSharing (true);
        hr = host.SaveState (sharing);
        CHR (hr);
        shareTimes.push_back (GetSeconds() - t0);
        ownBytes = sharing.GetBytes().size();

        const std::vector<Byte> & state = writer.GetBytes();

        t0 = GetSeconds();
        checksum ^= KeyframeStore::ComputeChecksum (state.data(), state.size());
        sumTimes.push_back (GetSeconds() - t0);


        if (whole.size() != state.size())
        {
            whole = state;
            diff.assign (state.size(), 0);
        }

        t0 = GetSeconds();

        for (i = 0; i < state.size(); i++)
        {
            diff[i] = state[i] ^ whole[i];
        }

        xorTimes.push_back (GetSeconds() - t0);

        pages = 0;
        for (i = 0; copy.size() == state.size() && i < state.size(); i += kPageBytes)
        {
            if (memcmp (state.data() + i, copy.data() + i, std::min<size_t> (kPageBytes, state.size() - i)) != 0)
            {
                pages++;
            }
        }

        changedPages.push_back ((double) pages / kMicrosPerSecond);

        t0 = GetSeconds();
        copy.assign (state.begin(), state.end());
        copyTimes.push_back (GetSeconds() - t0);

        t0 = GetSeconds();
        hr = compressor.Compress (state.data(), state.size(), packed);
        CHR (hr);
        packWholeTimes.push_back (GetSeconds() - t0);

        t0 = GetSeconds();
        hr = compressor.Compress (diff.data(), diff.size(), packed);
        CHR (hr);
        packDiffTimes.push_back (GetSeconds() - t0);
        diffPackedBytes.push_back ((double) packed.size() / kMicrosPerSecond);

        allocs = s_allocCount.load();
        t0     = GetSeconds();
        hr     = store.Add (frame, frame * kFrameCycles, state);
        CHR (hr);
        addTimes.push_back (GetSeconds() - t0);
        allocs = s_allocCount.load() - allocs;
    }

    printf ("micro frames=%llu state=%zu bytes, sharing-writer own bytes=%zu, store %zu keyframes %zu bytes, last Add allocs=%zu (checksum %llx)\n",
            (unsigned long long) frames,
            writer.GetBytes().size(),
            ownBytes,
            store.GetCount(),
            store.GetByteCount(),
            allocs,
            (unsigned long long) checksum);

    PrintStats ("SaveState (whole)",       saveTimes);
    PrintStats ("SaveState (sharing)",     shareTimes);
    PrintStats ("ComputeChecksum",         sumTimes);
    PrintStats ("memcpy of state",         copyTimes);
    PrintStats ("XOR vs group whole",      xorTimes);
    PrintStats ("Compress whole",          packWholeTimes);
    PrintStats ("Compress XOR diff",       packDiffTimes);
    PrintStats ("KeyframeStore::Add",      addTimes);
    PrintStats ("diff packed (MB, not us)", diffPackedBytes);
    PrintStats ("256B pages changed/frame (count, not us)", changedPages);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RewindProfile::Run
//
//  RewindProfile <hgr|write|game> <frames> <on|off|micro> <disk copy> [repeats]
//
////////////////////////////////////////////////////////////////////////////////

int RewindProfile::Run (int argc, char ** argv)
{
    HRESULT                hr       = S_OK;
    MachineHost            host;
    MachineBuildServices   services;
    MachineBuilder         builder  (host, services);
    FileRomSource          source;
    std::string            error;
    std::string            mode;
    uint64_t               frames   = 0;
    int                    repeats  = 1;
    int                    repeat   = 0;
    bool                   hasArgs  = argc >= kMinArgs;



    CBRF (hasArgs, printf ("usage: RewindProfile <hgr|write|game> <frames> <on|off|both|micro> <disk copy> [repeats]\n"));

    frames = std::stoull (argv[kArgFrames]);
    mode   = argv[kArgMode];

    if (argc > kArgRepeats)
    {
        repeats = std::stoi (argv[kArgRepeats]);
    }

    hr = HeadlessMachineFactory::Build (host, builder, source, "Apple2e", HeadlessMachineFactory::Slots::AsShipped,
                                        HeadlessMachineFactory::kDefaultSeed, error);
    CHRF (hr, printf ("build failed: %s\n", error.c_str()));

    hr = Mount (host, argv[kArgDisk]);
    CHRF (hr, printf ("mount failed\n"));

    hr = StartWorkload (host, argv[kArgWorkload]);
    CHRF (hr, printf ("unknown workload\n"));

    if (mode == "micro")
    {
        hr = RunMicro (host, frames);
        CHR (hr);
    }

    for (repeat = 0; mode != "micro" && repeat < repeats; repeat++)
    {
        if (mode == "off" || mode == "both")
        {
            hr = RunTimed (host, frames, false, repeat);
            CHR (hr);
        }

        if (mode == "on" || mode == "both")
        {
            hr = RunTimed (host, frames, true, repeat);
            CHR (hr);
        }
    }

Error:
    return SUCCEEDED (hr) ? 0 : 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  main
//
////////////////////////////////////////////////////////////////////////////////

int main (int argc, char ** argv)
{
    return RewindProfile::Run (argc, argv);
}
