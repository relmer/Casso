#include "Pch.h"

#include "InMemoryFileSystem.h"

#include "Config/UserConfigStore.h"

#include "Core/JsonParser.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SharedPrefsTests
//
//  Two stores over one file, as two running Cassos have. Each writes only
//  what it changed, so neither puts an old value back over a newer one.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SharedPrefsTests)
{
public:

    static constexpr const wchar_t *  kpszBaseDir = L"C:\\Casso";


    // Counts writes, and any access to a file outside RunLocked.
    class LockCheckingFileSystem : public InMemoryFileSystem
    {
    public:
        int  writeCount    = 0;
        int  unlockedCount = 0;
        int  lockDepth     = 0;

        HRESULT RunLocked (const std::wstring & path, const std::function<HRESULT()> & work) override
        {
            HRESULT  hr = S_OK;

            Assert::IsTrue (path.ends_with (L"UserPrefs.json"));

            lockDepth++;
            hr = work();
            lockDepth--;

            return hr;
        }

        HRESULT ReadAllText (const std::wstring & path, std::string & outContent) override
        {
            unlockedCount += (lockDepth == 0) ? 1 : 0;

            return InMemoryFileSystem::ReadAllText (path, outContent);
        }

        HRESULT WriteAllText (const std::wstring & path, const std::string & content) override
        {
            unlockedCount += (lockDepth == 0) ? 1 : 0;
            writeCount++;

            return InMemoryFileSystem::WriteAllText (path, content);
        }
    };


    // A running Casso: a store and the prefs it loaded.
    struct Instance
    {
        UserConfigStore  store { kpszBaseDir };
        GlobalUserPrefs  prefs;
    };


    static JsonValue ParseOrFail (const std::string & text)
    {
        JsonValue       value;
        JsonParseError  err;

        AssertSucceeded (JsonParser::Parse (text, value, err));
        return value;
    }


    static void Start (Instance & instance, InMemoryFileSystem & fs)
    {
        UserConfigStore::LoadReport  report;

        AssertSucceeded (instance.store.LoadAll (instance.prefs, fs, report));
    }


    static GlobalUserPrefs ReadSaved (InMemoryFileSystem & fs)
    {
        UserConfigStore  store (kpszBaseDir);
        GlobalUserPrefs  saved;

        AssertSucceeded (store.ReadGlobalPrefs (fs, saved));
        return saved;
    }


    // Writes the file both instances start from.
    static void Seed (InMemoryFileSystem & fs)
    {
        Instance  first;

        Start (first, fs);
        first.prefs.window.placements["A"] = { 10, 20, 800, 600, false };
        first.prefs.window.placements["B"] = { 30, 40, 900, 700, false };
        first.prefs.monitorTilt["Tube"]    = 0.5f;
        first.prefs.recentDisks            = { "C:\\Old.dsk" };
        first.prefs.recentDiskLoadedAt     = { 1 };
        AssertSucceeded (first.store.SaveAll (first.prefs, fs));
    }


    static JsonValue GetMachineDefaults()
    {
        return ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Authentic\",\"colorMode\":\"color\"}");
    }


    static std::string ReadMachineString (InMemoryFileSystem & fs, const std::string & machine, const std::string & key)
    {
        UserConfigStore  store (kpszBaseDir);
        JsonValue        merged;
        std::string      value;

        AssertSucceeded (store.Load (machine, GetMachineDefaults(), fs, merged));
        Assert::IsTrue  (merged.HasString (key, value));
        return value;
    }


    static void SaveMachineString (Instance & instance, InMemoryFileSystem & fs, const std::string & machine, const std::string & key, const std::string & value)
    {
        JsonValue                                       merged;
        std::vector<std::pair<std::string, JsonValue>>  entries;

        AssertSucceeded (instance.store.Load (machine, GetMachineDefaults(), fs, merged));
        entries = merged.GetObjectEntries();

        for (auto & entry : entries)
        {
            if (entry.first == key)
            {
                entry.second = JsonValue (value);
            }
        }

        AssertSucceeded (instance.store.SaveDelta (machine, JsonValue (std::move (entries)), GetMachineDefaults(), fs));
    }


    TEST_METHOD (SaveAll_EachInstanceChangesAKey_BothChangesSurviveInEitherOrder)
    {
        for (bool isFirstSavedFirst : { true, false })
        {
            InMemoryFileSystem  fs;
            Instance            first;
            Instance            second;
            GlobalUserPrefs     saved;


            Seed  (fs);
            Start (first, fs);
            Start (second, fs);

            first.prefs.activeTheme    = "DarkModern";
            second.prefs.showStatusBar = false;

            Instance &  earlier = isFirstSavedFirst ? first  : second;
            Instance &  later   = isFirstSavedFirst ? second : first;

            AssertSucceeded (earlier.store.SaveAll (earlier.prefs, fs));
            AssertSucceeded (later.store.SaveAll   (later.prefs, fs));

            saved = ReadSaved (fs);
            Assert::AreEqual (std::string ("DarkModern"), saved.activeTheme);
            Assert::IsFalse  (saved.showStatusBar);
        }
    }


    TEST_METHOD (SaveAll_NothingChanged_WritesNothing)
    {
        LockCheckingFileSystem  fs;
        Instance                instance;


        Seed  (fs);
        Start (instance, fs);
        fs.writeCount = 0;

        AssertSucceeded (instance.store.SaveAll (instance.prefs, fs));
        Assert::AreEqual (0, fs.writeCount);

        instance.prefs.activeTheme = "DarkModern";
        AssertSucceeded (instance.store.SaveAll (instance.prefs, fs));
        Assert::AreEqual (1, fs.writeCount);

        AssertSucceeded (instance.store.SaveAll (instance.prefs, fs));
        Assert::AreEqual (1, fs.writeCount, L"the change is saved once");
    }


    // A change counts once. Saving it again later would put it back over the
    // other instance's newer value.
    TEST_METHOD (SaveAll_AfterItsChangeWasSaved_DoesNotWriteItAgain)
    {
        InMemoryFileSystem  fs;
        Instance            first;
        Instance            second;


        Seed  (fs);
        Start (first, fs);

        first.prefs.activeTheme = "DarkModern";
        AssertSucceeded (first.store.SaveAll (first.prefs, fs));

        Start (second, fs);
        second.prefs.activeTheme = "Retro Terminal";
        AssertSucceeded (second.store.SaveAll (second.prefs, fs));

        first.prefs.showStatusBar = false;
        AssertSucceeded (first.store.SaveAll (first.prefs, fs));

        Assert::AreEqual (std::string ("Retro Terminal"), ReadSaved (fs).activeTheme);
        Assert::IsFalse  (ReadSaved (fs).showStatusBar);
    }


    TEST_METHOD (SaveAll_FailedWrite_IsSavedByTheNextSave)
    {
        InMemoryFileSystem  fs;
        Instance            instance;
        std::wstring        path = instance.store.GetUserPrefsFilePath();


        Seed  (fs);
        Start (instance, fs);
        instance.prefs.activeTheme = "DarkModern";

        AssertSucceeded (fs.SetReadOnlyAttribute (path, true));
        AssertFailed    (instance.store.SaveAll (instance.prefs, fs));
        AssertSucceeded (fs.SetReadOnlyAttribute (path, false));
        AssertSucceeded (instance.store.SaveAll (instance.prefs, fs));

        Assert::AreEqual (std::string ("DarkModern"), ReadSaved (fs).activeTheme);
    }


    TEST_METHOD (SaveAll_WindowPlacements_MergeByMonitorsAndStayWhole)
    {
        InMemoryFileSystem  fs;
        Instance            first;
        Instance            second;
        GlobalUserPrefs     saved;


        Seed  (fs);
        Start (first, fs);
        Start (second, fs);

        first.prefs.window.placements["A"]  = { 100, 20, 800, 600, false };
        second.prefs.window.placements["A"] = { 10, 20, 1000, 750, false };
        second.prefs.window.placements["B"] = { 31, 41, 901, 701, true };

        AssertSucceeded (second.store.SaveAll (second.prefs, fs));
        AssertSucceeded (first.store.SaveAll  (first.prefs, fs));

        saved = ReadSaved (fs);
        Assert::AreEqual (100, saved.window.placements["A"].x);
        Assert::AreEqual (800, saved.window.placements["A"].w, L"the position and the size come from one instance");
        Assert::AreEqual (901, saved.window.placements["B"].w);
        Assert::IsTrue   (saved.window.placements["B"].maximized);
    }


    TEST_METHOD (SaveAll_RecentDisksAndTheirTimes_ComeFromOneInstance)
    {
        InMemoryFileSystem  fs;
        Instance            first;
        Instance            second;
        GlobalUserPrefs     saved;


        Seed  (fs);
        Start (first, fs);
        Start (second, fs);

        second.prefs.recentDisks        = { "C:\\New.dsk", "C:\\Old.dsk" };
        second.prefs.recentDiskLoadedAt = { 5, 1 };
        first.prefs.recentDiskLoadedAt  = { 9 };

        AssertSucceeded (second.store.SaveAll (second.prefs, fs));
        AssertSucceeded (first.store.SaveAll  (first.prefs, fs));

        saved = ReadSaved (fs);
        Assert::AreEqual (size_t (1), saved.recentDisks.size());
        Assert::AreEqual (size_t (1), saved.recentDiskLoadedAt.size());
    }


    TEST_METHOD (SaveAll_RemovedEntry_IsRemovedAndOthersStay)
    {
        InMemoryFileSystem  fs;
        Instance            first;
        Instance            second;
        GlobalUserPrefs     saved;


        Seed  (fs);
        Start (first, fs);
        Start (second, fs);

        second.prefs.monitorTilt["Other"] = 0.25f;
        first.prefs.monitorTilt.clear();

        AssertSucceeded (second.store.SaveAll (second.prefs, fs));
        AssertSucceeded (first.store.SaveAll  (first.prefs, fs));

        saved = ReadSaved (fs);
        Assert::IsFalse (saved.monitorTilt.contains ("Tube"));
        Assert::IsTrue  (saved.monitorTilt.contains ("Other"));
    }


    TEST_METHOD (SaveDelta_InstancesOnDifferentMachines_BothSurvive)
    {
        InMemoryFileSystem  fs;
        Instance            first;
        Instance            second;


        Seed  (fs);
        Start (first, fs);
        SaveMachineString (first, fs, "Apple2e",    "speedMode", "Double");
        SaveMachineString (first, fs, "Apple2plus", "speedMode", "Double");
        Start (second, fs);

        SaveMachineString (second, fs, "Apple2plus", "speedMode", "Maximum");
        SaveMachineString (first,  fs, "Apple2e",    "speedMode", "Maximum");

        Assert::AreEqual (std::string ("Maximum"), ReadMachineString (fs, "Apple2e",    "speedMode"));
        Assert::AreEqual (std::string ("Maximum"), ReadMachineString (fs, "Apple2plus", "speedMode"));
    }


    TEST_METHOD (SaveDelta_InstancesOnOneMachine_MergeByKey)
    {
        InMemoryFileSystem  fs;
        Instance            first;
        Instance            second;


        Seed  (fs);
        Start (first, fs);
        SaveMachineString (first, fs, "Apple2e", "speedMode", "Double");
        Start (second, fs);

        SaveMachineString (second, fs, "Apple2e", "colorMode", "green");
        SaveMachineString (first,  fs, "Apple2e", "speedMode", "Maximum");

        Assert::AreEqual (std::string ("Maximum"), ReadMachineString (fs, "Apple2e", "speedMode"));
        Assert::AreEqual (std::string ("green"),   ReadMachineString (fs, "Apple2e", "colorMode"));
    }


    // Load migrates a delta without a version stamp as one from before
    // versioning.
    TEST_METHOD (SaveDelta_AfterAnotherInstanceResetTheMachine_HasAVersionStamp)
    {
        InMemoryFileSystem  fs;
        Instance            first;
        Instance            second;
        JsonValue           root;
        const JsonValue   * machines = nullptr;
        const JsonValue   * machine  = nullptr;
        int                 version  = 0;


        Seed  (fs);
        Start (first, fs);
        SaveMachineString (first, fs, "Apple2e", "speedMode", "Double");
        Start (second, fs);

        AssertSucceeded (second.store.Reset ("Apple2e", fs));
        SaveMachineString (first, fs, "Apple2e", "colorMode", "green");

        root = ParseOrFail (fs.PeekContent (first.store.GetUserPrefsFilePath()));
        Assert::IsTrue (root.HasObject ("machines", machines));
        Assert::IsTrue (machines->HasObject ("Apple2e", machine));
        AssertSucceeded (machine->GetInt ("$cassoMachineVersion", version));
        Assert::AreEqual (1, version);

        Assert::AreEqual (std::string ("green"),     ReadMachineString (fs, "Apple2e", "colorMode"));
        Assert::AreEqual (std::string ("Authentic"), ReadMachineString (fs, "Apple2e", "speedMode"), L"the reset value stays reset");
    }


    TEST_METHOD (SaveDelta_DoesNotWriteAnOldUpdateRecord)
    {
        InMemoryFileSystem  fs;
        Instance            first;
        Instance            second;


        Seed  (fs);
        Start (first, fs);
        first.prefs.latestKnownVersion = "1.30.0";
        AssertSucceeded (first.store.SaveUpdateFields (first.prefs, fs));

        Start (second, fs);
        second.prefs.latestKnownVersion = "1.31.0";
        AssertSucceeded (second.store.SaveUpdateFields (second.prefs, fs));

        SaveMachineString (first, fs, "Apple2e", "speedMode", "Double");

        Assert::AreEqual (std::string ("1.31.0"), ReadSaved (fs).latestKnownVersion);
    }


    TEST_METHOD (EverySave_ReadsAndWritesUnderTheLock)
    {
        LockCheckingFileSystem  fs;
        Instance                instance;
        GlobalUserPrefs         loaded;


        Seed  (fs);
        Start (instance, fs);
        loaded           = instance.prefs;
        fs.writeCount    = 0;
        fs.unlockedCount = 0;

        instance.prefs.activeTheme = "DarkModern";
        AssertSucceeded (instance.store.SaveAll (instance.prefs, fs));

        instance.prefs.latestKnownVersion = "1.31.0";
        AssertSucceeded (instance.store.SaveUpdateFields (instance.prefs, fs));

        SaveMachineString (instance, fs, "Apple2e", "speedMode", "Double");
        AssertSucceeded (instance.store.Reset ("Apple2e", fs));

        instance.prefs.romRefreshConsent = "decline";
        AssertSucceeded (instance.prefs.SaveChanges (kpszBaseDir, fs, loaded));

        Assert::AreEqual (5, fs.writeCount);
        Assert::AreEqual (0, fs.unlockedCount);
    }


    TEST_METHOD (SaveChanges_WritesOnlyTheFieldsThatDiffer)
    {
        LockCheckingFileSystem  fs;
        Instance                other;
        GlobalUserPrefs         prefs;
        GlobalUserPrefs         loaded;


        Seed (fs);
        AssertSucceeded (prefs.Load (kpszBaseDir, fs));
        loaded = prefs;

        Start (other, fs);
        other.prefs.activeTheme = "DarkModern";
        AssertSucceeded (other.store.SaveAll (other.prefs, fs));

        fs.writeCount = 0;
        AssertSucceeded (prefs.SaveChanges (kpszBaseDir, fs, loaded));
        Assert::AreEqual (0, fs.writeCount, L"nothing differs");

        prefs.audioDownloadConsent = "allow";
        AssertSucceeded (prefs.SaveChanges (kpszBaseDir, fs, loaded));

        Assert::AreEqual (std::string ("allow"),      ReadSaved (fs).audioDownloadConsent);
        Assert::AreEqual (std::string ("DarkModern"), ReadSaved (fs).activeTheme);
    }
};
