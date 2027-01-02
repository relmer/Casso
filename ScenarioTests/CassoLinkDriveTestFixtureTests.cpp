#include "Pch.h"

#include "CassoLink/Diagnostics/DriveTestFixtureImages.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveTestFixtureScenarioTests
//
//  Writes the drive test WOZ fixtures to the folder in CASSO_FIXTURE_OUT, and
//  fails when it isn't set. It writes files, so it is a scenario test.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkDriveTestFixtureScenarioTests), public DriveTestFixtureImages
{
public:

    static std::string  GetSetting (const char * name)
    {
        char         * value  = nullptr;
        size_t         length = 0;
        std::string    text;



        if (_dupenv_s (&value, &length, name) == 0 && value != nullptr)
        {
            text = value;
            free (value);
        }

        return text;
    }


    static void  WriteFixture (const std::filesystem::path & path, const std::vector<Byte> & woz)
    {
        std::ofstream  file (path, std::ios::binary);



        file.write ((const char *) woz.data(), (std::streamsize) woz.size());
        Assert::IsTrue (file.good(), L"the fixture was written");
    }


    TEST_METHOD (OnDemand_WriteTheDriveTestFixtures)
    {
        std::string        folder = GetSetting ("CASSO_FIXTURE_OUT");
        std::vector<Byte>  longWoz;
        std::vector<Byte>  shortWoz;
        std::vector<Byte>  faultWoz;
        std::vector<Byte>  wholeWoz;
        std::vector<Byte>  offCenterWoz;



        if (folder.empty())
        {
            Assert::Fail (L"CASSO_FIXTURE_OUT isn't set; nowhere to write the fixtures.");
        }

        BuildFixture (kNibblesLong,  kBitsLong,  longWoz);
        BuildFixture (kNibblesShort, kBitsShort, shortWoz);
        BuildFaultFixture (faultWoz);
        BuildWholeTrackFixture (wholeWoz);
        BuildOffCenterFixture  (offCenterWoz);

        WriteFixture (std::filesystem::path (folder) / "dos33-52243.woz",  longWoz);
        WriteFixture (std::filesystem::path (folder) / "dos33-51024.woz",  shortWoz);
        WriteFixture (std::filesystem::path (folder) / "dos33-faults.woz", faultWoz);
        WriteFixture (std::filesystem::path (folder) / "dos33-wholetracks.woz", wholeWoz);
        WriteFixture (std::filesystem::path (folder) / "dos33-offcenter.woz",   offCenterWoz);
    }
};
