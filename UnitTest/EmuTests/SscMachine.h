#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "GuestSession.h"
#include "SscFirmware.h"
#include "TestMachine.h"
#include "TextScreenScraper.h"
#include "Core/MachineConfig.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Common/SuperSerialCard.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SscMachine
//
//  An Apple with a Super Serial Card, a Disk II if the setup has one, and no
//  other card, at ROM BASIC's prompt with no disk booted. Every wait ends on a
//  condition, and the test fails at the wait's cycle cap.
//
////////////////////////////////////////////////////////////////////////////////

struct SscMachine
{
    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;

    static constexpr uint64_t  kClockHz       = 1'020'484;
    static constexpr uint64_t  kStepCycles    = 17'030;        // a frame
    static constexpr uint64_t  kMostCycles    = 20'000'000;
    static constexpr uint64_t  kKeyPollCycles = 1'000;
    static constexpr uint64_t  kKeyCycles     = 5'000;
    static constexpr uint64_t  kResetCycles   = kClockHz / 4;
    static constexpr Word      kBasicCold     = 0xE000;

    struct Setup
    {
        std::string        machineId       = "Apple2e";
        int                slot            = 5;
        std::vector<Byte>  firmware;                       // empty for a card with none
        std::string        switchesSw1     = SscFirmware::kCommunicationsSw1;
        std::string        switchesSw2     = SscFirmware::kShippedSw2;
        bool               hasLanguageCard = true;
        bool               hasDiskII       = true;
    };

    std::string  machineId;
    bool         hasDiskII = true;
    TestMachine  machine;

    explicit SscMachine (const Setup & setup)
        : machineId (setup.machineId),
          hasDiskII (setup.hasDiskII),
          machine   (setup.machineId, [&setup] (MachineConfig & config) { Configure (setup, config); })
    {
        machine.SetVideoTiming (std::make_unique<VideoTiming>());
        machine.GetCpu()->SetVideoTiming (machine.GetVideoTiming());
        machine.PowerCycle();

        AssertSucceeded (GetCard().SetFirmware (setup.firmware));
    }

    static void  Configure (const Setup & setup, MachineConfig & config)
    {
        std::erase_if (config.slots, [&setup] (const SlotConfig & slot) { return slot.device != kpszSuperSerialCardDevice && (slot.device != kpszDiskIiDevice || !setup.hasDiskII); });

        if (!setup.hasLanguageCard)
        {
            std::erase_if (config.internalDevices, [] (const InternalDevice & device) { return device.type == kpszLanguageCardDevice; });
        }

        for (SlotConfig & slot : config.slots)
        {
            if (slot.device == kpszSuperSerialCardDevice)
            {
                slot.slot           = setup.slot;
                slot.enabled        = true;
                slot.firmware       = "";
                slot.firmwarePath   = "";
                slot.firmwareStatus = SlotFirmwareStatus::None;
                slot.switchesSw1    = setup.switchesSw1;
                slot.switchesSw2    = setup.switchesSw2;
                slot.ports.clear();
            }
        }
    }

    SuperSerialCard &  GetCard() { return *machine.GetRefs().superSerialCard; }

    //  Runs until `isDone`, which is called before each step.
    void  RunUntil (const std::function<bool()> & isDone, uint64_t most, const wchar_t * what, uint64_t step = kStepCycles)
    {
        uint64_t  spent = 0;
        bool      isMet = isDone();



        while (!isMet && spent < most)
        {
            spent += machine.RunCycles (step);
            isMet  = isDone();
        }

        Assert::IsTrue (isMet, std::format (L"{} within {} cycles: {}", what, most, Widen (Screen())).c_str());
    }

    //  At BASIC's prompt with no disk booted. A machine with an empty Disk II
    //  gets BASIC's cold start in place of the ROM's boot of drive 1, and the
    //  original ][, whose ROM stops at the monitor, in place of the monitor.
    void  StartAtPrompt()
    {
        if (hasDiskII || IsIntegerBasic())
        {
            machine.RunCycles (kResetCycles);
            machine.GetCpu()->SetPC (kBasicCold);
        }

        RunUntilPrompt (L"BASIC's prompt");
    }

    //  Until the prompt is drawn, and a frame more, in which BASIC starts
    //  reading its next line and the card's firmware sets up its 6551.
    void  RunUntilPrompt (const wchar_t * what)
    {
        RunUntil ([this] () { return IsAtPrompt (GetPrompt()); }, kMostCycles, what);
        machine.RunCycles (kStepCycles);
    }

    //  The original ][ has Integer BASIC; the others have Applesoft.
    bool  IsIntegerBasic () const { return machineId == "Apple2"; }
    char  GetPrompt      () const { return IsIntegerBasic() ? '>' : ']'; }

    //  Whether the screen's last nonblank row is the prompt `glyph`, with at
    //  most the cursor after it.
    bool  IsAtPrompt (char glyph)
    {
        std::string  last;



        for (const std::string & row : Rows())
        {
            last = row.empty() ? last : row;
        }

        return !last.empty() && last[0] == glyph && last.size() <= 2;
    }

    //  Each key pressed once the last one is read and drawn. While it sends a
    //  character, the card's firmware reads the keyboard and discards any key
    //  pressed there.
    void  Type (const std::string & text)
    {
        for (char key : text)
        {
            machine.GetRefs().keyboard->PressKey ((Byte) key);
            RunUntil ([this] () { return machine.GetRefs().keyboard->IsStrobeClear(); }, kMostCycles, L"the key read", kKeyPollCycles);
            machine.RunCycles (kKeyCycles);
        }
    }

    //  The text screen's rows with no trailing blanks.
    std::vector<std::string>  Rows()
    {
        std::vector<std::string>  rows = TextScreenScraper::Scrape (machine);



        for (std::string & row : rows)
        {
            row = GuestSession::TrimTrailingBlanks (row);
        }

        return rows;
    }

    std::string  Row (size_t row)
    {
        return Rows()[row];
    }

    std::string  Screen()
    {
        std::string  text;



        for (const std::string & row : Rows())
        {
            text += row + "|";
        }

        return text;
    }

    std::wstring  Widen (const std::string & text) const
    {
        return TextEncoding::NarrowToWide (machineId + ": " + text);
    }
};
