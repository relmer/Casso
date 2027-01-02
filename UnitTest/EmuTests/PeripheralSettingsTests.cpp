#include "Pch.h"

#include "Core/JsonParser.h"
#include "HResultAssert.h"
#include "Shell/MachineManager.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PeripheralSettingsTests
//
//  What a machine switch connects, read from the machine's saved config.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PeripheralSettingsTests)
{
public:

    TEST_METHOD (AConfigWithNoSettingsHasOnlyTheMouse)
    {
        JsonValue                           json     = Parse ("{}");
        MachineManager::PeripheralSettings  settings = MachineManager::ReadPeripheralSettings (json);



        Assert::IsTrue    (settings.isRead);
        Assert::IsTrue    (settings.hasMouse);
        Assert::IsFalse   (settings.hasExternalDrive);
        Assert::IsFalse   (settings.hasRecorder);
        Assert::IsNull    (settings.uiPrefs);
        Assert::AreNotEqual<int> (0, settings.colorCommand);
    }


    TEST_METHOD (SavedSettingsAreRead)
    {
        JsonValue                           json     = Parse (R"({"$cassoUiPrefs":{"externalDriveConnected":true,"mouseConnected":false,"tapeRecorderConnected":true}})");
        MachineManager::PeripheralSettings  settings = MachineManager::ReadPeripheralSettings (json);



        Assert::IsFalse   (settings.hasMouse);
        Assert::IsTrue    (settings.hasExternalDrive);
        Assert::IsTrue    (settings.hasRecorder);
        Assert::IsNotNull (settings.uiPrefs);
    }


    TEST_METHOD (TheDiskPortHasPriorityOverTheOldSetting)
    {
        JsonValue  empty   = Parse (R"({"$cassoUiPrefs":{"externalDriveConnected":true},"ports":[{"name":"printer","device":"x"},{"name":"disk","device":""}]})");
        JsonValue  plugged = Parse (R"({"ports":[{"name":"disk","device":"disk-iic"}]})");



        Assert::IsFalse (MachineManager::ReadPeripheralSettings (empty).hasExternalDrive);
        Assert::IsTrue  (MachineManager::ReadPeripheralSettings (plugged).hasExternalDrive);
    }


private:

    static JsonValue Parse (const std::string & text)
    {
        JsonValue       json;
        JsonParseError  error;
        HRESULT         hr    = JsonParser::Parse (text, json, error);



        AssertSucceeded (hr, L"Parse");
        return json;
    }
};
