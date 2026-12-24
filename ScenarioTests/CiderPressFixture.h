#pragma once

#include "Pch.h"

#include "EhmTestHelper.h"
#include "FixtureProvider.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/Archives/GzipFile.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CiderPressFixture
//
//  CiderPress II's test files, which scripts/FetchCiderPressTestFiles.ps1
//  fetches, and the folders its -Extract switch has cp2.exe extract them to.
//  A test that needs one that is missing fails.
//
////////////////////////////////////////////////////////////////////////////////

class CiderPressFixture
{
public:
    static std::vector<Byte>  RequireFile (const std::string & image)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  bytes;
        HRESULT            hr = fixtures.OpenFixture (std::string (s_kpszRoot) + "/" + image, bytes);



        Assert::IsTrue (SUCCEEDED (hr), TextEncoding::Utf8ToWide (std::format ("CiderPress II's {} is missing. Run scripts/FetchCiderPressTestFiles.ps1.", image)).c_str());

        return bytes;
    }


    //  The file's bytes, expanded when it is a gzip file.
    static std::vector<Byte>  RequireExpanded (const std::string & image)
    {
        std::vector<Byte>  bytes = RequireFile (image);
        std::vector<Byte>  expanded;
        std::string        name;
        std::string        error;



        if (!GzipFile::IsGzip (bytes))
        {
            return bytes;
        }

        AssertSucceeded (GzipFile::Expand (bytes, expanded, name, error), TextEncoding::Utf8ToWide (error).c_str());

        return expanded;
    }


    //  The folder with the files cp2.exe extracted from the image.
    static std::filesystem::path  RequireExtraction (const std::string & image)
    {
        FixtureProvider        fixtures;
        std::filesystem::path  folder = std::filesystem::path (fixtures.GetRoot()) / s_kpszRoot / "extracted" / std::filesystem::path (image).stem();



        Assert::IsTrue (std::filesystem::is_directory (folder),
                        (folder.wstring() + L" is missing. Run scripts/FetchCiderPressTestFiles.ps1 -Extract, which needs CiderPress II's cp2.exe.").c_str());

        return folder;
    }


private:
    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;

    static constexpr const char *  s_kpszRoot = "CiderPress";
};
