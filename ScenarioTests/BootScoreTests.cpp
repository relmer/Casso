#include "Pch.h"

#include "EhmTestHelper.h"
#include "Core/TextEncoding.h"
#include "DiskCheck/BootCheck.h"
#include "DiskCheck/BootImage.h"
#include "DiskCheck/BootProbe.h"
#include "DiskCheck/UnemulatedHardware.h"
#include "Update/Sha256Digest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BootScoreTests
//
//  The boot check run, as Casso Explorer runs it, over the disks listed in
//  ScenarioTests/BootInventory.tsv, each with the verdict a person found by
//  booting it. The score is the count of disks whose verdict matches. A
//  false pass is a disk that doesn't boot judged booted; a false failure is
//  one that boots judged did-not-boot or not-bootable.
//
//  A row's root is repo, for a path under the repository, or downloads, for
//  a path under the user's Downloads folder. A disk that isn't on this
//  machine, or whose contents don't match the row's hash, is skipped. The
//  test fails when no disk could be checked.
//
//  CASSO_BOOT_SCORE_OUT, when set, is a folder for score.tsv and each disk's
//  final screen as a bitmap.
//
////////////////////////////////////////////////////////////////////////////////

namespace BootScore
{
    struct Row
    {
        std::string               root;
        std::string               path;
        std::string               hash;
        std::string               machine;
        std::string               expected;
        std::string               note;
        std::filesystem::path     file;
        std::vector<Byte>         disk;
        DiskFormat                format   = DiskFormat::Dsk;
        std::string               verdict;
        std::string               reason;
        std::string               ranOn;
        std::vector<uint32_t>     frame;
        int                       width    = 0;
        int                       height   = 0;
        std::vector<std::string>  rows;
        double                    seconds  = 0;
    };

    static constexpr const char *  s_kpszInventory = "ScenarioTests/BootInventory.tsv";
    static constexpr size_t        s_kHashChars    = 16;
    static constexpr DWORD         s_kPathChars    = 4096;
    static constexpr unsigned      s_kSpareCores   = 2;
    static constexpr size_t        s_kColumns      = 6;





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
    //  FindRepoRoot
    //
    //  The first parent of the working directory with the inventory in it.
    //
    ////////////////////////////////////////////////////////////////////////////

    static std::filesystem::path FindRepoRoot()
    {
        std::error_code        ec;
        std::filesystem::path  at = std::filesystem::current_path (ec);



        while (!at.empty() && !std::filesystem::exists (at / s_kpszInventory, ec))
        {
            std::filesystem::path  parent = at.parent_path();

            at = parent == at ? std::filesystem::path() : parent;
        }

        return at;
    }





    ////////////////////////////////////////////////////////////////////////////
    //
    //  GetHash
    //
    //  The first s_kHashChars hex digits of the bytes' SHA-256, lowercase, as
    //  as Get-FileHash computes it, in lowercase.
    //
    ////////////////////////////////////////////////////////////////////////////

    static std::string GetHash (const std::vector<Byte> & bytes)
    {
        std::vector<Byte>  digest;
        std::string        hex;



        AssertSucceeded (Sha256Digest::Compute (bytes, digest));

        for (Byte each : digest)
        {
            hex += std::format ("{:02x}", each);
        }

        return hex.substr (0, s_kHashChars);
    }





    ////////////////////////////////////////////////////////////////////////////
    //
    //  ReadInventory
    //
    //  Tab-separated: root, path, hash, machine, verdict, note. A
    //  line that begins with # and a blank line are passed over.
    //
    ////////////////////////////////////////////////////////////////////////////

    static void ReadInventory (const std::filesystem::path & repo, std::vector<Row> & outRows)
    {
        std::ifstream          in (repo / s_kpszInventory);
        std::string            line;
        std::filesystem::path  downloads = std::filesystem::path (ReadEnvironment (L"USERPROFILE")) / L"Downloads";



        while (std::getline (in, line))
        {
            std::istringstream        cells (line);
            std::vector<std::string>  parts;
            std::string               cell;
            Row                       row;

            if (!line.empty() && line.back() == '\r')
            {
                line.pop_back();
                cells = std::istringstream (line);
            }

            if (line.empty() || line[0] == '#')
            {
                continue;
            }

            while (std::getline (cells, cell, '\t'))
            {
                parts.push_back (cell);
            }

            Assert::IsTrue (parts.size() >= s_kColumns - 1, TextEncoding::Utf8ToWide ("Inventory row has too few columns: " + line).c_str());

            parts.resize (s_kColumns);

            row.root     = parts[0];
            row.path     = parts[1];
            row.hash     = parts[2];
            row.machine  = parts[3];
            row.expected = parts[4];
            row.note     = parts[5];
            row.file     = (row.root == "repo" ? repo : downloads) / std::filesystem::path (TextEncoding::Utf8ToWide (row.path));

            outRows.push_back (std::move (row));
        }
    }





    ////////////////////////////////////////////////////////////////////////////
    //
    //  TryLoad
    //
    //  Whether the row's file is here, with the row's contents, as a disk.
    //  outWhy has the reason when it isn't.
    //
    ////////////////////////////////////////////////////////////////////////////

    static bool TryLoad (Row & row, std::string & outWhy)
    {
        std::vector<Byte>  bytes;
        std::error_code    ec;
        std::string        hash;
        HRESULT            hr     = S_OK;



        if (!std::filesystem::is_regular_file (row.file, ec))
        {
            outWhy = "not on this machine";
            return false;
        }

        {
            std::ifstream  in (row.file, std::ios::binary);

            bytes.assign (std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>());
        }

        hash = GetHash (bytes);

        if (!row.hash.empty() && row.hash != hash)
        {
            outWhy = std::format ("contents differ: hash {}", hash);
            return false;
        }

        row.hash = hash;

        hr = BootImage::GetDisk (row.path, bytes, row.disk, row.format);

        if (FAILED (hr))
        {
            outWhy = "not a disk image Casso reads";
            return false;
        }

        return true;
    }





    ////////////////////////////////////////////////////////////////////////////
    //
    //  CheckOne
    //
    //  BootCheck::Run with the limits Casso Explorer uses.
    //
    ////////////////////////////////////////////////////////////////////////////

    static void CheckOne (Row & row)
    {
        BootProbe::Limits         limits;
        BootReport                report;
        std::vector<std::string>  missing;
        auto                      start  = std::chrono::steady_clock::now();
        HRESULT                   hr     = S_OK;



        limits.isBackground = true;

        hr = BootCheck::Run (row.disk, row.format, row.machine, limits, BootCheck::BuildInstalled, report, row.ranOn, missing);

        row.seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        row.verdict = SUCCEEDED (hr) ? BootProbe::GetVerdictName (report.verdict) : "failed";
        row.reason  = report.reason;
        row.frame   = std::move (report.frame);
        row.width   = report.width;
        row.height  = report.height;
        row.rows    = std::move (report.rows);
    }





    ////////////////////////////////////////////////////////////////////////////
    //
    //  RunAll
    //
    ////////////////////////////////////////////////////////////////////////////

    static void RunAll (std::vector<Row *> & rows)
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

                for (size_t at = next++; at < rows.size(); at = next++)
                {
                    CheckOne (*rows[at]);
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
    //  WriteBitmap
    //
    //  A top-down 32-bit BMP of the frame.
    //
    ////////////////////////////////////////////////////////////////////////////

    static void WriteBitmap (const std::filesystem::path & file, const Row & row)
    {
        BITMAPFILEHEADER  header = {};
        BITMAPINFOHEADER  info   = {};
        DWORD             pixels = (DWORD) (row.frame.size() * sizeof (uint32_t));
        std::ofstream     out (file, std::ios::binary);



        if (row.frame.empty())
        {
            return;
        }

        header.bfType    = 0x4D42;
        header.bfOffBits = sizeof (header) + sizeof (info);
        header.bfSize    = header.bfOffBits + pixels;
        info.biSize      = sizeof (info);
        info.biWidth     = row.width;
        info.biHeight    = -row.height;
        info.biPlanes    = 1;
        info.biBitCount  = 32;
        info.biSizeImage = pixels;

        out.write ((const char *) &header, sizeof (header));
        out.write ((const char *) &info, sizeof (info));
        out.write ((const char *) row.frame.data(), pixels);
    }





    ////////////////////////////////////////////////////////////////////////////
    //
    //  IsBootedVerdict, IsFailedVerdict
    //
    ////////////////////////////////////////////////////////////////////////////

    static bool IsBootedVerdict (const std::string & verdict)
    {
        return verdict == "booted";
    }

    static bool IsFailedVerdict (const std::string & verdict)
    {
        return verdict == "did-not-boot" || verdict == "not-bootable";
    }
}





TEST_CLASS (BootScoreTests)
{
public:

    TEST_METHOD (ScoreBootCheckOnInventory)
    {
        std::filesystem::path       repo     = BootScore::FindRepoRoot();
        std::filesystem::path       out      = BootScore::ReadEnvironment (L"CASSO_BOOT_SCORE_OUT");
        std::vector<BootScore::Row>    rows;
        std::vector<BootScore::Row *>  checked;
        std::ostringstream             log;
        std::ostringstream             table;
        size_t                         matched   = 0;
        size_t                         falsePass = 0;
        size_t                         falseFail = 0;
        size_t                         index     = 0;



        Assert::IsFalse (repo.empty(), L"BootInventory.tsv wasn't found in a parent of the working directory");

        BootScore::ReadInventory (repo, rows);
        Assert::IsFalse (rows.empty(), L"The inventory has no rows");

        for (BootScore::Row & row : rows)
        {
            std::string  why;

            if (BootScore::TryLoad (row, why))
            {
                checked.push_back (&row);
            }
            else
            {
                log << std::format ("SKIPPED {}: {}\n", row.path, why);
            }
        }

        Assert::IsFalse (checked.empty(), L"No disk in the inventory is on this machine");

        BootScore::RunAll (checked);

        table << "path\thash\texpected\tverdict\tmachine\tseconds\treason\n";

        for (BootScore::Row * row : checked)
        {
            bool  isMatch = row->verdict == row->expected;

            matched   += isMatch ? 1 : 0;
            falsePass += !BootScore::IsBootedVerdict (row->expected) && BootScore::IsBootedVerdict (row->verdict) ? 1 : 0;
            falseFail += BootScore::IsBootedVerdict (row->expected) && BootScore::IsFailedVerdict (row->verdict) ? 1 : 0;

            if (!isMatch)
            {
                log << std::format ("MISMATCH {}: expected {}, got {} on {}. {}\n", row->path, row->expected, row->verdict, row->ranOn, row->reason);
            }

            table << row->path << '\t' << row->hash << '\t' << row->expected << '\t' << row->verdict << '\t' << row->ranOn
                  << '\t' << std::format ("{:.1f}", row->seconds) << '\t' << row->reason << '\n';

            if (!out.empty())
            {
                std::filesystem::create_directories (out);
                BootScore::WriteBitmap (out / std::format (L"{:03}.bmp", index), *row);

                {
                    std::ofstream  text (out / std::format (L"{:03}.txt", index), std::ios::binary);

                    text << row->path << '\n' << row->verdict << ": " << row->reason << '\n';

                    for (const std::string & screen : row->rows)
                    {
                        text << screen << '\n';
                    }
                }
            }

            index++;
        }

        log << std::format ("SCORE {} of {} match; {} false passes, {} false failures; {} skipped\n",
                            matched, checked.size(), falsePass, falseFail, rows.size() - checked.size());

        if (!out.empty())
        {
            std::ofstream  file (out / L"score.tsv", std::ios::binary);

            file << table.str() << log.str();
        }

        Logger::WriteMessage (log.str().c_str());
    }


    //  UnemulatedHardware finds every disk a person found needs an Apple ///,
    //  an Apple IIgs or a Z-80 card, from the image alone, and no other disk.
    //  A disk that boots marked not tested is the worst result, so every row
    //  of the inventory is checked.
    TEST_METHOD (UnemulatedHardwareMatchesTheInventory)
    {
        std::filesystem::path          repo    = BootScore::FindRepoRoot();
        std::vector<BootScore::Row>    rows;
        std::ostringstream             log;
        size_t                         checked = 0;
        size_t                         wrong   = 0;



        Assert::IsFalse (repo.empty(), L"BootInventory.tsv wasn't found in a parent of the working directory");

        BootScore::ReadInventory (repo, rows);
        Assert::IsFalse (rows.empty(), L"The inventory has no rows");

        for (BootScore::Row & row : rows)
        {
            std::string  why;
            std::string  needs;
            bool         isExpected = row.expected == BootProbe::GetVerdictName (BootVerdict::NotTested);

            if (!BootScore::TryLoad (row, why))
            {
                log << std::format ("SKIPPED {}: {}\n", row.path, why);
                continue;
            }

            needs = UnemulatedHardware::Find (row.disk, row.format);
            checked++;

            if (needs.empty() == isExpected)
            {
                wrong++;
                log << std::format ("WRONG {}: expected {}, found \"{}\"\n", row.path, row.expected, needs);
            }
            else if (isExpected)
            {
                log << std::format ("FOUND {}: {}\n", row.path, needs);
            }
        }

        log << std::format ("{} of {} disks wrong\n", wrong, checked);
        Logger::WriteMessage (log.str().c_str());

        Assert::IsTrue (checked > 0, L"No disk in the inventory is on this machine");
        Assert::AreEqual ((size_t) 0, wrong, TextEncoding::Utf8ToWide (log.str()).c_str());
    }
};
