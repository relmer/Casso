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
        auto               until           = std::chrono::steady_clock::now() + std::chrono::seconds (3);



        std::filesystem::create_directories (dir, ec);
        AssertSucceeded (fs.WriteAllText (path, std::string (5000, 'x')));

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

        while (std::chrono::steady_clock::now() < until)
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
        }

        done = true;
        writer.join();
        std::filesystem::remove_all (dir, ec);

        Assert::IsTrue   (reads > 100 && writes > 100, std::format (L"{} reads and {} writes", reads, writes.load()).c_str());
        Assert::AreEqual (0, readFailures,         std::format (L"reads that failed; the first returned hr=0x{:08X} and {} bytes",
                                                                (unsigned) firstFailedHr, firstFailedSize).c_str());
        Assert::AreEqual (0, writeFailures.load(), L"replaces that failed");
    }
};
