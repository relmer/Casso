#pragma once

#include "Pch.h"

#include "GuestSession.h"
#include "TextScreenScraper.h"
#include "Core/TextEncoding.h"
#include "Shell/FloppyTurboGovernor.h"
#include "Shell/MachineHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWait
//
//  Runs the machine a slice at a time until a condition is true. Each wait has
//  a cycle cap, and the test fails at the cap with the condition and the text
//  screen in the message. MachineIdle::RunUntilIdle ends early only at a BASIC
//  prompt; these are for a menu, a game, or a program that draws on the hi-res
//  page.
//
//  A flashing cursor changes one cell of the text screen, so two screens that
//  differ in one cell are the same screen here.
//
////////////////////////////////////////////////////////////////////////////////

class GuestWait
{
public:
    static constexpr uint64_t  kSliceCycles = 250'000ULL;

    //  About three seconds of an Apple II's time, longer than any of the
    //  pauses between a program's disk accesses.
    static constexpr uint64_t  kQuietCycles = 3'000'000ULL;


    //  `isDone` is called once after each slice. `what` is the condition, for
    //  the failure message.
    static void  RunUntil (MachineHost & host, const std::function<bool()> & isDone, uint64_t cycleCap, const std::wstring & what)
    {
        uint64_t  spent = 0;
        bool      isMet = false;



        while (!isMet && spent < cycleCap)
        {
            spent += host.GetRunner().RunCycles (kSliceCycles);
            isMet  = isDone();
        }

        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (isMet, std::format (L"{} (waited {} cycles). The screen: {}", what, spent, JoinScreen (host)).c_str());
    }


    //  Until a row of the text screen contains `text` and the screen is the
    //  same for two slices, so the rest of what the guest prints with it is
    //  on the screen too.
    static void  RunUntilText (MachineHost & host, const std::string & text, uint64_t cycleCap, const std::wstring & what)
    {
        std::vector<std::string>  previous;



        RunUntil (host, [&] ()
        {
            std::vector<std::string>  current = TextScreenScraper::Scrape (host);
            bool                      isShown = GuestSession::AnyRowContains (current, text) && IsSameScreen (previous, current);



            previous = std::move (current);

            return isShown;
        }, cycleCap, std::format (L"{}: a row contains \"{}\"", what, TextEncoding::NarrowToWide (text)));
    }


    //  Until the guest hasn't accessed a floppy drive for `kQuietCycles`. For
    //  a program whose text isn't on the text page.
    static void  RunUntilDriveQuiet (MachineHost & host, uint64_t cycleCap, const std::wstring & what)
    {
        uint64_t  quiet = 0;



        RunUntil (host, [&] ()
        {
            quiet = HasDriveActivity (host) ? 0 : quiet + kSliceCycles;

            return quiet >= kQuietCycles;
        }, cycleCap, what + L": the drives are quiet");
    }


    //  Until the text screen hasn't changed and the guest hasn't accessed a
    //  floppy drive for `quietCycles`, as when it waits for a key.
    static void  RunUntilScreenStill (MachineHost & host, uint64_t cycleCap, const std::wstring & what, uint64_t quietCycles = kQuietCycles)
    {
        std::vector<std::string>  previous;
        uint64_t                  quiet = 0;



        RunUntil (host, [&] ()
        {
            std::vector<std::string>  current  = TextScreenScraper::Scrape (host);
            bool                      isActive = HasDriveActivity (host);



            quiet    = (!isActive && IsSameScreen (previous, current)) ? quiet + kSliceCycles : 0;
            previous = std::move (current);

            return quiet >= quietCycles;
        }, cycleCap, what + L": the screen stops changing and the drives are quiet");
    }


private:
    //  Whether the guest accessed a floppy drive since the last call.
    static bool  HasDriveActivity (MachineHost & host)
    {
        MachineRefs  & refs = host.GetRefs();



        return FloppyTurboGovernor::ConsumeActivity (refs.diskControllers, refs.floppy35Drives);
    }


    //  False with no previous screen, or after a change between 40 and 80
    //  columns.
    static bool  IsSameScreen (const std::vector<std::string> & previous, const std::vector<std::string> & current)
    {
        constexpr int  kCursorCells = 1;

        int  changed = 0;



        if (previous.empty() || previous.size() != current.size())
        {
            return false;
        }

        for (size_t row = 0; row < current.size(); row++)
        {
            if (previous[row].size() != current[row].size())
            {
                return false;
            }

            for (size_t col = 0; col < current[row].size(); col++)
            {
                changed += (previous[row][col] != current[row][col]) ? 1 : 0;
            }
        }

        return changed <= kCursorCells;
    }


    static std::wstring  JoinScreen (MachineHost & host)
    {
        std::vector<std::string>  rows;
        std::string               text;



        GuestSession::CollectRows (host, rows);

        for (const std::string & row : rows)
        {
            text += row + " | ";
        }

        return TextEncoding::NarrowToWide (text);
    }
};
