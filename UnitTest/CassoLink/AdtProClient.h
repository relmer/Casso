#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FixtureProvider.h"
#include "../EmuTests/KeystrokeInjector.h"
#include "../EmuTests/TestMachine.h"
#include "../EmuTests/TextScreenScraper.h"
#include "CassoExplorer/Actions/ActionsLinkDisk.h"
#include "CassoExplorer/LinkWizard/LinkWizardAdtProPage.h"
#include "CassoExplorer/Model/LinkWizardRoutes.h"
#include "CassoLink/LinkProgram.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AdtProClient
//
//  ADTPro 2.1.0's client in an emulated Apple, as the CassoLink wizard's
//  ADTPro tests use it: the steps the wizard's ADTPro page lists, ADTPro's
//  screens, and the keys typed on them.
//
////////////////////////////////////////////////////////////////////////////////

struct AdtProClient
{
    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;
    using Logger = Microsoft::VisualStudio::CppUnitTestFramework::Logger;

    static constexpr uint64_t      kClockHz        = 1'020'484;
    static constexpr uint64_t      kBootCycles     = 25 * kClockHz;
    static constexpr uint64_t      kMenuCycles     = 6 * kClockHz;
    static constexpr uint64_t      kSliceCycles    = 50'000;
    static constexpr uint64_t      kKeyCycles      = 300'000;
    static constexpr uint64_t      kStrobeCycles   = 2'000'000;
    static constexpr int           kMaxKeyPresses  = 24;
    static constexpr Byte          kKeyDown        = 0x0A;
    static constexpr Byte          kKeyReturn      = 0x0D;
    static constexpr const char *  kStartupMenu    = "PLEASE SELECT YOUR CONNECTION TYPE";
    static constexpr const char *  kMainMenu       = "(R)ECEIVE";
    static constexpr const char *  kFileName       = "FILENAME:";
    static constexpr const char *  kVolumes        = "VOLUMES CURRENTLY ON-LINE";



    static std::wstring  Widen (const std::string & text)
    {
        return TextEncoding::NarrowToWide (text);
    }

    //  The text screen's rows, with each inverse character as the character
    //  it displays. The scraper returns an inverse character as its screen
    //  code plus $40, and ADTPro's screens have no lowercase.
    static std::vector<std::string>  GetRows (TestMachine & machine)
    {
        std::vector<std::string>  rows = TextScreenScraper::Scrape40 (machine.GetMemoryBus(), 0x0400);



        for (std::string & row : rows)
        {
            for (char & ch : row)
            {
                if (ch >= 0x60 && ch <= 0x7F)
                {
                    ch = (char) (ch - 0x40);
                }
            }
        }

        return rows;
    }

    //  Whether a row has an inverse character: the selected entry on
    //  ADTPro's configuration screen.
    static bool  IsRowSelected (TestMachine & machine, int row)
    {
        std::vector<std::string>  rows = TextScreenScraper::Scrape40 (machine.GetMemoryBus(), 0x0400);
        const std::string       & text = rows[(size_t) row];



        return std::any_of (text.begin(), text.end(), [] (char ch) { return ch >= 0x60 && ch <= 0x7F; });
    }

    static std::string  GetScreen (TestMachine & machine)
    {
        std::string  text;



        for (const std::string & row : GetRows (machine))
        {
            text += row + "\n";
        }

        return text;
    }

    static bool  IsShown (TestMachine & machine, const std::string & needle)
    {
        return GetScreen (machine).find (needle) != std::string::npos;
    }

    //  The row with `label`, or -1.
    static int  FindRow (TestMachine & machine, const std::string & label)
    {
        std::vector<std::string>  rows = GetRows (machine);



        for (size_t row = 0; row < rows.size(); row++)
        {
            if (rows[row].find (label) != std::string::npos)
            {
                return (int) row;
            }
        }

        return -1;
    }

    //  The value after `label` on its row, trimmed.
    static std::string  GetValue (TestMachine & machine, const std::string & label)
    {
        int          row   = FindRow (machine, label);
        std::string  value;
        size_t       first = 0;
        size_t       last  = 0;



        if (row < 0)
        {
            return value;
        }

        value = GetRows (machine)[(size_t) row];
        value = value.substr (value.find (label) + label.size());
        first = value.find_first_not_of (' ');
        last  = value.find_last_not_of (' ');

        return (first == std::string::npos) ? std::string() : value.substr (first, last - first + 1);
    }

    static void  PressKey (TestMachine & machine, Byte key)
    {
        AssertSucceeded (KeystrokeInjector::InjectKey (machine, key, kStrobeCycles));
        machine.GetRunner().RunCycles (kKeyCycles);
    }

    static void  Type (TestMachine & machine, const std::string & text)
    {
        for (char ch : text)
        {
            PressKey (machine, (Byte) ch);
        }
    }

    //  ADTPro's disk in drive 1.
    static std::vector<Byte>  ReadAdtProDisk()
    {
        FixtureProvider       fixtures;
        std::vector<uint8_t>  bytes;



        AssertSucceeded (fixtures.OpenFixture ("CassoLink/ADTPRO-2.1.0.DSK", bytes));
        return std::vector<Byte> (bytes.begin(), bytes.end());
    }

    //  Runs the machine until its screen has `needle`, for at most `cycles`.
    static void  RunUntilShown (TestMachine & machine, const std::string & needle, uint64_t cycles, const char * what)
    {
        for (uint64_t spent = 0; !IsShown (machine, needle) && spent < cycles; spent += kSliceCycles)
        {
            machine.GetRunner().RunCycles (kSliceCycles);
        }

        Assert::IsTrue (IsShown (machine, needle), Widen (std::format ("{}:\n{}", what, GetScreen (machine))).c_str());
    }

    //  The ADTPro page's steps for the checklist, as the page lists them.
    static std::vector<std::string>  GetPageSteps (const LinkWizardChecklist & checklist, DWORD baud, const std::vector<std::wstring> & addresses)
    {
        std::vector<std::string>  steps;



        for (const std::wstring & step : LinkWizardAdtProPage::GetSteps (checklist, LinkWizardRoutes::GetAdtProMedium (checklist), baud, addresses, LinkWizardAdtProPage::kpszFile140))
        {
            steps.push_back (TextEncoding::WideToNarrow (step));
            Logger::WriteMessage (("the page's step: " + steps.back() + "\n").c_str());
        }

        return steps;
    }

    //  The next step with `text`, at or after `ioNext`, which moves past it:
    //  the steps are followed in the page's order.
    static std::string  TakeStep (const std::vector<std::string> & steps, size_t & ioNext, const std::string & text)
    {
        size_t  at = ioNext;



        while (at < steps.size() && steps[at].find (text) == std::string::npos)
        {
            at++;
        }

        Assert::IsTrue (at < steps.size(), Widen (std::format ("a step after step {} has \"{}\"", ioNext, text)).c_str());

        ioNext = at + 1;
        return steps[at];
    }

    //  The key a step presses: the letter after "press ".
    static std::string  GetStepKey (const std::string & step)
    {
        size_t  at = step.find ("ress ");



        Assert::IsTrue (at != std::string::npos && at + 5 < step.size(), Widen ("a key in the step: " + step).c_str());

        return step.substr (at + 5, 1);
    }

    //  The startup key the page's step lists, from the boot of ADTPro's disk
    //  to its main menu.
    static void  PressStartupKey (TestMachine & machine, const std::vector<std::string> & steps, size_t & ioNext)
    {
        std::string  key = GetStepKey (TakeStep (steps, ioNext, "At ADTPro's startup menu, press "));



        RunUntilShown (machine, kStartupMenu, kBootCycles, "ADTPro's startup menu");
        Type (machine, key);
        RunUntilShown (machine, kMainMenu, kMenuCycles, "ADTPro's main menu");
    }

    //  Whether ADTPro's volume list is whole. The list is drawn as the drives
    //  are scanned, and then one of its rows is selected.
    static bool  IsVolumeListed (TestMachine & machine)
    {
        int   row      = FindRow (machine, kVolumes);
        bool  isListed = false;



        for (int at = row + 1; row >= 0 && at < TextScreenScraper::kRows; at++)
        {
            isListed = isListed || IsRowSelected (machine, at);
        }

        return isListed;
    }

    //  Keys typed with no assert, for a session's thread. Returns the
    //  failure's text, or empty.
    static std::string  TypeFromRead (TestMachine & machine, const std::string & text)
    {
        HRESULT  hr = S_OK;



        for (char ch : text)
        {
            hr = KeystrokeInjector::InjectKey (machine, (Byte) ch, kStrobeCycles);

            if (FAILED (hr))
            {
                return std::format ("the key {:02X} was not read:\n{}", (Byte) ch, GetScreen (machine));
            }

            machine.GetRunner().RunCycles (kKeyCycles);
        }

        return std::string();
    }

    //  Slot 6, drive 2 in ADTPro's volume list, selected with the down arrow,
    //  and Return. Returns the failure's text, or empty.
    static std::string  PickDrive2 (TestMachine & machine)
    {
        int          row     = FindRow (machine, "  6     2  ");
        int          presses = 0;
        std::string  failure;



        if (row < 0)
        {
            return "slot 6, drive 2 is not in the volume list:\n" + GetScreen (machine);
        }

        for (presses = 0; failure.empty() && !IsRowSelected (machine, row) && presses < kMaxKeyPresses; presses++)
        {
            failure = TypeFromRead (machine, std::string (1, (char) kKeyDown));
        }

        if (failure.empty() && !IsRowSelected (machine, row))
        {
            failure = "slot 6, drive 2 could not be selected:\n" + GetScreen (machine);
        }

        if (failure.empty())
        {
            failure = TypeFromRead (machine, std::string (1, (char) kKeyReturn));
        }

        return failure;
    }

    //  The disk the wizard offers for a 5.25-inch drive, as
    //  ActionsLinkDisk::MakeLinkDiskImage makes it: the universal boot disk
    //  for the link's settings, wrapped for the file's extension.
    static std::vector<Byte>  MakeOfferedDisk (const LinkWizardChecklist & checklist, const LinkShimOptions & options)
    {
        std::vector<Byte>  disk;
        std::vector<Byte>  file;



        Assert::IsTrue (LinkWizardRoutes::GetDiskSize (checklist, LinkWizardRoute::AdtPro) == LinkDiskChoices::Size::Disk525, L"a 140K disk");
        AssertSucceeded (LinkProgram::BuildUniversalBootDisk (options, disk));
        AssertSucceeded (ActionsLinkDisk::WrapLinkDisk (disk, LinkWizardAdtProPage::kpszFile140, file));
        return file;
    }
};
