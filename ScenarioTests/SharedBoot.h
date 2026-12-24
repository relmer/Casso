#pragma once

#include "Pch.h"

#include "GuestSession.h"
#include "KeystrokeInjector.h"
#include "TestMachine.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Shell/FloppyTurboGovernor.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SharedBoot
//
//  One booted guest for the tests of a class, so the class boots its operating
//  system once. A test takes the guest with Take, inserts the disk it is
//  about, types its commands, and calls Return at its end. When a test fails
//  it doesn't get to Return, and the next Take boots a new machine.
//
//  RunToPrompt and Type end sooner than MachineIdle, which runs until the
//  drive's motor stops, about two seconds after a command's last access. Here
//  a command ends when BASIC's prompt is on the last row and the drives have
//  had no access for a while. The prompt that the ROM prints before DOS runs its greeting
//  program is followed by a drive access within kBootQuietCycles.
//
////////////////////////////////////////////////////////////////////////////////

class SharedBoot
{
public:
    using BootFn = std::function<std::unique_ptr<TestMachine>()>;

    //  Runs the machine for about this many cycles. A test with a host on its
    //  thread serves it here.
    using RunFn = std::function<void (uint64_t cycles)>;

    static constexpr uint64_t  kSliceCycles     = 50'000ULL;
    static constexpr uint64_t  kLineQuietCycles = 150'000ULL;
    static constexpr uint64_t  kBootQuietCycles = 1'500'000ULL;

    //  A guest that is quiet this long with no prompt is at a pause that ends
    //  with a key, such as the one in DOS 3.3's CATALOG after a screenful.
    static constexpr uint64_t  kPageQuietCycles = 1'500'000ULL;


    explicit SharedBoot (BootFn boot) : m_boot (std::move (boot)) {}


    //  The booted machine, as the last test returned it.
    TestMachine & Take()
    {
        if (m_machine == nullptr || !m_isReturned)
        {
            m_machine = m_boot();
        }

        m_isReturned = false;

        return *m_machine;
    }


    void  Return()
    {
        m_isReturned = true;
    }


    //  For the class's cleanup, while the modules a machine uses are loaded.
    void  Release()
    {
        m_machine.reset();
    }


    //  No test here reads the instruction trace, and recording it costs time
    //  on every instruction.
    static void  DisableTrace (MachineHost & host)
    {
        host.GetCpu()->EnableTrace (0);
    }


    //  Presses a key and runs until the guest reads it. The machine's devices
    //  run too, so the guest can be loading from a disk when the key goes down.
    static void  Press (MachineHost & host, Byte key, uint64_t cycleCap = GuestSession::kBootCycles)
    {
        constexpr uint64_t  kLookCycles = 5'000ULL;

        AppleKeyboard  * keyboard = host.GetRefs().keyboard;
        uint64_t         spent    = 0;



        keyboard->PressKey (key);

        while (!keyboard->IsStrobeClear() && spent < cycleCap)
        {
            spent += host.GetRunner().RunCycles (kLookCycles);
        }

        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (keyboard->IsStrobeClear(), std::format (L"the guest reads the key ${:02X} within {} cycles", key, cycleCap).c_str());
    }


    //  Runs until BASIC's prompt is the last row and the drives are quiet for
    //  `quietCycles`. With `pages`, presses Return at each screenful, which is
    //  for a command: a boot has pauses that aren't at a key. Returns every row
    //  that was on the screen when it stopped.
    static std::vector<std::string>  RunToPrompt (MachineHost & host, uint64_t cycleCap, uint64_t quietCycles, const std::wstring & what, const RunFn & run = {}, bool pages = false)
    {
        std::vector<std::string>  rows;
        uint64_t                  spent    = 0;
        uint64_t                  quiet    = 0;
        bool                      isPrompt = false;



        while (!isPrompt && spent < cycleCap)
        {
            uint64_t  before = host.GetCpu()->GetTotalCycles();



            if (run)
            {
                run (kSliceCycles);
            }
            else
            {
                host.GetRunner().RunCycles (kSliceCycles);
            }

            spent += host.GetCpu()->GetTotalCycles() - before;
            quiet  = HasDriveActivity (host) ? 0 : quiet + host.GetCpu()->GetTotalCycles() - before;

            if (quiet >= quietCycles && GuestSession::IsAtBarePrompt (host))
            {
                isPrompt = true;
            }
            else if (pages && quiet >= kPageQuietCycles && !GuestSession::IsAtBarePrompt (host) && HasText (host))
            {
                GuestSession::CollectRows (host, rows);
                AssertSucceeded (KeystrokeInjector::InjectKey (host, kReturn), what.c_str());
                quiet = 0;
            }
        }

        GuestSession::CollectRows (host, rows);

        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (isPrompt, std::format (L"{}: BASIC's prompt (ran {} cycles). The screen: {}", what, spent, Join (rows)).c_str());

        return rows;
    }


    //  Types a line and returns every row the guest displayed by the time its
    //  prompt was back.
    static std::vector<std::string>  Type (MachineHost & host, const std::string & line, const RunFn & run = {}, uint64_t cycleCap = GuestSession::kLineCycles)
    {
        std::wstring  what = L"\"" + TextEncoding::NarrowToWide (line) + L"\"";



        Microsoft::VisualStudio::CppUnitTestFramework::Assert::AreEqual (line.size(), KeystrokeInjector::InjectString (host, line), (what + L" is typed").c_str());
        AssertSucceeded (KeystrokeInjector::InjectKey (host, kReturn), (what + L" is entered").c_str());

        return RunToPrompt (host, cycleCap, kLineQuietCycles, what, run, true);
    }


    //  Starts the mounted disk at power-on and runs to its prompt. Returns
    //  every row the boot displayed.
    static std::vector<std::string>  Boot (TestMachine & machine, const std::wstring & what)
    {
        DisableTrace (machine);
        GuestSession::StartFromPowerOn (machine);

        return RunToPrompt (machine, GuestSession::kBootCycles, kBootQuietCycles, what);
    }


private:
    static constexpr Byte  kReturn = 0x0D;

    static bool  HasDriveActivity (MachineHost & host)
    {
        MachineRefs  & refs = host.GetRefs();



        return FloppyTurboGovernor::ConsumeActivity (refs.diskControllers, refs.floppy35Drives);
    }


    static bool  HasText (MachineHost & host)
    {
        std::vector<std::string>  rows;



        GuestSession::CollectRows (host, rows);

        return !rows.empty();
    }


    static std::wstring  Join (const std::vector<std::string> & rows)
    {
        std::string  text;



        for (const std::string & row : rows)
        {
            text += row + " | ";
        }

        return TextEncoding::NarrowToWide (text);
    }


    BootFn                         m_boot;
    std::unique_ptr<TestMachine>   m_machine;
    bool                           m_isReturned = false;
};
