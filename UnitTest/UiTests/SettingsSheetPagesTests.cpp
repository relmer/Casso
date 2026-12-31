#include "Pch.h"

#include "Ui/Settings/ControllersPage.h"
#include "Ui/Settings/GeneralPage.h"
#include "Ui/Settings/MachineConfigSheet.h"
#include "Ui/Settings/PortsPage.h"
#include "Ui/Settings/PrintingPage.h"
#include "Ui/Settings/ScreenshotsPage.h"
#include "Ui/Settings/SerialCardPage.h"
#include "Ui/Settings/SettingsSheet.h"
#include "Ui/Settings/ThemePage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsSheetPagesTests
//
//  The tabs of the Settings and Machine configuration windows, in order,
//  built without a window. Which of Slots, Ports, and Storage a machine has
//  is tested in SettingsPanelStateTests and SettingsPanelSerialTests.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SettingsSheetPagesTests)
{
public:

    template <class TSheet>
    class PagesOf : public TSheet
    {
    public:
        std::vector<std::wstring> GetTitles()
        {
            std::vector<std::wstring>  titles;



            this->OnBuildPages();

            for (int i = 0; i < this->GetPageCount(); ++i)
            {
                titles.push_back (this->GetPage (i)->GetTitle());
            }

            return titles;
        }
    };


    TEST_METHOD (SettingsHasTheTabsThatDontDependOnTheMachine)
    {
        std::unique_ptr<PagesOf<SettingsSheet>>  sheet    = std::make_unique<PagesOf<SettingsSheet>>();
        std::vector<std::wstring>                expected = { L"General", L"Theme", L"Screenshots", L"Keyboard" };



        Assert::IsTrue (sheet->GetTitles() == expected);
    }


    TEST_METHOD (MachineConfigurationHasTheMachinesTabs)
    {
        std::unique_ptr<PagesOf<MachineConfigSheet>>  sheet    = std::make_unique<PagesOf<MachineConfigSheet>>();
        std::vector<std::wstring>                     expected = { L"Machine", L"Slots", L"Ports", L"Storage", L"CRT effects", L"Controllers", L"Printing" };



        Assert::IsTrue (sheet->GetTitles() == expected);
    }
};
