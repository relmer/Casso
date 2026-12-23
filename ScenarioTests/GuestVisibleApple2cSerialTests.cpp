#include "Pch.h"

#include "HResultAssert.h"

#include "GuestSession.h"
#include "KeystrokeInjector.h"
#include "MachineIdle.h"
#include "TestMachine.h"
#include "TextScreenScraper.h"
#include "Core/TextEncoding.h"
#include "Devices/Acia6551.h"
#include "Devices/IAciaEndpoint.h"
#include "CassoLink/LinkBootstrap.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  GuestVisibleApple2cSerialTests
//
//  The CassoLink loader typed into a //c's port 1, run by Apple's //c
//  firmware under DOS 3.3 and ProDOS, runs and replies on port 1.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (GuestVisibleApple2cSerialTests)
{
public:

    //  The loader typed into port 1 after Ctrl+Reset, with DOS 3.3 loaded:
    //  IN#1 and the bootstrap dialog's POKEs for port 1, then the loader
    //  lines at the session's pace. The loader sends its $A5 on port 1.
    TEST_METHOD (LoaderTypedIntoPort1UnderDos_SendsItsReadyByteOnPort1)
    {
        std::vector<std::string>  rows;
        bool                      ready = RunPort1Bootstrap (GuestSession::RequireDos33Master(), kDosPort1Line, rows);



        Assert::IsTrue (ready, Widen ("the loader's $A5 on port 1: " + JoinRows (rows)).c_str());
    }


    //  The same under ProDOS's BASIC.SYSTEM, with the dialog's POKEs for it.
    TEST_METHOD (LoaderTypedIntoPort1UnderProDos_SendsItsReadyByteOnPort1)
    {
        std::vector<std::string>  rows;
        bool                      ready = RunPort1Bootstrap (GuestSession::RequireProDosUsersDisk(), kProDosPort1Line, rows);



        Assert::IsTrue (ready, Widen ("the loader's $A5 on port 1: " + JoinRows (rows)).c_str());
    }


private:

    //  Boots the image, presses Ctrl+Reset, types IN#1 and pokeLine, and types
    //  the loader into port 1. Returns whether the loader sent its $A5 there.
    static bool RunPort1Bootstrap (const std::vector<Byte> & image, const char * pokeLine, std::vector<std::string> & rows)
    {
        TestMachine                machine ("Apple2c");
        std::vector<std::string>   lines;
        Acia6551                 * port1   = nullptr;
        Recorder                   recorder;
        bool                       ready   = false;



        BootFromReset (machine, image);
        machine.SoftReset();
        machine.GetRunner().RunCycles (kLineCycles);

        port1 = machine.GetRefs().serialChips[0];
        port1->SetEndpoint (&recorder);
        port1->SetModemInputs (true, true, true);

        //  The //c drops the first key after Ctrl+Reset.
        TypeLine (machine, "");
        TypeLine (machine, "IN#1");
        TypeLine (machine, pokeLine);

        AssertSucceeded (LinkBootstrap::BuildLines (lines));

        for (const std::string & line : lines)
        {
            for (char c : line)
            {
                port1->EnqueueReceivedBytes (reinterpret_cast<const Byte *> (&c), 1);
                machine.GetRunner().RunCycles (kSerialCharCycles);
            }

            machine.GetRunner().RunCycles (kSerialLineCycles);
        }

        machine.GetRunner().RunCycles (kLoaderCycles);
        port1->SetEndpoint (nullptr);

        ready = std::find (recorder.sent.begin(), recorder.sent.end(), LinkBootstrap::kLoaderReady) != recorder.sent.end();
        rows = ReadScreen (machine);
        return ready;
    }


    //  Each byte as it finishes sending.
    struct Recorder : public IAciaEndpoint
    {
        std::vector<Byte>  sent;

        void  OnByteTransmitted (Byte value) override
        {
            sent.push_back (value);
        }
    };


    static constexpr uint64_t  kKeyGapCycles  = 30'000;
    static constexpr uint64_t  kLineCycles    = 1'000'000;
    static constexpr uint64_t  kBootCycles    = 40'000'000;

    //  The bootstrap's pace: LinkBootstrap::kCharPauseUs after each character
    //  and LinkBootstrap::kLinePauseMs after each line, in cycles.
    static constexpr uint64_t  kSerialCharCycles = 3'100;
    static constexpr uint64_t  kSerialLineCycles = 256'000;
    static constexpr uint64_t  kLoaderCycles     = 3'000'000;

    //  The bootstrap dialog's POKEs for port 1 with DOS 3.3 loaded, and with
    //  ProDOS's BASIC.SYSTEM.
    static constexpr const char *  kDosPort1Line    = "POKE 1913,65:POKE 49306,11:POKE 49307,30:POKE 43605,5:POKE 43606,193";
    static constexpr const char *  kProDosPort1Line = "POKE 1913,65:POKE 49306,11:POKE 49307,30:POKE 48690,5:POKE 48691,193";


    //  The //c starts from its own reset, which sets up the serial ports'
    //  defaults, and boots the mounted disk itself, rather than from the
    //  controller ROM as GuestSession's boot does.
    static void BootFromReset (MachineHost & machine, const std::vector<Byte> & image)
    {
        uint64_t  ran = 0;



        machine.PowerCycle();
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, "master.dsk", DiskFormat::Dsk, image), L"mount");

        ran = MachineIdle::RunUntilIdle (machine, kBootCycles);
        IGNORE_RETURN_VALUE (ran, 0);
    }


    static void TypeLine (MachineHost & machine, const char * line)
    {
        for (const char * c = line; *c != '\0'; c++)
        {
            KeystrokeInjector::InjectKey (machine, static_cast<Byte> (*c));
            machine.GetRunner().RunCycles (kKeyGapCycles);
        }

        KeystrokeInjector::InjectKey (machine, KeystrokeInjector::kAppleReturn);
        machine.GetRunner().RunCycles (kLineCycles);
    }


    static std::vector<std::string> ReadScreen (MachineHost & machine)
    {
        std::vector<std::string>  rows = TextScreenScraper::Scrape (machine);

        for (std::string & row : rows)
        {
            row = GuestSession::TrimTrailingBlanks (row);
        }

        return rows;
    }


    static std::string JoinRows (const std::vector<std::string> & rows)
    {
        std::string  text;

        for (const std::string & row : rows)
        {
            text += row + " | ";
        }

        return text;
    }


    static std::wstring Widen (const std::string & text)
    {
        return TextEncoding::NarrowToWide (text);
    }
};
