#include "Pch.h"

#include "Ui/Settings/SettingsMachineStages.h"
#include "Ui/Settings/IMachineSettingsSource.h"
#include "Ui/Settings/SettingsPanelState.h"

#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FakeMachineSettingsSource
//
//  In-memory machine documents by id. A machine not in the list fails to
//  load, and every load is counted.
//
////////////////////////////////////////////////////////////////////////////////

class FakeMachineSettingsSource : public IMachineSettingsSource
{
public:
    std::map<std::string, std::string>  documents;
    std::map<std::string, int>          loads;

    HRESULT LoadMachineSettings (const std::string & machineId, JsonValue & outDefaultJson, JsonValue & outMergedJson) override
    {
        HRESULT         hr    = S_OK;
        JsonParseError  error;
        auto            found = documents.find (machineId);



        ++loads[machineId];

        BAIL_OUT_IF (found == documents.end(), HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

        hr = JsonParser::Parse (found->second, outDefaultJson, error);
        CHR (hr);

        outMergedJson = outDefaultJson;

    Error:
        return hr;
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsMachineStagesTests
//
//  The staged copy of every machine the Settings window visits: a pick
//  brings back a stored machine with its edits, loads a new one once, and
//  changes nothing when the load fails.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SettingsMachineStagesTests)
{
public:

    static constexpr const char *  kApple2eJson = R"JSON({
        "$cassoMachineVersion": 1,
        "name": "Apple2e",
        "internalDevices": [ { "type": "keyboard" } ],
        "slots": [ { "slot": 6, "device": "disk-ii" } ]
    })JSON";

    static constexpr const char *  kApple2cJson = R"JSON({
        "$cassoMachineVersion": 1,
        "name": "Apple2c",
        "internalDevices": [ { "type": "keyboard" } ],
        "ports": [ { "name": "disk",    "device": "" },
                   { "name": "serial1", "device": "" },
                   { "name": "serial2", "device": "imagewriter" } ]
    })JSON";

    static constexpr const char *  kApple2Json = R"JSON({
        "$cassoMachineVersion": 1,
        "name": "Apple2",
        "internalDevices": [ { "type": "keyboard" } ],
        "slots": [ { "slot": 6, "device": "disk-ii" } ]
    })JSON";


    //  A source with three machines and a state opened on the //e.
    struct Fixture
    {
        FakeMachineSettingsSource             source;
        std::unique_ptr<SettingsPanelState>   state  = std::make_unique<SettingsPanelState>();
        SettingsMachineStages                 stages;

        Fixture()
        {
            source.documents = { { "Apple2e", kApple2eJson }, { "Apple2c", kApple2cJson }, { "Apple2", kApple2Json } };
            Assert::IsFalse (source.documents.empty());

            stages.Bind (state.get(), &source);
            AssertSucceeded (stages.Open ("Apple2e"));
        }
    };


    static std::string WriteCompact (const JsonValue & value)
    {
        std::string          text;
        JsonWriter::Options  opts;



        opts.fPretty = false;
        AssertSucceeded (JsonWriter::Write (value, opts, text));

        return text;
    }


    TEST_METHOD (Open_LoadsTheRunningMachineAndPicksIt)
    {
        Fixture  f;



        Assert::AreEqual (std::string ("Apple2e"), f.state->GetMachineName());
        Assert::AreEqual (std::string ("Apple2e"), f.stages.GetPickedMachine());
        Assert::AreEqual (std::string ("Apple2e"), f.stages.GetRunningMachine());
        Assert::IsTrue   (f.stages.IsRunningPicked());
    }


    TEST_METHOD (Pick_ThePickedMachineAgainChangesNothing)
    {
        Fixture  f;



        f.state->SetSpeedMode (SettingsSpeedMode::Maximum);

        AssertSucceeded (f.stages.Pick ("Apple2e"));

        Assert::AreEqual (1, f.source.loads["Apple2e"]);
        Assert::IsTrue   (f.state->IsDirty(), L"the edit is in place");
        Assert::IsTrue   (f.stages.IsRunningPicked());
    }


    TEST_METHOD (Pick_ANewMachineLoadsIt)
    {
        Fixture  f;



        AssertSucceeded (f.stages.Pick ("Apple2c"));

        Assert::AreEqual (std::string ("Apple2c"), f.state->GetMachineName());
        Assert::AreEqual (std::string ("Apple2c"), f.stages.GetPickedMachine());
        Assert::AreEqual (std::string ("Apple2e"), f.stages.GetRunningMachine());
        Assert::IsFalse  (f.stages.IsRunningPicked());
        Assert::IsTrue   (f.state->HasBuiltInSerialPorts());
        Assert::AreEqual (1, f.source.loads["Apple2c"]);
    }


    TEST_METHOD (Pick_AStoredMachineRestoresItsEditWithoutALoad)
    {
        Fixture  f;



        f.state->SetSpeedMode (SettingsSpeedMode::Maximum);

        AssertSucceeded (f.stages.Pick ("Apple2c"));
        Assert::IsTrue  (f.state->GetPrefs().speedMode != SettingsSpeedMode::Maximum, L"the //c has the speed in its document");

        AssertSucceeded (f.stages.Pick ("Apple2e"));

        Assert::AreEqual (std::string ("Apple2e"), f.state->GetMachineName());
        Assert::IsTrue   (f.state->GetPrefs().speedMode == SettingsSpeedMode::Maximum);
        Assert::IsTrue   (f.state->IsDirty());
        Assert::AreEqual (1, f.source.loads["Apple2e"], L"the stored stage is used");

        AssertSucceeded (f.stages.Pick ("Apple2c"));
        Assert::AreEqual (1, f.source.loads["Apple2c"], L"the stored stage is used");
    }


    TEST_METHOD (Pick_AFailedLoadChangesNothing)
    {
        Fixture      f;
        HRESULT      hr = S_OK;
        std::string  before;



        AssertSucceeded (f.stages.Pick ("Apple2c"));
        f.state->SetSpeedMode (SettingsSpeedMode::Maximum);
        before = WriteCompact (f.state->BuildCurrentJson());

        hr = f.stages.Pick ("Apple3");

        Assert::IsTrue   (FAILED (hr));
        Assert::AreEqual (std::string ("Apple2c"), f.stages.GetPickedMachine());
        Assert::AreEqual (std::string ("Apple2c"), f.state->GetMachineName());
        Assert::AreEqual (before, WriteCompact (f.state->BuildCurrentJson()));
        Assert::IsTrue   (f.stages.GetEditedMachines() == std::set<std::string> { "Apple2c" });

        AssertSucceeded (f.stages.Pick ("Apple2e"));
        Assert::AreEqual (1, f.source.loads["Apple2e"], L"the //e is in the stored stages");
    }


    TEST_METHOD (Edited_NoEditsIsEmpty)
    {
        Fixture  f;



        AssertSucceeded (f.stages.Pick ("Apple2c"));

        Assert::IsTrue (f.stages.GetEditedMachines().empty());
    }


    TEST_METHOD (Edited_ThePickedMachineIsListed)
    {
        Fixture  f;



        AssertSucceeded (f.stages.Pick ("Apple2c"));
        f.state->SetSpeedMode (SettingsSpeedMode::Maximum);

        Assert::IsTrue (f.stages.GetEditedMachines() == std::set<std::string> { "Apple2c" });
    }


    TEST_METHOD (Edited_AStoredMachineIsListed)
    {
        Fixture  f;



        f.state->SetSpeedMode (SettingsSpeedMode::Maximum);
        AssertSucceeded (f.stages.Pick ("Apple2c"));
        AssertSucceeded (f.stages.Pick ("Apple2"));

        Assert::IsTrue (f.stages.GetEditedMachines() == std::set<std::string> { "Apple2e" });
    }


    TEST_METHOD (Edited_AnEditChangedBackIsNotListed)
    {
        Fixture            f;
        SettingsSpeedMode  saved = SettingsSpeedMode::Authentic;



        saved = f.state->GetPrefs().speedMode;
        f.state->SetSpeedMode (SettingsSpeedMode::Maximum);
        f.state->SetSpeedMode (saved);
        AssertSucceeded (f.stages.Pick ("Apple2c"));

        Assert::IsTrue (f.stages.GetEditedMachines().empty());
    }


    TEST_METHOD (RunningPrefs_ComeFromTheStateWhenTheRunningMachineIsPicked)
    {
        Fixture  f;



        f.state->SetSpeedMode (SettingsSpeedMode::Maximum);

        Assert::IsTrue (f.stages.GetRunningPrefs().speedMode == SettingsSpeedMode::Maximum);
    }


    TEST_METHOD (RunningPrefs_ComeFromTheStoredStageWhenAnotherMachineIsPicked)
    {
        Fixture  f;



        f.state->SetSpeedMode (SettingsSpeedMode::Maximum);
        AssertSucceeded (f.stages.Pick ("Apple2c"));
        f.state->SetSpeedMode (SettingsSpeedMode::Double);

        Assert::IsTrue (f.stages.GetRunningPrefs().speedMode == SettingsSpeedMode::Maximum);
    }


    //  A state saved on another machine switches machines with the window
    //  open. The picked machine stays, and OK switches back to it.
    TEST_METHOD (SetRunningMachine_MarksTheMachineSwitchedTo)
    {
        Fixture  f;



        AssertSucceeded (f.stages.SetRunningMachine ("Apple2c"));

        Assert::AreEqual (std::string ("Apple2c"), f.stages.GetRunningMachine());
        Assert::AreEqual (std::string ("Apple2e"), f.stages.GetPickedMachine());
        Assert::IsFalse  (f.stages.IsRunningPicked());
        Assert::IsTrue   (f.stages.GetEditedMachines().empty(), L"a machine that was only loaded has no edits");

        AssertSucceeded  (f.stages.Pick ("Apple2c"));
        Assert::IsTrue   (f.stages.IsRunningPicked());
        Assert::AreEqual (1, f.source.loads["Apple2c"]);
    }


    TEST_METHOD (SetRunningMachine_AFailedLoadStillMarksTheMachine)
    {
        Fixture  f;
        HRESULT  hr = S_OK;



        hr = f.stages.SetRunningMachine ("Apple3");

        Assert::IsTrue   (FAILED (hr));
        Assert::AreEqual (std::string ("Apple3"), f.stages.GetRunningMachine());
        Assert::IsFalse  (f.stages.IsRunningPicked());
    }


    //  Cancel restores the saved preferences, so an edit to the machine isn't
    //  among them.
    TEST_METHOD (RunningSavedPrefs_LeaveOutTheEdits)
    {
        Fixture  f;



        f.state->SetSpeedMode (SettingsSpeedMode::Maximum);
        Assert::IsTrue (f.stages.GetRunningSavedPrefs().speedMode != SettingsSpeedMode::Maximum, L"while it is picked");

        AssertSucceeded (f.stages.Pick ("Apple2c"));
        Assert::IsTrue (f.stages.GetRunningSavedPrefs().speedMode != SettingsSpeedMode::Maximum, L"while it is stored");
    }


    TEST_METHOD (Clear_DropsTheStoredStages)
    {
        Fixture  f;



        f.state->SetSpeedMode (SettingsSpeedMode::Maximum);
        AssertSucceeded (f.stages.Pick ("Apple2c"));

        f.stages.Clear();

        Assert::IsTrue   (f.stages.GetEditedMachines().empty());
        AssertSucceeded  (f.stages.Pick ("Apple2e"));
        Assert::AreEqual (2, f.source.loads["Apple2e"], L"the //e loads again");
    }


    //  A refresh that returns each machine's document as the fake source has
    //  it, counting the machines it was called for.
    static SettingsMachineStages::RefreshFn MakeRefresh (const FakeMachineSettingsSource & source, std::vector<std::string> & refreshed)
    {
        return [&source, &refreshed] (const std::string & machineId, const JsonValue &, JsonValue & outMergedJson)
        {
            JsonParseError  error;

            refreshed.push_back (machineId);
            return JsonParser::Parse (source.documents.at (machineId), outMergedJson, error);
        };
    }


    static SettingsSpeedMode GetSavedSpeed (const SettingsMachineStages::MachineSave & save)
    {
        SettingsPanelState  st;

        AssertSucceeded (st.LoadFromMachine (save.machineId, save.defaultJson, save.savedJson));
        return st.GetPrefs().speedMode;
    }


    //  The //e and //c were edited and stored; the ][ is picked and edited.
    static void EditThreeMachines (Fixture & f)
    {
        f.state->SetSpeedMode (SettingsSpeedMode::Maximum);
        AssertSucceeded (f.stages.Pick ("Apple2c"));
        f.state->SetSpeedMode (SettingsSpeedMode::Double);
        AssertSucceeded (f.stages.Pick ("Apple2"));
        f.state->SetSpeedMode (SettingsSpeedMode::Maximum);
    }


    TEST_METHOD (BuildSaves_ListsTheEditedStoredMachines)
    {
        Fixture                                          f;
        std::vector<std::string>                         refreshed;
        std::vector<SettingsMachineStages::MachineSave>  saves;



        EditThreeMachines (f);
        AssertSucceeded (f.stages.Pick ("Apple2e"));
        AssertSucceeded (f.stages.Pick ("Apple2"));

        f.stages.BuildSaves (MakeRefresh (f.source, refreshed), saves);

        Assert::AreEqual ((size_t) 2, saves.size(), L"the picked ][ is not listed");
        Assert::AreEqual (std::string ("Apple2c"), saves[0].machineId);
        Assert::AreEqual (std::string ("Apple2e"), saves[1].machineId);
    }


    TEST_METHOD (BuildSaves_EachDocumentHasOnlyItsMachinesEdit)
    {
        Fixture                                          f;
        std::vector<std::string>                         refreshed;
        std::vector<SettingsMachineStages::MachineSave>  saves;



        EditThreeMachines (f);

        f.stages.BuildSaves (MakeRefresh (f.source, refreshed), saves);

        Assert::AreEqual ((size_t) 2, saves.size());
        Assert::IsTrue   (GetSavedSpeed (saves[0]) == SettingsSpeedMode::Double,  L"the //c's edit");
        Assert::IsTrue   (GetSavedSpeed (saves[1]) == SettingsSpeedMode::Maximum, L"the //e's edit");
        Assert::IsTrue   (refreshed == std::vector<std::string> { "Apple2c", "Apple2e" });
    }


    //  A key written to a machine's saved settings while the window was open
    //  is in the document saved for it.
    TEST_METHOD (BuildSaves_KeepsAKeyOnlyInTheRefreshedDocument)
    {
        Fixture                                          f;
        std::vector<SettingsMachineStages::MachineSave>  saves;
        std::string                                      text;
        JsonWriter::Options                              opts;
        auto                                             refresh = [] (const std::string &, const JsonValue &, JsonValue & outMergedJson)
        {
            JsonParseError  error;

            return JsonParser::Parse (R"JSON({
                "$cassoMachineVersion": 1,
                "name": "Apple2e",
                "internalDevices": [ { "type": "keyboard" } ],
                "slots": [ { "slot": 6, "device": "disk-ii" } ],
                "$cassoUiPrefs": { "probeKey": "written while open" }
            })JSON", outMergedJson, error);
        };



        f.state->SetSpeedMode (SettingsSpeedMode::Maximum);
        AssertSucceeded (f.stages.Pick ("Apple2c"));

        f.stages.BuildSaves (refresh, saves);

        Assert::AreEqual ((size_t) 1, saves.size());
        opts.fPretty = false;
        AssertSucceeded (JsonWriter::Write (saves[0].savedJson, opts, text));
        Assert::IsTrue  (text.find ("\"probeKey\"") != std::string::npos);
        Assert::IsTrue  (GetSavedSpeed (saves[0]) == SettingsSpeedMode::Maximum);
    }


    TEST_METHOD (BuildSaves_AFailedRefreshKeepsTheOtherMachines)
    {
        Fixture                                          f;
        std::vector<SettingsMachineStages::MachineSave>  saves;
        auto                                             refresh = [&f] (const std::string & machineId, const JsonValue &, JsonValue & outMergedJson)
        {
            JsonParseError  error;

            return (machineId == "Apple2e") ? E_FAIL
                                            : JsonParser::Parse (f.source.documents.at (machineId), outMergedJson, error);
        };



        EditThreeMachines (f);

        f.stages.BuildSaves (refresh, saves);

        Assert::AreEqual ((size_t) 2, saves.size());
        Assert::IsTrue   (GetSavedSpeed (saves[0]) == SettingsSpeedMode::Double);
        Assert::IsTrue   (GetSavedSpeed (saves[1]) == SettingsSpeedMode::Maximum, L"built over the settings read at load");
    }


    TEST_METHOD (BuildSaves_IsEmptyWithNoEditedStoredMachine)
    {
        Fixture                                          f;
        std::vector<std::string>                         refreshed;
        std::vector<SettingsMachineStages::MachineSave>  saves;



        AssertSucceeded (f.stages.Pick ("Apple2c"));
        f.state->SetSpeedMode (SettingsSpeedMode::Maximum);

        f.stages.BuildSaves (MakeRefresh (f.source, refreshed), saves);

        Assert::IsTrue (saves.empty());
        Assert::IsTrue (refreshed.empty());
    }
};
