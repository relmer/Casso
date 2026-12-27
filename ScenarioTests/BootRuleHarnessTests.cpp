#include "Pch.h"

#include "EhmTestHelper.h"
#include "Core/TextEncoding.h"
#include "DiskCheck/BootCheck.h"
#include "DiskCheck/BootImage.h"
#include "DiskCheck/BootProbe.h"
#include "Shell/MachineHost.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BootRuleHarnessTests
//
//  A record of boot checks on a folder of disk images, for judging rules that
//  end a probe early. Neither test runs unless its environment variable is
//  set.
//
//  Record: CASSO_BOOT_RULES_CORPUS has folders separated by semicolons, and
//  CASSO_BOOT_RULES_OUT the folder for the results. Each image is probed on
//  each machine the boot check tries, plus the //c for a 5.25-inch disk, for
//  the full run. slices.tsv has a row per slice: the drive, the screen, the
//  verdict Judge gives the boot so far, and where the CPU ran in the slice.
//  runs.tsv has a row per probe with its final verdict.
//
//  Verify: CASSO_BOOT_RULES_STOPS is a file of image, machine and slice
//  count rows. Each is probed again, unrecorded, with the run cut to that
//  many slices, and verify.tsv has the verdict.
//
////////////////////////////////////////////////////////////////////////////////

namespace BootRuleHarness
{
    struct Job
    {
        std::wstring       path;
        std::string        machine;
        std::vector<Byte>  disk;
        DiskFormat         format = DiskFormat::Dsk;
        int                slices = 0;
    };

    struct PcRegions
    {
        size_t  io       = 0;
        size_t  slotRom  = 0;
        size_t  zeroPage = 0;
        size_t  stack    = 0;
        size_t  text     = 0;
        size_t  high     = 0;
        size_t  ram      = 0;
    };

    static constexpr size_t   s_kTraceCapacity = 700'000;
    static constexpr size_t   s_kMaxFileBytes  = 40 * 1024 * 1024;
    static constexpr Word     s_kDosVector     = 0x03D0;
    static constexpr Byte     s_kJmp           = 0x4C;
    static constexpr DWORD    s_kPathChars     = 4096;
    static constexpr unsigned s_kSpareCores    = 2;





    ////////////////////////////////////////////////////////////////////////////
    //
    //  ReadEnvironment
    //
    ////////////////////////////////////////////////////////////////////////////

    static std::wstring ReadEnvironment (LPCWSTR name)
    {
        std::wstring  value (s_kPathChars, L'\0');
        DWORD         chars = GetEnvironmentVariableW (name, value.data(), s_kPathChars);



        value.resize (chars < s_kPathChars ? chars : 0);

        return value;
    }





    ////////////////////////////////////////////////////////////////////////////
    //
    //  CountRegions
    //
    ////////////////////////////////////////////////////////////////////////////

    static PcRegions CountRegions (const std::vector<Word> & pcs)
    {
        PcRegions  regions;



        for (Word pc : pcs)
        {
            if      (pc >= 0xC000 && pc <= 0xC0FF) { regions.io++;       }
            else if (pc >= 0xC100 && pc <= 0xCFFF) { regions.slotRom++;  }
            else if (pc <= 0x00FF)                 { regions.zeroPage++; }
            else if (pc <= 0x01FF)                 { regions.stack++;    }
            else if (pc >= 0x0400 && pc <= 0x07FF) { regions.text++;     }
            else if (pc >= 0xD000)                 { regions.high++;     }
            else                                   { regions.ram++;      }
        }

        return regions;
    }





    ////////////////////////////////////////////////////////////////////////////
    //
    //  Clean
    //
    //  A reason or a path with no tabs or line breaks, for a TSV cell.
    //
    ////////////////////////////////////////////////////////////////////////////

    static std::string Clean (std::string text)
    {
        std::replace (text.begin(), text.end(), '\t', ' ');
        std::replace (text.begin(), text.end(), '\n', ' ');
        std::replace (text.begin(), text.end(), '\r', ' ');

        return text;
    }





    ////////////////////////////////////////////////////////////////////////////
    //
    //  GetMachines
    //
    //  The machines the boot check tries, and the //c for a 5.25-inch disk.
    //
    ////////////////////////////////////////////////////////////////////////////

    static std::vector<std::string> GetMachines (const std::vector<Byte> & disk, DiskFormat format)
    {
        bool                      isThirteen = BootCheck::IsThirteenSector (disk, format);
        bool                      is35       = BootProbe::IsThreeAndAHalf (disk, format);
        bool                      isHard     = BootImage::IsHardDisk (disk, format);
        bool                      isAppleIII = BootImage::IsAppleIII (disk, format);
        std::vector<std::string>  machines   = BootCheck::GetMachines ("", isThirteen, is35, isHard, isAppleIII);



        if (!isThirteen && !is35 && !isHard && !isAppleIII)
        {
            machines.push_back ("Apple2c");
        }

        return machines;
    }





    ////////////////////////////////////////////////////////////////////////////
    //
    //  LoadJobs
    //
    //  Every image under the folders once, by its contents, on each machine.
    //
    ////////////////////////////////////////////////////////////////////////////

    static void LoadJobs (const std::wstring & folders, std::vector<Job> & outJobs)
    {
        std::set<size_t>          seen;
        std::wstringstream        list (folders);
        std::wstring              folder;



        while (std::getline (list, folder, L';'))
        {
            std::error_code  ec;

            for (auto it = std::filesystem::recursive_directory_iterator (folder, std::filesystem::directory_options::skip_permission_denied, ec);
                 it != std::filesystem::recursive_directory_iterator();
                 it.increment (ec))
            {
                std::string        narrow;
                std::vector<Byte>  bytes;
                std::vector<Byte>  disk;
                DiskFormat         format = DiskFormat::Dsk;
                size_t             hash   = 0;
                HRESULT            hr     = S_OK;

                if (ec || !it->is_regular_file (ec) || it->file_size (ec) > s_kMaxFileBytes)
                {
                    continue;
                }

                narrow = TextEncoding::WideToNarrow (it->path().wstring());

                if (!BootImage::IsKnownExtension (narrow))
                {
                    continue;
                }

                {
                    std::ifstream  in (it->path(), std::ios::binary);

                    bytes.assign (std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>());
                }

                hash = std::hash<std::string_view>() (std::string_view ((const char *) bytes.data(), bytes.size()));

                if (!seen.insert (hash).second)
                {
                    continue;
                }

                hr = BootImage::GetDisk (narrow, bytes, disk, format);

                if (FAILED (hr))
                {
                    continue;
                }

                for (const std::string & machine : GetMachines (disk, format))
                {
                    outJobs.push_back ({ it->path().wstring(), machine, disk, format, 0 });
                }
            }
        }
    }





    ////////////////////////////////////////////////////////////////////////////
    //
    //  RunAll
    //
    //  The jobs on every core but s_kSpareCores, below normal priority.
    //
    ////////////////////////////////////////////////////////////////////////////

    static void RunAll (std::vector<Job> & jobs, const std::function<void (Job &)> & run)
    {
        std::atomic<size_t>       next    { 0 };
        std::vector<std::thread>  threads;
        unsigned                  cores   = std::thread::hardware_concurrency();
        unsigned                  workers = cores > s_kSpareCores ? cores - s_kSpareCores : 1;



        for (unsigned i = 0; i < workers; i++)
        {
            threads.emplace_back ([&]()
            {
                SetThreadPriority (GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);

                for (size_t at = next++; at < jobs.size(); at = next++)
                {
                    run (jobs[at]);
                }
            });
        }

        for (std::thread & thread : threads)
        {
            thread.join();
        }
    }





    ////////////////////////////////////////////////////////////////////////////
    //
    //  RecordOne
    //
    //  One full probe, with a row per slice. The trace is on from the end of
    //  the first slice, so that slice has no regions.
    //
    ////////////////////////////////////////////////////////////////////////////

    static void RecordOne (Job & job, std::mutex & lock, std::ofstream & slices, std::ofstream & runs)
    {
        BootCheck::Built       built;
        std::string            error;
        BootReport             report;
        BootProbe::Limits      limits;
        std::string            name    = Clean (TextEncoding::WideToNarrow (job.path));
        std::ostringstream     rows;
        std::vector<Word>      pcs;
        auto                   start   = std::chrono::steady_clock::now();
        HRESULT                hr      = BootCheck::BuildInstalled (job.machine, built, error);
        double                 seconds = 0;
        std::string            text;



        //  The record is of the whole run, so a rule's stop can be compared
        //  with where the run would have ended.
        limits.endedSlices = limits.slices + 1;

        if (FAILED (hr))
        {
            std::lock_guard  guard (lock);

            runs << name << '\t' << job.machine << "\tbuild-failed\t0\t0\t" << Clean (error) << '\n';
            return;
        }

        hr = BootProbe::Probe (*built.host, *built.builder, job.disk, job.format, limits, report, nullptr,
                               [&] (MachineHost & host, const BootProbe::Trace & trace, const std::vector<uint32_t> & frame)
        {
            BootProbe::Trace          sofar = trace;
            const BootProbe::Sample & last  = trace.samples.back();
            std::string               reason;
            BootVerdict               verdict;
            PcRegions                 regions;

            BootProbe::ReadTextRows (host, sofar.rows);

            sofar.hasDos     = host.GetMemoryBus().ReadByte (s_kDosVector) == s_kJmp;
            sofar.isTextMode = !host.GetSoftSwitchMirror().graphicsMode;
            sofar.isBlank    = BootProbe::IsBlank (sofar.rows, sofar.isTextMode, frame);
            verdict          = BootProbe::Judge (sofar, limits, reason);

            host.GetCpu()->GetTracePcs (pcs);
            regions = CountRegions (pcs);
            host.GetCpu()->EnableTrace (s_kTraceCapacity);

            rows << name << '\t' << job.machine << '\t' << trace.samples.size() - 1 << '\t' << (last.isMotorOn ? 1 : 0) << '\t' << last.quarterTrack
                 << '\t' << std::format ("{:016X}", last.frameHash) << '\t' << trace.driveStarted << '\t' << BootProbe::GetVerdictName (verdict)
                 << '\t' << Clean (reason) << '\t' << pcs.size() << '\t' << regions.io << '\t' << regions.slotRom << '\t' << regions.zeroPage
                 << '\t' << regions.stack << '\t' << regions.text << '\t' << regions.high << '\t' << regions.ram
                 << '\t' << std::format ("{:04X}", last.pc) << '\t' << (host.GetCpu()->IsJammed() ? 1 : 0) << '\n';
        });

        seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        text    = rows.str();

        {
            std::lock_guard  guard (lock);

            slices << text;
            runs   << name << '\t' << job.machine << '\t' << (SUCCEEDED (hr) ? BootProbe::GetVerdictName (report.verdict) : "probe-failed")
                   << '\t' << std::count (text.begin(), text.end(), '\n') << '\t' << std::format ("{:.2f}", seconds)
                   << '\t' << Clean (report.reason) << '\n';
            runs.flush();
            slices.flush();
        }
    }





    ////////////////////////////////////////////////////////////////////////////
    //
    //  VerifyOne
    //
    ////////////////////////////////////////////////////////////////////////////

    static void VerifyOne (Job & job, std::mutex & lock, std::ofstream & out)
    {
        BootCheck::Built   built;
        std::string        error;
        BootReport         report;
        BootProbe::Limits  limits;
        HRESULT            hr     = BootCheck::BuildInstalled (job.machine, built, error);



        limits.slices      = job.slices;
        limits.endedSlices = limits.slices + 1;

        if (SUCCEEDED (hr))
        {
            hr = BootProbe::Probe (*built.host, *built.builder, job.disk, job.format, limits, report);
        }

        {
            std::lock_guard  guard (lock);

            out << Clean (TextEncoding::WideToNarrow (job.path)) << '\t' << job.machine << '\t' << job.slices << '\t'
                << (SUCCEEDED (hr) ? BootProbe::GetVerdictName (report.verdict) : "failed") << '\t' << Clean (report.reason) << '\n';
            out.flush();
        }
    }
}





TEST_CLASS (BootRuleHarnessTests)
{
public:

    TEST_METHOD (OnDemand_Record)
    {
        std::wstring              corpus = BootRuleHarness::ReadEnvironment (L"CASSO_BOOT_RULES_CORPUS");
        std::filesystem::path     out    = BootRuleHarness::ReadEnvironment (L"CASSO_BOOT_RULES_OUT");
        std::vector<BootRuleHarness::Job>  jobs;
        std::mutex                         lock;



        if (corpus.empty() || out.empty())
        {
            Logger::WriteMessage ("NOT RUN: set CASSO_BOOT_RULES_CORPUS and CASSO_BOOT_RULES_OUT to record");
            return;
        }

        std::filesystem::create_directories (out);
        BootRuleHarness::LoadJobs (corpus, jobs);
        Assert::IsFalse (jobs.empty(), L"The corpus has no disk images");

        {
            std::ofstream  slices (out / L"slices.tsv", std::ios::binary);
            std::ofstream  runs   (out / L"runs.tsv", std::ios::binary);

            slices << "image\tmachine\tslice\tmotor\tqtrack\thash\tdriveStarted\tverdict\treason\tinstructions\tio\tslotRom\tzeroPage\tstack\ttext\thigh\tram\tpc\tjammed\n";
            runs   << "image\tmachine\tverdict\tslices\tseconds\treason\n";

            BootRuleHarness::RunAll (jobs, [&] (BootRuleHarness::Job & job) { BootRuleHarness::RecordOne (job, lock, slices, runs); });
        }

        Logger::WriteMessage (std::format ("Recorded {} probes", jobs.size()).c_str());
    }


    TEST_METHOD (OnDemand_Verify)
    {
        std::wstring              stops = BootRuleHarness::ReadEnvironment (L"CASSO_BOOT_RULES_STOPS");
        std::filesystem::path     out   = BootRuleHarness::ReadEnvironment (L"CASSO_BOOT_RULES_OUT");
        std::vector<BootRuleHarness::Job>  jobs;
        std::mutex                         lock;
        std::string                        line;



        if (stops.empty() || out.empty())
        {
            Logger::WriteMessage ("NOT RUN: set CASSO_BOOT_RULES_STOPS and CASSO_BOOT_RULES_OUT to verify");
            return;
        }

        {
            std::ifstream  in (stops);

            while (std::getline (in, line))
            {
                std::istringstream  cells (line);
                std::string           path;
                std::string           machine;
                std::string           count;
                std::vector<Byte>     bytes;
                BootRuleHarness::Job  job;

                std::getline (cells, path, '\t');
                std::getline (cells, machine, '\t');
                std::getline (cells, count, '\t');

                {
                    std::ifstream  file (std::filesystem::path (TextEncoding::NarrowToWide (path)), std::ios::binary);

                    bytes.assign (std::istreambuf_iterator<char> (file), std::istreambuf_iterator<char>());
                }

                HRESULT  hrDisk = bytes.empty() ? E_FAIL : BootImage::GetDisk (path, bytes, job.disk, job.format);

                if (FAILED (hrDisk))
                {
                    continue;
                }

                job.path    = TextEncoding::NarrowToWide (path);
                job.machine = machine;
                job.slices  = std::stoi (count);
                jobs.push_back (std::move (job));
            }
        }

        Assert::IsFalse (jobs.empty(), L"The stops file has no rows");

        {
            std::ofstream  verify (out / L"verify.tsv", std::ios::binary);

            verify << "image\tmachine\tslices\tverdict\treason\n";

            BootRuleHarness::RunAll (jobs, [&] (BootRuleHarness::Job & job) { BootRuleHarness::VerifyOne (job, lock, verify); });
        }

        Logger::WriteMessage (std::format ("Verified {} cut runs", jobs.size()).c_str());
    }
};
