#include "Pch.h"

#include "Ui/DiskInspector/InspectorWalkthrough.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorWalkthroughTests
//
//  The walkthrough (FR-153): a step for each area of the window, then the
//  disk facts, and the steps built for a window with drives or on a file.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (InspectorWalkthroughTests)
{
public:

    TEST_METHOD (TheAreasComeFirstThenTheDiskFacts)
    {
        std::span<const InspectorWalkthrough::Step>  steps = InspectorWalkthrough::GetSteps();
        const WalkthroughArea                        areas[] = { WalkthroughArea::Platter, WalkthroughArea::Toolbar, WalkthroughArea::Track,
                                                                 WalkthroughArea::Tabs, WalkthroughArea::Strip };
        size_t                                       i       = 0;



        Assert::IsTrue (steps.size() > std::size (areas), L"disk facts follow the areas");

        for (i = 0; i < steps.size(); i++)
        {
            Assert::IsTrue (steps[i].area == (i < std::size (areas) ? areas[i] : WalkthroughArea::None));
            Assert::IsTrue (wcslen (steps[i].title) > 0 && wcslen (steps[i].body) > 0);
        }
    }



    TEST_METHOD (AWindowWithNoDrivesHasTextWithoutTheDriveParts)
    {
        bool  hasFileBody = false;



        for (const InspectorWalkthrough::Step & step : InspectorWalkthrough::GetSteps())
        {
            const wchar_t *  body = (step.fileBody != nullptr) ? step.fileBody : step.body;

            hasFileBody = hasFileBody || step.fileBody != nullptr;

            Assert::IsNull (wcsstr (body, L"Drive 1"),     step.title);
            Assert::IsNull (wcsstr (body, L"Follow head"), step.title);
        }

        Assert::IsTrue (hasFileBody, L"the toolbar step has a text for Casso Explorer (FR-001)");
    }



    TEST_METHOD (BuildStepsMapsTheAreasAndChoosesTheText)
    {
        std::span<const InspectorWalkthrough::Step>  table    = InspectorWalkthrough::GetSteps();
        std::vector<DxuiWalkthroughStep>             drives   = InspectorWalkthrough::BuildSteps (true);
        std::vector<DxuiWalkthroughStep>             file     = InspectorWalkthrough::BuildSteps (false);
        size_t                                       i        = 0;



        Assert::AreEqual (table.size(), drives.size());
        Assert::AreEqual (table.size(), file.size());

        for (i = 0; i < table.size(); i++)
        {
            int  area = (table[i].area == WalkthroughArea::None) ? DxuiWalkthroughStep::kNoArea : static_cast<int> (table[i].area);

            Assert::AreEqual (area, drives[i].area);
            Assert::AreEqual (std::wstring (table[i].title), drives[i].title);
            Assert::AreEqual (std::wstring (table[i].body),  drives[i].body);
            Assert::AreEqual (std::wstring ((table[i].fileBody != nullptr) ? table[i].fileBody : table[i].body), file[i].body);
        }
    }
};
