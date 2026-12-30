#include "Pch.h"

#include "Shell/EmulatorShell.h"
#include "Shell/Components/ShellAudio.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/Components/ShellTapeDeck.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"
#include "Core/JsonParser.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDevicePrefsTests
//
//  The saved settings of a machine, applied over those of the machine that ran
//  before it, as a machine switch does. EmulatorShell is driven without
//  Initialize, as ShellKeyWiringTests does.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MachineDevicePrefsTests)
{
public:

    class TestShell : public EmulatorShell
    {
    public:
        using EmulatorShell::ApplyMachineDevicePrefs;
    };


    //  Every setting at a value that isn't its default.
    static constexpr const char *  kpszAllChanged = R"(
    {
        "floppySoundEnabled": false,
        "floppyMechanism":    "alps",
        "driveOnePan":        0.75,
        "tapeVolume":         0.25,
        "fastTapeLoading":    false,
        "fastFloppyLoading":  false,
        "eightyColumnSwitch": true,
        "keyboardDvorak":     true,
        "writeProtect":       [ true, false ]
    })";


    static JsonValue ParseOrFail (const std::string & text)
    {
        JsonValue       value;
        JsonParseError  err;

        AssertSucceeded (JsonParser::Parse (text, value, err));
        return value;
    }


    TEST_METHOD (SavedSettings_ReachTheDevices)
    {
        std::unique_ptr<TestShell>  shell = std::make_unique<TestShell>();
        Apple2eKeyboard             keyboard;
        JsonValue                   prefs = ParseOrFail (kpszAllChanged);



        shell->GetMachine().GetRefs().iieKeyboard = &keyboard;
        shell->ApplyMachineDevicePrefs (&prefs);
        shell->GetMachine().GetRefs().iieKeyboard = nullptr;

        Assert::IsFalse  (shell->GetAudio().GetDriveMixer().IsEnabled());
        Assert::AreEqual (std::wstring (L"Alps"), std::wstring (shell->GetAudio().GetDriveMixer().GetMechanism()));
        Assert::AreEqual (0.25f, shell->GetAudio().GetTapeSource().GetVolume());
        Assert::IsFalse  (shell->GetTapeDeck().IsFastTapeLoading());
        Assert::IsTrue   (keyboard.IsEightyColumnSwitchIn());
        Assert::IsTrue   (keyboard.IsKeyboardSwitchDvorak());
    }


    TEST_METHOD (MachineWithoutSavedSettings_GetsDefaultsNotThePreviousMachines)
    {
        std::unique_ptr<TestShell>  shell = std::make_unique<TestShell>();
        JsonValue                   prefs = ParseOrFail (kpszAllChanged);
        JsonValue                   empty = ParseOrFail ("{}");



        for (const JsonValue * next : { (const JsonValue *) nullptr, (const JsonValue *) &empty })
        {
            shell->ApplyMachineDevicePrefs (&prefs);
            shell->ApplyMachineDevicePrefs (next);

            Assert::IsTrue   (shell->GetAudio().GetDriveMixer().IsEnabled());
            Assert::AreEqual (std::wstring (DriveAudioMixer::kpszDefaultMechanism),
                              std::wstring (shell->GetAudio().GetDriveMixer().GetMechanism()));
            Assert::AreEqual (1.0f, shell->GetAudio().GetTapeSource().GetVolume());
            Assert::IsTrue   (shell->GetTapeDeck().IsFastTapeLoading());
        }
    }


    TEST_METHOD (UnknownMechanism_GetsTheDefault)
    {
        std::unique_ptr<TestShell>  shell = std::make_unique<TestShell>();
        JsonValue                   prefs = ParseOrFail (kpszAllChanged);
        JsonValue                   other = ParseOrFail (R"({ "floppyMechanism": "teac" })");



        shell->ApplyMachineDevicePrefs (&prefs);
        shell->ApplyMachineDevicePrefs (&other);

        Assert::AreEqual (std::wstring (DriveAudioMixer::kpszDefaultMechanism),
                          std::wstring (shell->GetAudio().GetDriveMixer().GetMechanism()));
    }


    TEST_METHOD (EmptyDrive_GetsTheSavedWriteProtection)
    {
        std::unique_ptr<TestShell>  shell = std::make_unique<TestShell>();
        JsonValue                   prefs = ParseOrFail (kpszAllChanged);
        JsonValue                   empty = ParseOrFail ("{}");



        shell->GetDisks().ApplyMachinePrefs (prefs);
        Assert::IsTrue  (shell->GetDisks().GetUserWriteProtect()[0]);
        Assert::IsFalse (shell->GetDisks().GetUserWriteProtect()[1]);
        Assert::IsFalse (shell->GetDisks().IsFastFloppyLoading());

        shell->GetDisks().ApplyMachinePrefs (empty);
        Assert::IsFalse (shell->GetDisks().GetUserWriteProtect()[0], L"no disk is in the drive, so the saved setting applies");
        Assert::IsTrue  (shell->GetDisks().IsFastFloppyLoading());
    }
};
