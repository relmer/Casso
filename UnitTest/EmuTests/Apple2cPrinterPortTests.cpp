#include "Pch.h"

#include "../EhmTestHelper.h"
#include "GuestSession.h"
#include "TestMachine.h"
#include "TextScreenScraper.h"
#include "Core/TextEncoding.h"
#include "Devices/ISerialChannel.h"
#include "Devices/IAciaEndpoint.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cPrinterPortTests
//
//  The //c's printer port, run by Apple's //c firmware from ROM BASIC, on the
//  6551 the Super Serial Card shares. A listing sent to it with PR#1 is
//  transmitted whole, one character time apart at the baud rate the firmware
//  sets, rather than all at once.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple2cPrinterPortTests)
{
public:

    //  PR#1 and LIST on a //c with no disk, and the cycle each byte of the
    //  printer port finished sending on.
    TEST_METHOD (AListingSentToThePrinterPort_IsPacedAtItsBaudRate)
    {
        TestMachine       machine    ("Apple2c");
        ISerialChannel  * port1      = nullptr;
        Recorder          recorder;
        uint64_t          minGap     = UINT64_MAX;
        double            charCycles = 0.0;



        //  The //c starts from its reset, which sets up the serial ports'
        //  defaults. Control-Reset then ends the boot of the empty drive at
        //  Applesoft's prompt.
        machine.PowerCycle();
        machine.GetRunner().RunCycles (kResetCycles);
        machine.SoftReset();
        RunUntil (machine, [&machine] () { return HasRow (machine, "]"); }, L"Applesoft's prompt after Control-Reset");

        Assert::IsTrue (machine.GetRefs().serialChips.size() >= 1, L"the //c has its serial ports");
        port1        = machine.GetRefs().serialChips[0];
        recorder.cpu = machine.GetCpu();
        port1->SetEndpoint (&recorder);

        //  A printer on the line drives clear to send, data set ready and
        //  carrier detect on; with CTS off the 6551 does not transmit.
        port1->SetModemInputs (true, true, true);

        //  The //c drops the first key after Control-Reset.
        TypeLine (machine, "");
        TypeLine (machine, "10 PRINT \"HELLO\"");
        TypeLine (machine, "20 END");
        TypeLine (machine, "PR#1");
        TypeLine (machine, "LIST");

        RunUntil (machine, [&recorder] () { return recorder.text.find ("20  END") != std::string::npos; }, L"the listing sent");
        port1->SetEndpoint (nullptr);

        Assert::IsTrue (recorder.text.find ("10  PRINT \"HELLO\"") != std::string::npos, Widen ("line 10 left the printer port: " + recorder.text).c_str());

        for (size_t i = 1; i < recorder.cycles.size(); i++)
        {
            minGap = std::min (minGap, recorder.cycles[i] - recorder.cycles[i - 1]);
        }

        charCycles = port1->GetTransmitCharacterCycles();

        Assert::IsTrue (recorder.cycles.size() > 20, L"enough bytes to measure");
        Assert::IsTrue ((double) minGap >= charCycles * kGapTolerance,
                        Widen (std::format ("no two bytes closer than one character time: {} cycles apart, the character time {:.0f}",
                                            minGap, charCycles)).c_str());
    }


private:

    //  Each byte as it finishes sending, its high bit cleared, with the CPU
    //  cycle it finished on.
    struct Recorder : public IAciaEndpoint
    {
        EmuCpu                 * cpu = nullptr;
        std::string              text;
        std::vector<uint64_t>    cycles;

        void  OnByteTransmitted (Byte value) override
        {
            text += (char) (value & 0x7F);
            cycles.push_back (cpu->GetTotalCycles());
        }
    };


    //  A byte finishes on the CPU instruction after its last bit time, so two
    //  can land up to an instruction closer than the character time.
    static constexpr double    kGapTolerance  = 0.98;
    static constexpr uint64_t  kStepCycles    = 17'030;        // a frame
    static constexpr uint64_t  kMostCycles    = 20'000'000;
    static constexpr uint64_t  kKeyPollCycles = 1'000;
    static constexpr uint64_t  kKeyCycles     = 5'000;
    static constexpr uint64_t  kResetCycles   = 500'000;


    static void  RunUntil (TestMachine & machine, const std::function<bool()> & isDone, const wchar_t * what, uint64_t step = kStepCycles)
    {
        uint64_t  spent = 0;
        bool      isMet = isDone();



        while (!isMet && spent < kMostCycles)
        {
            spent += machine.GetRunner().RunCycles (step);
            isMet  = isDone();
        }

        Assert::IsTrue (isMet, (what + std::wstring (L": ") + Widen (Screen (machine))).c_str());
    }


    //  Each key pressed once the last one is read and drawn.
    static void  TypeLine (TestMachine & machine, const std::string & line)
    {
        for (char key : line + "\r")
        {
            machine.GetRefs().keyboard->PressKey ((Byte) key);
            RunUntil (machine, [&machine] () { return machine.GetRefs().keyboard->IsStrobeClear(); }, L"the key read", kKeyPollCycles);
            machine.GetRunner().RunCycles (kKeyCycles);
        }

        machine.GetRunner().RunCycles (2 * kStepCycles);
    }


    static bool  HasRow (TestMachine & machine, const char * start)
    {
        bool  isFound = false;



        for (const std::string & row : TextScreenScraper::Scrape (machine))
        {
            isFound = isFound || row.starts_with (start);
        }

        return isFound;
    }


    static std::string  Screen (TestMachine & machine)
    {
        std::string  text;



        for (const std::string & row : TextScreenScraper::Scrape (machine))
        {
            text += GuestSession::TrimTrailingBlanks (row) + "|";
        }

        return text;
    }


    static std::wstring  Widen (const std::string & text)
    {
        return TextEncoding::NarrowToWide (text);
    }
};
