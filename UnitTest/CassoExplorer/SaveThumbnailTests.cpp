#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/TestMachine.h"
#include "CassoExplorer/ExplorerBootWorker.h"
#include "Devices/Disk/FilePath.h"
#include "FileTypes/SaveSummary.h"
#include "../FileTypes/WizardryScenarioBuilder.h"
#include "Machines/Apple2/Common/PascalVolume.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SaveThumbnailTests
//
//  ExplorerBootWorker::DrawSave: a saved game's rows drawn as an enhanced
//  //e's text screen for the disk's thumbnail.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SaveThumbnailTests)
{
public:

    static constexpr size_t  kDiskBytes = 143360;


    static HRESULT  Build (const std::string & machineId, BootCheck::Built & outBuilt, std::string & outError)
    {
        std::shared_ptr<TestMachine>  machine = std::make_shared<TestMachine> (machineId);



        outError.clear();

        outBuilt.builder = &machine->GetBuilder();
        outBuilt.host    = machine;

        return S_OK;
    }


    //  An Apple Pascal disk with a Wizardry scenario as its SCENARIO.DATA.
    static std::vector<Byte>  MakeSaveDisk()
    {
        std::vector<Byte>  disk (kDiskBytes, 0);
        std::vector<Byte>  save;
        FilePayload        payload;



        PascalVolume::WriteBlank ("WIZ", PascalVolume::MakeDate (1981, 9, 1), disk);

        payload.bytes = WizardryScenarioBuilder::MakeScenario();
        payload.type  = PascalVolume::kKindData;
        AssertSucceeded (PascalVolume (disk).Write (FilePath::Parse ("SCENARIO.DATA"), payload, save));

        return save;
    }


    //  The bounds, as shares of the frame's height, of the pixels that differ
    //  from the frame's first, its background.
    static void  FindDrawnRows (const BootReport & report, double & outTop, double & outBottom)
    {
        size_t  first = SIZE_MAX;
        size_t  last  = 0;



        for (size_t at = 0; at < report.frame.size(); at++)
        {
            if (report.frame[at] != report.frame[0])
            {
                first = std::min (first, at / report.width);
                last  = at / report.width;
            }
        }

        Assert::IsTrue (first != SIZE_MAX, L"the frame isn't blank");

        outTop    = (double) first / report.height;
        outBottom = (double) last  / report.height;
    }


    //  The heading is on the screen's first row and the roster's one character
    //  on its third, and nothing is drawn below them.
    TEST_METHOD (ASaveDisk_IsDrawnForItsThumbnail)
    {
        static constexpr double  kRow = 1.0 / SaveSummary::kRows;

        BootReport  report;
        double      top    = 0.0;
        double      bottom = 0.0;



        Assert::IsTrue (ExplorerBootWorker::DrawSave (MakeSaveDisk(), "save.dsk", Build, report), L"the disk has a save");
        Assert::AreEqual ((size_t) report.width * (size_t) report.height, report.frame.size());

        FindDrawnRows (report, top, bottom);
        Assert::IsTrue (top < kRow, std::format (L"the heading at {:.3f} of the height", top).c_str());
        Assert::IsTrue (bottom > 2 * kRow && bottom < 3 * kRow, std::format (L"the last character at {:.3f} of the height", bottom).c_str());
    }


    //  A disk with no save has no picture.
    TEST_METHOD (ADiskWithNoSave_IsNotDrawn)
    {
        BootReport  report;



        Assert::IsFalse (ExplorerBootWorker::DrawSave (std::vector<Byte> (kDiskBytes, 0), "blank.dsk", Build, report));
        Assert::IsTrue  (report.frame.empty());
    }
};
