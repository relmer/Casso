#include "Pch.h"
#include "EhmTestHelper.h"
#include "Config/Win32FileSystem.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SharedPrefsFileTests
//
//  Two Cassos reading and replacing one settings file at once, against a
//  real file: neither a read nor a replace fails. A Casso that started
//  while another replaced UserPrefs.json used to load its machine's stock
//  settings, and a save made while another Casso read the file failed.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SharedPrefsFileTests)
{
public:

    TEST_METHOD (ReadsAndReplacesAtOnce_AllSucceed)
    {
        constexpr int   kMinCount  = 100;
        constexpr auto  kOverlap   = std::chrono::milliseconds (300);
        constexpr auto  kTimeLimit = std::chrono::seconds (10);

        Win32FileSystem        fs;
        std::error_code        ec;
        std::filesystem::path  dir  = std::filesystem::temp_directory_path (ec)
                                      / std::format (L"casso-shared-prefs-{}-{}", GetCurrentProcessId(), GetTickCount64());
        std::wstring           path = (dir / L"UserPrefs.json").wstring();
        std::atomic<int>   writeFailures   { 0 };
        std::atomic<int>   writes          { 0 };
        std::atomic<bool>  done            { false };
        int                readFailures    = 0;
        int                reads           = 0;
        std::string        content;
        HRESULT            hr              = S_OK;
        HRESULT            firstFailedHr   = S_OK;
        size_t             firstFailedSize = 0;
        auto               start           = std::chrono::steady_clock::now();
        auto               elapsed         = std::chrono::steady_clock::duration::zero();



        std::filesystem::create_directories (dir, ec);
        AssertSucceeded (fs.WriteAllText (path, std::string (5000, 'x')));

        start = std::chrono::steady_clock::now();

        std::thread  writer ([&] ()
        {
            Win32FileSystem  writerFs;

            while (!done)
            {
                HRESULT  written = writerFs.WriteAllText (path, std::string (5000, (char) ('a' + writes % 26)));

                writeFailures += FAILED (written) ? 1 : 0;
                writes++;
            }
        });

        //  The overlap lasts kOverlap, and longer on a slow disk, until the
        //  reads and the writes are each past kMinCount.
        while (elapsed < kOverlap || ((reads <= kMinCount || writes <= kMinCount) && elapsed < kTimeLimit))
        {
            hr = fs.ReadAllText (path, content);

            if (FAILED (hr) || content.size() != 5000)
            {
                if (readFailures == 0)
                {
                    firstFailedHr   = hr;
                    firstFailedSize = content.size();
                }

                readFailures++;
            }

            reads++;
            elapsed = std::chrono::steady_clock::now() - start;
        }

        done = true;
        writer.join();
        std::filesystem::remove_all (dir, ec);

        Assert::IsTrue   (reads > kMinCount && writes > kMinCount, std::format (L"{} reads and {} writes", reads, writes.load()).c_str());
        Assert::AreEqual (0, readFailures,         std::format (L"reads that failed; the first returned hr=0x{:08X} and {} bytes",
                                                                (unsigned) firstFailedHr, firstFailedSize).c_str());
        Assert::AreEqual (0, writeFailures.load(), L"replaces that failed");
    }


    //  Each thread reads a count and writes it back one higher. Without the
    //  lock, two threads read the same count and one increment is lost.
    TEST_METHOD (RunLocked_ConcurrentReadModifyWrites_LoseNothing)
    {
        constexpr int  kThreads    = 4;
        constexpr int  kIncrements = 25;

        Win32FileSystem           fs;
        std::error_code           ec;
        std::filesystem::path     dir      = std::filesystem::temp_directory_path (ec)
                                             / std::format (L"casso-locked-prefs-{}-{}", GetCurrentProcessId(), GetTickCount64());
        std::wstring              path     = (dir / L"UserPrefs.json").wstring();
        std::atomic<int>          failures { 0 };
        std::vector<std::thread>  threads;
        std::string               content;



        std::filesystem::create_directories (dir, ec);
        AssertSucceeded (fs.WriteAllText (path, "0"));

        for (int i = 0; i < kThreads; i++)
        {
            threads.emplace_back ([&] ()
            {
                for (int n = 0; n < kIncrements; n++)
                {
                    HRESULT  hr = fs.RunLocked (path, [&] ()
                    {
                        std::string  text;
                        HRESULT      hrWork = fs.ReadAllText (path, text);

                        if (SUCCEEDED (hrWork))
                        {
                            hrWork = fs.WriteAllText (path, std::to_string (std::atoi (text.c_str()) + 1));
                        }

                        return hrWork;
                    });

                    failures += FAILED (hr) ? 1 : 0;
                }
            });
        }

        for (std::thread & thread : threads)
        {
            thread.join();
        }

        AssertSucceeded (fs.ReadAllText (path, content));
        std::filesystem::remove_all (dir, ec);

        Assert::AreEqual (0, failures.load());
        Assert::AreEqual (std::to_string (kThreads * kIncrements), content);
    }
};
