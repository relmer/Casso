#include "Pch.h"

#include "GuestProgramRig.h"
#include "CassoExplorer/Model/LinkBootstrapChoices.h"
#include "CassoLink/LinkBootstrap.h"
#include "Devices/Acia6551.h"
#include "Devices/IAciaEndpoint.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  GuestSerialLoaderTests
//
//  The CassoLink loader typed into a //c's port 1, run by Apple's //c
//  firmware with DOS 3.3 and with ProDOS loaded, runs and sends its ready byte
//  on port 1. Each operating system has the input vector behind its hooks, so
//  the commands Casso Explorer lists for each are different.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (GuestSerialLoaderTests)
{
public:

    TEST_METHOD (LoaderTypedIntoPort1UnderDos_SendsItsReadyByteOnPort1)
    {
        TestMachine        machine ("Apple2c");
        std::vector<Byte>  image   = GuestProgramRig::MakeDos33Disk();



        GuestProgramRig::StartDos33 (machine, image);
        RunPort1Bootstrap (machine, LinkBootstrapChoices::Os::Dos33);
    }


    TEST_METHOD (LoaderTypedIntoPort1UnderProDos_SendsItsReadyByteOnPort1)
    {
        TestMachine        machine ("Apple2c");
        std::vector<Byte>  image   = GuestProgramRig::MakeProDosDisk();



        GuestProgramRig::StartProDos (machine, image);
        RunPort1Bootstrap (machine, LinkBootstrapChoices::Os::ProDos);
    }


private:

    struct Recorder : public IAciaEndpoint
    {
        std::vector<Byte>  sent;

        void  OnByteTransmitted (Byte value) override
        {
            sent.push_back (value);
        }
    };


    //  Runs to Applesoft's prompt, presses Ctrl+Reset, types IN#1 and the POKEs
    //  for the operating system, and types the loader into port 1. Each
    //  character arrives once the monitor has read the one before. The disks
    //  have no startup program, since DOS and ProDOS both go to the prompt
    //  without one.
    static void  RunPort1Bootstrap (TestMachine & machine, LinkBootstrapChoices::Os os)
    {
        constexpr uint64_t  kTypeCap     = 5'000'000ULL;
        constexpr uint64_t  kResetCycles = 200'000ULL;

        constexpr uint64_t  kCharCycles  = 1'200ULL;     // one at 9,600 baud, and a little more
        constexpr uint64_t  kReadSlice   = 100ULL;

        //  The last POKE of each line is the input vector's high byte.
        const Word                kVector  = os == LinkBootstrapChoices::Os::Dos33 ? 0xAA55 : 0xBE32;
        constexpr Word            kInput   = 0xC105;
        std::string               pokes    = TextEncoding::WideToNarrow (LinkBootstrapSteps::BuildPort1Pokes (os));
        std::vector<std::string>  lines;
        Recorder                  recorder;
        Acia6551                * port1    = nullptr;
        const auto                isRead   = [&port1] () { return port1->GetQueuedReceiveCount() == 0 && (port1->GetStatus() & Acia6551::kStatusRxFull) == 0; };
        const auto                isReady  = [&recorder] () { return std::ranges::find (recorder.sent, LinkBootstrap::kLoaderReady) != recorder.sent.end(); };



        GuestRun::RunUntil (machine, [&machine] () { return GuestSession::IsAtBarePrompt (machine); }, GuestProgramRig::kBootCap, L"the //c starts the operating system");

        machine.SoftReset();
        machine.GetRunner().RunCycles (kResetCycles);

        port1 = machine.GetRefs().serialChips[0];
        port1->SetEndpoint (&recorder);
        port1->SetModemInputs (true, true, true);

        //  The //c drops the first key after Ctrl+Reset.
        GuestProgramRig::Type (machine, "\rIN#1\r");
        GuestProgramRig::Type (machine, pokes + "\r");
        GuestRun::RunUntil (machine, [&machine, kVector] ()
        {
            std::vector<Byte>  bytes = GuestSession::GuestBytesAt (machine, kVector, 2);



            return (bytes[0] | (bytes[1] << 8)) == kInput;
        }, kTypeCap, L"the POKEs put port 1's input routine behind the operating system's hook");

        AssertSucceeded (LinkBootstrap::BuildLines (lines));

        for (const std::string & line : lines)
        {
            for (char c : line)
            {
                port1->EnqueueReceivedBytes (reinterpret_cast<const Byte *> (&c), 1);
                machine.GetRunner().RunCycles (kCharCycles);
                GuestRun::RunUntil (machine, isRead, kTypeCap, L"the monitor reads the character", kReadSlice);
            }
        }

        GuestRun::RunUntil (machine, isReady, kTypeCap, L"the loader sends its ready byte on port 1");
        port1->SetEndpoint (nullptr);
    }
};
