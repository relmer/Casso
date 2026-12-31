#include "Pch.h"

#include "InMemoryFileSystem.h"

#include "Config/UserConfigStore.h"
#include "Core/MachineConfig.h"

#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "HResultAssert.h"
#include "Config/GlobalUserPrefs.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStoreTests
//
//  The per-machine delta store: merging user edits over shipped defaults,
//  version migration, and the legacy-file upgrade.
//
//  The DELTA model is what these pin. A user who changed one slot must keep
//  receiving every other improvement when the machine definition ships updated
//  -- so the tests assert that an untouched key follows the new default while
//  an edited one holds.
//
//  Save preservation is covered specifically: the cache is populated lazily,
//  one machine at a time, so a save fired before some machine was ever loaded
//  must not drop it from the file. That failure silently deletes settings for
//  machines the session never opened.
//
//  The legacy migration is asserted to be IDEMPOTENT and write-before-delete,
//  so an interrupted upgrade leaves both copies and simply migrates again
//  rather than losing anything.
//
//  Driven against an in-memory filesystem, so nothing touches disk.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (UserConfigStoreTests)
{
public:

    // Fails a read or a delete on demand. InMemoryFileSystem cannot fail a
    // read of a file that is present, and both halves of the preserve step --
    // "no bytes to copy" and "the copy landed but the original stayed" -- are
    // reachable only through a double that can.
    class FaultyFileSystem : public InMemoryFileSystem
    {
    public:
        bool          fFailRead = false;

        // The ONE path whose delete fails. A blanket switch would fail the
        // cleanup delete too, which is a different file and would hide whether
        // the cleanup happened at all.
        std::wstring  blockedDeletePath;

        HRESULT ReadAllText (const std::wstring & path,
                             std::string        & outContent) override
        {
            if (fFailRead)
            {
                outContent.clear();
                return E_ACCESSDENIED;
            }

            return InMemoryFileSystem::ReadAllText (path, outContent);
        }

        HRESULT Delete (const std::wstring & path) override
        {
            if (!blockedDeletePath.empty() && path == blockedDeletePath)
            {
                return E_ACCESSDENIED;
            }

            return InMemoryFileSystem::Delete (path);
        }
    };


    // Blocks the next write after Arm() at a gate until Release(), so a test
    // can start a second save while the first is partway through its write.
    class GatedFileSystem : public InMemoryFileSystem
    {
    public:
        void  Arm()
        {
            std::lock_guard<std::mutex>  guard (m_gateLock);

            m_isArmed    = true;
            m_isBlocked  = false;
            m_isReleased = false;
        }

        // Returns whether a write blocked at the gate within `timeout`.
        bool  WaitUntilBlocked (std::chrono::milliseconds timeout)
        {
            std::unique_lock<std::mutex>  guard (m_gateLock);

            return m_gateChanged.wait_for (guard, timeout, [this] { return m_isBlocked; });
        }

        void  Release()
        {
            {
                std::lock_guard<std::mutex>  guard (m_gateLock);

                m_isReleased = true;
            }

            m_gateChanged.notify_all();
        }

        HRESULT WriteAllText (const std::wstring & path,
                              const std::string  & content) override
        {
            {
                std::unique_lock<std::mutex>  guard (m_gateLock);

                if (m_isArmed)
                {
                    m_isArmed   = false;
                    m_isBlocked = true;
                    m_gateChanged.notify_all();
                    m_gateChanged.wait (guard, [this] { return m_isReleased; });
                }
            }

            return InMemoryFileSystem::WriteAllText (path, content);
        }

    private:
        std::mutex               m_gateLock;
        std::condition_variable  m_gateChanged;
        bool                     m_isArmed    = false;
        bool                     m_isBlocked  = false;
        bool                     m_isReleased = false;
    };


    // A fixed clock so the preserved copy's filename is deterministic.
    // 1756500000 is 2025-08-29 in local time on the build machine; the tests
    // below assert the shape of the name rather than its digits, so the exact
    // rendering does not matter.
    static constexpr time_t  kFixedStamp = 1756500000;


    // A prefs file carrying a global section worth losing: two non-default
    // values plus a key no build knows about. The machine entry is stamped
    // version 1 so a version-2 default triggers migration.
    static constexpr const char *  kpszSeededPrefs =
        "{"
            "\"global\":{"
                "\"$cassoGlobalPrefsVersion\":1,"
                "\"activeTheme\":\"Retro Terminal\","
                "\"showFrameRate\":true,"
                "\"futureKey\":\"keep\""
            "},"
            "\"machines\":{"
                "\"Apple2e\":{\"$cassoMachineVersion\":1,\"speedMode\":\"Maximum\"}"
            "}"
        "}";

    // Two machines plus a global section. Reset must take exactly one of the
    // machines out of the written file and leave everything else standing.
    static constexpr const char *  kpszTwoMachinePrefs =
        "{"
            "\"global\":{"
                "\"$cassoGlobalPrefsVersion\":1,"
                "\"activeTheme\":\"Retro Terminal\","
                "\"futureKey\":\"keep\""
            "},"
            "\"machines\":{"
                "\"Apple2e\":{\"$cassoMachineVersion\":1,\"speedMode\":\"Maximum\"},"
                "\"Apple2plus\":{\"$cassoMachineVersion\":1,\"colorMode\":\"green\"}"
            "}"
        "}";


    // Helper: parse a JSON literal into a JsonValue, asserting success.
    static JsonValue ParseOrFail (const char * text)
    {
        JsonValue        v;
        JsonParseError   err;
        HRESULT          hr = JsonParser::Parse (text, v, err);
        AssertSucceeded (hr);
        return v;
    }


    static JsonValue ReadMachineOrFail (
        InMemoryFileSystem  & fs,
        UserConfigStore     & store,
        const std::string   & machineName)
    {
        std::string        text;
        JsonValue          root;
        JsonParseError     err;
        const JsonValue  * machines = nullptr;
        const JsonValue  * machine  = nullptr;
        HRESULT            hr       = S_OK;
        JsonValue          found;


        hr = fs.ReadAllText (store.GetUserFilePath (machineName), text);
        AssertSucceeded (hr);

        hr = JsonParser::Parse (text, root, err);
        AssertSucceeded (hr);

        // Two shapes are accepted: the multi-machine file keyed under
        // "machines", and the bare single-machine object the older tests
        // write. A "machines" wrapper that does not actually hold this machine
        // is a broken fixture, not the bare shape, so it fails rather than
        // falling back to root.
        found = root;

        if (root.HasObject ("machines", machines))
        {
            hr = machines->GetObject (machineName, machine);
            AssertSucceeded (hr);

            if (machine == nullptr)
            {
                Assert::Fail (L"missing machine entry");
            }
            else
            {
                found = *machine;
            }
        }

        return found;
    }


    static std::string MachineTextOrFail (
        InMemoryFileSystem  & fs,
        UserConfigStore     & store,
        const std::string   & machineName)
    {
        JsonValue            machine = ReadMachineOrFail (fs, store, machineName);
        JsonWriter::Options  opts;
        std::string          text;
        HRESULT              hr      = S_OK;


        opts.fPretty = true;
        hr = JsonWriter::Write (machine, opts, text);
        AssertSucceeded (hr);
        return text;
    }


    // The prefs file's "global" object, pretty-printed, so a test can compare
    // the section before and after a save.
    static std::string GlobalTextOrFail (
        InMemoryFileSystem  & fs,
        UserConfigStore     & store)
    {
        std::string          text;
        JsonValue            root;
        JsonParseError       err;
        JsonWriter::Options  opts;
        std::string          out;
        const JsonValue    * global = nullptr;
        HRESULT              hr     = S_OK;


        hr = fs.ReadAllText (store.GetUserPrefsFilePath(), text);
        AssertSucceeded (hr);

        hr = JsonParser::Parse (text, root, err);
        AssertSucceeded (hr);

        global = FindObjectValueForTest (root, "global");

        if (global == nullptr)
        {
            Assert::Fail (L"missing global section");
        }
        else
        {
            opts.fPretty = true;
            hr = JsonWriter::Write (*global, opts, out);
            AssertSucceeded (hr);
        }

        return out;
    }


    // Whether the prefs file still carries an entry for this machine. Reset's
    // assertions are about ABSENCE, which ReadMachineOrFail cannot express --
    // it fails the test when the entry is missing.
    static bool HasMachineOnDisk (
        InMemoryFileSystem  & fs,
        UserConfigStore     & store,
        const std::string   & machineName)
    {
        std::string        text;
        JsonValue          root;
        JsonParseError     err;
        const JsonValue  * machines = nullptr;
        HRESULT            hr       = S_OK;
        bool               present  = false;


        hr = fs.ReadAllText (store.GetUserPrefsFilePath(), text);
        AssertSucceeded (hr);

        hr = JsonParser::Parse (text, root, err);
        AssertSucceeded (hr);

        machines = FindObjectValueForTest (root, "machines");

        if (machines != nullptr)
        {
            present = (FindObjectValueForTest (*machines, machineName) != nullptr);
        }

        return present;
    }


    static const JsonValue * FindObjectValueForTest (
        const JsonValue   & obj,
        const std::string & key)
    {
        const JsonValue *  found = nullptr;

        // Anything that is not an object has no keys at all, so it answers the
        // same way a missing key does.
        if (obj.GetType() == JsonType::Object)
        {
            const auto &  entries = obj.GetObjectEntries();

            for (auto it = entries.begin(); found == nullptr && it != entries.end(); ++it)
            {
                if (it->first == key)
                {
                    found = &it->second;
                }
            }
        }

        return found;
    }


    static std::wstring WidenForTest (const std::string & narrow)
    {
        std::wstring  out;


        out.reserve (narrow.size());
        for (char c : narrow)
        {
            out.push_back ((wchar_t) (unsigned char) c);
        }

        return out;
    }


    static std::wstring LegacyGlobalPathForTest (const std::wstring & baseDir)
    {
        return baseDir + L"\\" + std::wstring (L"Global") + L"User" + L"Prefs" + L".json";
    }


    static std::wstring LegacyMachinePathForTest (
        const std::wstring & baseDir,
        const std::string  & machineName)
    {
        return baseDir + L"\\" + WidenForTest (machineName) + std::wstring (L"_") + L"user" + L".json";
    }


    // Merge / Diff pure-logic tests

    TEST_METHOD (Merge_Empty_User_Returns_Default)
    {
        JsonValue  m;



        JsonValue   d = ParseOrFail ("{\"a\":1,\"b\":2}");
        JsonValue   u = ParseOrFail ("{}");
        m = UserConfigStore::MergeJson (d, u);

        Assert::IsTrue (UserConfigStore::AreJsonEqual (d, m));
    }


    //  A DEFAULT THAT GAINS A CARD IN SLOT 7 GIVES IT TO A USER WHO LEFT SLOT
    //  7 ALONE, and leaves a user's own card in slot 7 as it was.
    TEST_METHOD (Merge_NewDefaultCard_KeepsTheUsersCardInThatSlot)
    {
        JsonValue          d       = ParseOrFail (R"({"slots":[{"slot":6,"device":"disk-ii"},{"slot":7,"device":"apple-scsi-card","rom":"341-0437-A.rom"}]})");
        JsonValue          mine    = ParseOrFail (R"({"slots":[{"slot":7,"device":"super-serial-card","firmware":"SSC.rom","enabled":true}]})");
        JsonValue          none    = ParseOrFail (R"({"slots":[{"slot":6,"device":"disk-ii","enabled":true}]})");
        JsonValue          kept    = UserConfigStore::MergeJson (d, mine);
        JsonValue          gained  = UserConfigStore::MergeJson (d, none);
        const JsonValue  * slots   = nullptr;
        std::string        device;
        int                slot    = 0;
        bool               hasScsi = false;
        bool               hasSsc  = false;



        AssertSucceeded (kept.GetArray ("slots", slots), L"slots");

        for (size_t i = 0; i < slots->GetArraySize(); i++)
        {
            AssertSucceeded (slots->GetArrayElement (i).GetString ("device", device), L"device");
            AssertSucceeded (slots->GetArrayElement (i).GetInt ("slot", slot), L"slot");
            hasScsi = hasScsi || device == "apple-scsi-card";
            hasSsc  = hasSsc  || (device == "super-serial-card" && slot == 7);
        }

        Assert::IsTrue  (hasSsc,  L"the user's card stays in slot 7");
        Assert::IsFalse (hasScsi, L"the default's card does not replace it");

        AssertSucceeded (gained.GetArray ("slots", slots), L"slots");
        AssertSucceeded (slots->GetArrayElement (1).GetString ("device", device), L"device");
        Assert::AreEqual (std::string ("apple-scsi-card"), device, L"a user who left slot 7 alone gains the card");
    }


    TEST_METHOD (Merge_User_Scalar_Overrides_Default)
    {
        JsonValue  m;



        JsonValue   d = ParseOrFail ("{\"a\":1,\"b\":2}");
        JsonValue   u = ParseOrFail ("{\"a\":99}");
        m = UserConfigStore::MergeJson (d, u);

        Assert::IsTrue (UserConfigStore::AreJsonEqual (ParseOrFail ("{\"a\":99,\"b\":2}"), m));
    }


    TEST_METHOD (Merge_Deep_Object_Merges)
    {
        JsonValue  m;



        JsonValue   d = ParseOrFail ("{\"crt\":{\"brightness\":1.0,\"bloom\":{\"enabled\":false}}}");
        JsonValue   u = ParseOrFail ("{\"crt\":{\"bloom\":{\"enabled\":true}}}");
        m = UserConfigStore::MergeJson (d, u);

        Assert::IsTrue (UserConfigStore::AreJsonEqual (ParseOrFail ("{\"crt\":{\"brightness\":1.0,\"bloom\":{\"enabled\":true}}}"), m));
    }


    TEST_METHOD (Merge_Array_Replaces_Wholesale)
    {
        JsonValue  m;



        JsonValue   d = ParseOrFail ("{\"arr\":[1,2,3]}");
        JsonValue   u = ParseOrFail ("{\"arr\":[9]}");
        m = UserConfigStore::MergeJson (d, u);

        Assert::IsTrue (UserConfigStore::AreJsonEqual (ParseOrFail ("{\"arr\":[9]}"), m));
    }


    //  A //c with a saved connector change is as the user saved it: the
    //  stock printer on port 1 is not put back.
    TEST_METHOD (Merge_SavedPorts_OverrideTheStockPrinter)
    {
        JsonValue  d = ParseOrFail (R"JSON({ "ports": [ { "name": "disk",    "device": "" },
                                                        { "name": "serial1", "device": "imagewriter" },
                                                        { "name": "serial2", "device": "" } ] })JSON");
        JsonValue  u = ParseOrFail (R"JSON({ "ports": [ { "name": "disk",    "device": "" },
                                                        { "name": "serial1", "device": "" },
                                                        { "name": "serial2", "device": "modem" } ] })JSON");
        JsonValue  none;
        JsonValue  m;



        m = UserConfigStore::MergeJson (d, u);
        Assert::IsTrue (UserConfigStore::AreJsonEqual (u, m), L"the saved ports are used whole");

        none = ParseOrFail ("{}");
        m    = UserConfigStore::MergeJson (d, none);
        Assert::IsTrue (UserConfigStore::AreJsonEqual (d, m), L"with no saved change, port 1 has the printer");
    }


    TEST_METHOD (Merge_UserOnly_Key_Preserved)    {
        JsonValue  m;



        JsonValue   d = ParseOrFail ("{\"a\":1}");
        JsonValue   u = ParseOrFail ("{\"lastMountedImages\":{\"6\":{\"0\":\"/img.dsk\"}}}");
        m = UserConfigStore::MergeJson (d, u);

        Assert::IsTrue (UserConfigStore::AreJsonEqual (ParseOrFail ("{\"a\":1,\"lastMountedImages\":{\"6\":{\"0\":\"/img.dsk\"}}}"), m));
    }


    TEST_METHOD (Diff_NoOp_Returns_Object_With_Just_Version)
    {
        JsonValue  c;
        JsonValue  diff;



        JsonValue   d = ParseOrFail ("{\"$cassoMachineVersion\":1,\"a\":1,\"b\":2}");
        c = d; // identical
        diff = UserConfigStore::DiffJson (c, d);

        Assert::IsTrue (diff.GetType() == JsonType::Object);
        Assert::AreEqual (size_t (1), diff.GetObjectEntries().size());
        Assert::AreEqual (string ("$cassoMachineVersion"), diff.GetObjectEntries()[0].first);
    }


    TEST_METHOD (Diff_Only_Differing_Keys)
    {
        JsonValue  diff;



        JsonValue   d = ParseOrFail ("{\"$cassoMachineVersion\":1,\"a\":1,\"b\":2,\"c\":3}");
        JsonValue   c = ParseOrFail ("{\"$cassoMachineVersion\":1,\"a\":1,\"b\":99,\"c\":3}");
        diff = UserConfigStore::DiffJson (c, d);

        // Expect $cassoMachineVersion + b only.
        Assert::AreEqual (size_t (2), diff.GetObjectEntries().size());
    }


    //  The Super Serial Card's switches and its connector, with the file on
    //  it, are saved as a difference from the shipped slot and read back.
    TEST_METHOD (Diff_And_Merge_Keep_A_Serial_Cards_Switches_And_Connector)
    {
        JsonValue          d        = ParseOrFail (R"({"slots":[{"slot":2,"device":"super-serial-card","firmware":"SSC.rom","enabled":false}]})");
        JsonValue          c        = ParseOrFail (R"({"slots":[{"slot":2,"device":"super-serial-card","firmware":"SSC.rom","enabled":true,)"
                                                   R"("ports":[{"device":"serial-file-out","path":"C:\\out.txt"}],)"
                                                   R"("switches":{"sw1":"off off off on off on on","sw2":"on on on on off off off"}}]})");
        JsonValue          diff     = UserConfigStore::DiffJson (c, d);
        JsonValue          merged   = UserConfigStore::MergeJson (d, diff);
        const JsonValue  * slots    = nullptr;
        const JsonValue  * ports    = nullptr;
        const JsonValue  * switches = nullptr;
        const JsonValue  * expected = nullptr;
        HRESULT            hr       = S_OK;



        hr = merged.GetArray ("slots", slots);
        AssertSucceeded (hr, L"slots");
        Assert::AreEqual (size_t (1), slots->GetArraySize());

        hr = slots->GetArrayElement (0).GetArray ("ports", ports);
        AssertSucceeded (hr, L"the connector is read back");

        hr = c.GetObjectEntries()[0].second.GetArrayElement (0).GetArray ("ports", expected);
        AssertSucceeded (hr, L"fixture");
        Assert::IsTrue (UserConfigStore::AreJsonEqual (*ports, *expected), L"with its file");

        hr = slots->GetArrayElement (0).GetObject ("switches", switches);
        AssertSucceeded (hr, L"the switches are read back");
    }

    TEST_METHOD (Diff_Deep_Object_Only_Inner_Diff)
    {
        JsonValue  diff;



        JsonValue   d = ParseOrFail ("{\"crt\":{\"brightness\":1.0,\"bloomEnabled\":false}}");
        JsonValue   c = ParseOrFail ("{\"crt\":{\"brightness\":1.0,\"bloomEnabled\":true}}");
        diff = UserConfigStore::DiffJson (c, d);

        // The crt sub-object should appear with only bloomEnabled inside.
        Assert::AreEqual (size_t (1), diff.GetObjectEntries().size());
        Assert::AreEqual (string ("crt"), diff.GetObjectEntries()[0].first);

        const JsonValue & crtDiff = diff.GetObjectEntries()[0].second;
        Assert::IsTrue (crtDiff.GetType() == JsonType::Object);
        Assert::AreEqual (size_t (1), crtDiff.GetObjectEntries().size());
        Assert::AreEqual (string ("bloomEnabled"), crtDiff.GetObjectEntries()[0].first);
    }


    // Full Load / SaveDelta / Reset round-trips

    TEST_METHOD (Load_NoUserFile_ReturnsDefault)
    {
        InMemoryFileSystem  fs;
        JsonValue           merged;
        HRESULT             hr;
        UserConfigStore     store (L"C:\\Casso\\User");
        JsonValue           defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"a\":1}");

        hr = store.Load ("Apple2e", defaultJson, fs, merged);
        AssertSucceeded (hr);
        Assert::IsTrue (UserConfigStore::AreJsonEqual (defaultJson, merged));
    }


    TEST_METHOD (Load_WithPartialUserFile_MergesCorrectly)
    {
        InMemoryFileSystem  fs;
        JsonValue           merged;
        HRESULT             hr;
        UserConfigStore     store (L"C:\\Casso\\User");
        JsonValue           defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Authentic\",\"a\":1}");

        hr = fs.WriteAllText (store.GetUserFilePath ("Apple2e"),
                              "{\"$cassoMachineVersion\":1,\"speedMode\":\"Maximum\"}");
        AssertSucceeded (hr);

        hr = store.Load ("Apple2e", defaultJson, fs, merged);
        AssertSucceeded (hr);

        JsonValue  expected = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Maximum\",\"a\":1}");
        Assert::IsTrue (UserConfigStore::AreJsonEqual (expected, merged));
    }


    TEST_METHOD (SaveDelta_WritesOnlyDifferences)
    {
        InMemoryFileSystem    fs;
        HRESULT               hr;
        std::string           text;
        JsonValue             parsed;
        JsonParseError        err;
        UserConfigStore       store (L"C:\\Casso\\User");
        JsonValue             defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Authentic\",\"a\":1}");
        JsonValue             current     = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Double\",\"a\":1}");

        hr = store.SaveDelta ("Apple2e", current, defaultJson, fs);
        AssertSucceeded (hr);

        text = MachineTextOrFail (fs, store, "Apple2e");
        Assert::IsFalse (text.empty());

        hr = JsonParser::Parse (text, parsed, err);
        AssertSucceeded (hr);

        // Should contain exactly $cassoMachineVersion + speedMode.
        Assert::AreEqual (size_t (2), parsed.GetObjectEntries().size());
    }


    TEST_METHOD (SaveDelta_Noop_StillWritesVersionStamp)
    {
        InMemoryFileSystem  fs;
        HRESULT             hr;
        JsonValue           parsed;
        JsonParseError      err;
        std::string         text;
        UserConfigStore     store (L"C:\\Casso\\User");
        JsonValue           defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"a\":1}");

        hr = store.SaveDelta ("Apple2e", defaultJson, defaultJson, fs);
        AssertSucceeded (hr);

        text = MachineTextOrFail (fs, store, "Apple2e");
        hr   = JsonParser::Parse (text, parsed, err);
        AssertSucceeded (hr);
        Assert::AreEqual (size_t (1), parsed.GetObjectEntries().size());
        Assert::AreEqual (string ("$cassoMachineVersion"), parsed.GetObjectEntries()[0].first);
    }


    TEST_METHOD (Reset_Deletes_UserFile)
    {
        InMemoryFileSystem  fs;
        HRESULT             hr;
        UserConfigStore     store (L"C:\\Casso\\User");

        hr = fs.WriteAllText (store.GetUserFilePath ("Apple2e"),
                              "{\"$cassoMachineVersion\":1}");
        AssertSucceeded (hr);
        Assert::IsTrue (fs.Exists (store.GetUserFilePath ("Apple2e")));

        hr = store.Reset ("Apple2e", fs);
        AssertSucceeded (hr);
        Assert::IsTrue (fs.Exists (store.GetUserFilePath ("Apple2e")));
        Assert::IsTrue (fs.PeekContent (store.GetUserFilePath ("Apple2e")).find ("Apple2e") == std::string::npos);
    }


    TEST_METHOD (Reset_Idempotent_When_File_Missing)
    {
        InMemoryFileSystem  fs;
        HRESULT             hr;
        UserConfigStore     store (L"C:\\Casso\\User");

        hr = store.Reset ("Apple2e", fs);
        AssertSucceeded (hr);
    }


    TEST_METHOD (Load_LegacyVersionKey_TriggersMigration_WritesBack)
    {
        InMemoryFileSystem  fs;
        JsonValue           merged;
        HRESULT             hr;
        std::string         afterLoad;
        UserConfigStore     store (L"C:\\Casso\\User");
        JsonValue           defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":2,\"a\":1}");
        std::string         original    = "{\"$cassoDefault\":1,\"a\":1}";

        hr = fs.WriteAllText (store.GetUserFilePath ("Apple2e"), original);
        AssertSucceeded (hr);

        hr = store.Load ("Apple2e", defaultJson, fs, merged);
        AssertSucceeded (hr);

        afterLoad = MachineTextOrFail (fs, store, "Apple2e");
        // After migration the legacy key should be gone.
        Assert::IsTrue (afterLoad.find ("$cassoDefault") == std::string::npos);
        Assert::IsTrue (afterLoad.find ("$cassoMachineVersion") != std::string::npos);
    }


    TEST_METHOD (Load_BothVersionKeys_CanonicalizesToMachineVersionOnly)
    {
        InMemoryFileSystem  fs;
        JsonValue           merged;
        HRESULT             hr;
        std::string         afterLoad;
        UserConfigStore     store (L"C:\\Casso\\User");
        JsonValue           defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":9,\"a\":1}");
        std::string         original = "{\"$cassoMachineVersion\":9,\"$cassoDefault\":4,\"a\":1}";

        hr = fs.WriteAllText (store.GetUserFilePath ("Apple2e"), original);
        AssertSucceeded (hr);

        hr = store.Load ("Apple2e", defaultJson, fs, merged);
        AssertSucceeded (hr);

        afterLoad = MachineTextOrFail (fs, store, "Apple2e");
        Assert::IsTrue (afterLoad.find ("$cassoDefault") == std::string::npos);
        Assert::IsTrue (afterLoad.find ("\"$cassoMachineVersion\": 9") != std::string::npos);
    }


    TEST_METHOD (Load_ThreeConsecutiveUpgrades_PreservesOverridesAndAdvancesStamp)
    {
        InMemoryFileSystem  fs;
        JsonValue           merged;
        HRESULT             hr;
        std::string         text;
        UserConfigStore     store (L"C:\\Casso\\User");
        JsonValue           d2 = ParseOrFail ("{\"$cassoMachineVersion\":2,\"newV2\":true,\"$cassoUiPrefs\":{\"speedMode\":\"authentic\"}}");
        JsonValue           d3 = ParseOrFail ("{\"$cassoMachineVersion\":3,\"newV2\":true,\"newV3\":true,\"$cassoUiPrefs\":{\"speedMode\":\"authentic\"}}");
        JsonValue           d4 = ParseOrFail ("{\"$cassoMachineVersion\":4,\"newV2\":true,\"newV3\":true,\"newV4\":true,\"$cassoUiPrefs\":{\"speedMode\":\"authentic\"}}");

        hr = fs.WriteAllText (store.GetUserFilePath ("Apple2e"),
                              "{\"$cassoDefault\":1,\"$cassoUiPrefs\":{\"speedMode\":\"maximum\"}}");
        AssertSucceeded (hr);

        hr = store.Load ("Apple2e", d2, fs, merged);
        AssertSucceeded (hr);
        text = MachineTextOrFail (fs, store, "Apple2e");
        Assert::IsTrue (text.find ("\"$cassoMachineVersion\": 2") != std::string::npos);
        Assert::IsTrue (text.find ("$cassoDefault") == std::string::npos);
        Assert::IsTrue (text.find ("\"speedMode\": \"maximum\"") != std::string::npos);

        hr = store.Load ("Apple2e", d3, fs, merged);
        AssertSucceeded (hr);
        text = MachineTextOrFail (fs, store, "Apple2e");
        Assert::IsTrue (text.find ("\"$cassoMachineVersion\": 3") != std::string::npos);
        Assert::IsTrue (text.find ("\"speedMode\": \"maximum\"") != std::string::npos);

        hr = store.Load ("Apple2e", d4, fs, merged);
        AssertSucceeded (hr);
        text = MachineTextOrFail (fs, store, "Apple2e");
        Assert::IsTrue (text.find ("\"$cassoMachineVersion\": 4") != std::string::npos);
        Assert::IsTrue (text.find ("\"speedMode\": \"maximum\"") != std::string::npos);
    }


    TEST_METHOD (Merge_HardwareEnableDelta_OverlaysDefaultArrays)
    {
        JsonValue  m;



        JsonValue d = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "internalDevices": [
                { "type": "keyboard", "capabilityFlag": "required", "enabled": true }
            ],
            "slots": [
                { "slot": 6, "device": "disk-ii", "enabled": true }
            ]
        })JSON");

        JsonValue u = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "internalDevices": [
                { "type": "keyboard", "enabled": false }
            ],
            "slots": [
                { "slot": 6, "enabled": false }
            ]
        })JSON");

        m = UserConfigStore::MergeJson (d, u);
        JsonValue expected = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "internalDevices": [
                { "type": "keyboard", "capabilityFlag": "required", "enabled": false }
            ],
            "slots": [
                { "slot": 6, "device": "disk-ii", "enabled": false }
            ]
        })JSON");

        Assert::IsTrue (UserConfigStore::AreJsonEqual (expected, m));
    }


    TEST_METHOD (Diff_HardwareEnableDelta_EmitsMinimalComponentShape)
    {
        const JsonValue  * internal = nullptr;
        const JsonValue  * slots    = nullptr;
        JsonValue          diff;



        JsonValue d = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "internalDevices": [
                { "type": "keyboard", "capabilityFlag": "required", "enabled": true }
            ],
            "slots": [
                { "slot": 6, "device": "disk-ii", "enabled": true }
            ]
        })JSON");

        JsonValue c = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "internalDevices": [
                { "type": "keyboard", "capabilityFlag": "required", "enabled": false }
            ],
            "slots": [
                { "slot": 6, "device": "disk-ii", "enabled": false }
            ]
        })JSON");

        diff = UserConfigStore::DiffJson (c, d);

        AssertSucceeded (diff.GetArray ("internalDevices", internal));
        AssertSucceeded (diff.GetArray ("slots", slots));
        Assert::AreEqual<size_t> (1u, internal->GetArraySize());
        Assert::AreEqual<size_t> (1u, slots->GetArraySize());
        const JsonValue & int0  = internal->GetArrayElement (0);
        const JsonValue & slot0 = slots->GetArrayElement (0);
        Assert::AreEqual<size_t> (2u, int0.GetObjectEntries().size());
        Assert::AreEqual<size_t> (2u, slot0.GetObjectEntries().size());
    }


    // Detaching the second Disk ][ drive changes a slot's `ports` and nothing
    // else, so a delta keyed on `enabled` alone wrote an empty user file and
    // the drive came back on the next load.
    TEST_METHOD (Diff_DetachedDrive_EmitsPortsWhenEnabledStillMatches)
    {
        const JsonValue  * slots = nullptr;
        const JsonValue  * ports = nullptr;
        JsonValue          diff;



        JsonValue d = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "slots": [
                { "slot": 6, "device": "disk-ii", "rom": "Disk2.rom", "enabled": true,
                  "ports": ["disk-ii-drive", "disk-ii-drive"] }
            ]
        })JSON");

        JsonValue c = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "slots": [
                { "slot": 6, "device": "disk-ii", "rom": "Disk2.rom", "enabled": true,
                  "ports": ["disk-ii-drive", ""] }
            ]
        })JSON");

        diff = UserConfigStore::DiffJson (c, d);

        AssertSucceeded (diff.GetArray ("slots", slots));
        Assert::AreEqual<size_t> (1u, slots->GetArraySize());

        const JsonValue & slot0 = slots->GetArrayElement (0);

        AssertSucceeded (slot0.GetArray ("ports", ports));
        Assert::AreEqual<size_t> (2u, ports->GetArraySize());
        Assert::AreEqual (std::string ("disk-ii-drive"), ports->GetArrayElement (0).GetString());
        Assert::AreEqual (std::string (""),              ports->GetArrayElement (1).GetString());
    }


    // A card's connector list survives the overlay that rebuilds each slot
    // from the default, while `device` and `rom` still come from the default.
    TEST_METHOD (Merge_DetachedDrive_OverridesDefaultPorts)
    {
        JsonValue  m;



        JsonValue d = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "slots": [
                { "slot": 6, "device": "disk-ii", "rom": "Disk2.rom", "enabled": true,
                  "ports": ["disk-ii-drive", "disk-ii-drive"] }
            ]
        })JSON");

        JsonValue u = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "slots": [
                { "slot": 6, "enabled": true, "ports": ["disk-ii-drive", ""] }
            ]
        })JSON");

        m = UserConfigStore::MergeJson (d, u);
        JsonValue expected = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "slots": [
                { "slot": 6, "device": "disk-ii", "rom": "Disk2.rom", "enabled": true,
                  "ports": ["disk-ii-drive", ""] }
            ]
        })JSON");

        Assert::IsTrue (UserConfigStore::AreJsonEqual (expected, m));
    }


    // The Uthernet II's settings are saved and come back over the shipped
    // entry, which has none.
    TEST_METHOD (NetworkSettingsSurviveSaveAndLoad)
    {
        const JsonValue  * slots   = nullptr;
        const JsonValue  * network = nullptr;
        JsonValue          diff;
        JsonValue          merged;



        JsonValue d = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "slots": [
                { "slot": 3, "device": "uthernet2", "capabilityFlag": "optional", "enabled": false }
            ]
        })JSON");

        JsonValue c = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "slots": [
                { "slot": 3, "device": "uthernet2", "capabilityFlag": "optional", "enabled": true,
                  "network": { "mac": "02:00:00:00:00:01", "lanAccess": false,
                               "portForwards": [ { "protocol": "tcp", "hostPort": 8080, "guestPort": 80 } ] } }
            ]
        })JSON");

        diff = UserConfigStore::DiffJson (c, d);

        AssertSucceeded (diff.GetArray ("slots", slots));
        Assert::AreEqual<size_t> (1u, slots->GetArraySize());
        Assert::IsTrue (slots->GetArrayElement (0).HasObject ("network", network));

        merged = UserConfigStore::MergeJson (d, diff);

        Assert::IsTrue (UserConfigStore::AreJsonEqual (c, merged));
    }


    // A card moved to a slot with no shipped entry is saved whole and
    // loads in its new slot only.
    TEST_METHOD (MovedCardSurvivesSaveAndLoad)
    {
        const JsonValue  * slots     = nullptr;
        JsonValue          diff;
        JsonValue          merged;
        size_t             i         = 0;
        int                cards     = 0;
        int                cardSlot  = 0;
        bool               enabled   = false;



        JsonValue d = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "slots": [
                { "slot": 3, "device": "uthernet2", "capabilityFlag": "optional", "enabled": false },
                { "slot": 6, "device": "disk-ii", "rom": "Disk2.rom" }
            ]
        })JSON");

        JsonValue c = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "slots": [
                { "slot": 4, "device": "uthernet2", "capabilityFlag": "optional", "enabled": true,
                  "network": { "mac": "02:00:00:00:00:01" } },
                { "slot": 6, "device": "disk-ii", "rom": "Disk2.rom" }
            ]
        })JSON");

        diff   = UserConfigStore::DiffJson (c, d);
        merged = UserConfigStore::MergeJson (d, diff);

        AssertSucceeded (merged.GetArray ("slots", slots));

        for (i = 0; i < slots->GetArraySize(); i++)
        {
            const JsonValue &  entry = slots->GetArrayElement (i);
            std::string        device;

            if (entry.HasString ("device", device) && device == "uthernet2")
            {
                cards++;
                Assert::IsTrue (entry.HasInt  ("slot",    cardSlot));
                Assert::IsTrue (entry.HasBool ("enabled", enabled));
            }
        }

        Assert::AreEqual (1, cards, L"the shipped slot-3 entry is replaced, not kept beside it");
        Assert::AreEqual (4, cardSlot);
        Assert::IsTrue (enabled);
    }


    //  The card in `slot` of a machine's document. Empty when the slot has no
    //  entry, or its card is turned off.
    static std::string GetEnabledCard (const JsonValue & machine, int slot)
    {
        const JsonValue  * slots       = nullptr;
        std::string        device;
        int                number      = 0;
        bool               isTurnedOff = false;
        bool               enabled     = true;



        AssertSucceeded (machine.GetArray ("slots", slots));

        for (size_t i = 0; i < slots->GetArraySize(); i++)
        {
            const JsonValue &  entry = slots->GetArrayElement (i);

            if (entry.HasInt ("slot", number) && number == slot)
            {
                Assert::IsTrue (device.empty(), L"a slot has one entry");
                Assert::IsTrue (entry.HasString ("device", device));

                isTurnedOff = entry.HasBool ("enabled", enabled) && !enabled;
            }
        }

        return isTurnedOff ? std::string() : device;
    }


    //  Saves `current` as changes to `shipped`, and loads them.
    static JsonValue SaveAndLoad (const JsonValue & shipped, const char * current)
    {
        return UserConfigStore::MergeJson (shipped, UserConfigStore::DiffJson (ParseOrFail (current), shipped));
    }


    static constexpr const char *  kTwoCards = R"JSON({
        "$cassoMachineVersion": 3,
        "slots": [
            { "slot": 4, "device": "mockingboard-c" },
            { "slot": 6, "device": "disk-ii", "rom": "Disk2.rom" }
        ]
    })JSON";


    TEST_METHOD (EmptiedSlot_IsEmptyAfterSaveAndLoad)
    {
        JsonValue  merged = SaveAndLoad (ParseOrFail (kTwoCards), R"JSON({
            "$cassoMachineVersion": 3,
            "slots": [ { "slot": 6, "device": "disk-ii", "rom": "Disk2.rom" } ]
        })JSON");



        Assert::AreEqual (std::string(),           GetEnabledCard (merged, 4));
        Assert::AreEqual (std::string ("disk-ii"), GetEnabledCard (merged, 6));
    }


    TEST_METHOD (EverySlotEmptied_IsEmptyAfterSaveAndLoad)
    {
        JsonValue  merged = SaveAndLoad (ParseOrFail (kTwoCards), R"JSON({ "$cassoMachineVersion": 3, "slots": [] })JSON");



        Assert::AreEqual (std::string(), GetEnabledCard (merged, 4));
        Assert::AreEqual (std::string(), GetEnabledCard (merged, 6));
    }


    //  The Disk II goes in the Mockingboard's slot, so slot 6 is empty.
    TEST_METHOD (CardMovedOverAShippedCard_IsInItsNewSlotOnly)
    {
        JsonValue  merged = SaveAndLoad (ParseOrFail (kTwoCards), R"JSON({
            "$cassoMachineVersion": 3,
            "slots": [ { "slot": 4, "device": "disk-ii", "rom": "Disk2.rom" } ]
        })JSON");



        Assert::AreEqual (std::string ("disk-ii"), GetEnabledCard (merged, 4));
        Assert::AreEqual (std::string(),           GetEnabledCard (merged, 6));
    }


    //  A second card of a shipped card's kind is not the shipped card moved.
    TEST_METHOD (SecondCardOfAShippedKind_IsBesideTheShippedOne)
    {
        JsonValue  merged = SaveAndLoad (ParseOrFail (kTwoCards), R"JSON({
            "$cassoMachineVersion": 3,
            "slots": [
                { "slot": 4, "device": "mockingboard-c" },
                { "slot": 5, "device": "mockingboard-c" },
                { "slot": 6, "device": "disk-ii", "rom": "Disk2.rom" }
            ]
        })JSON");



        Assert::AreEqual (std::string ("mockingboard-c"), GetEnabledCard (merged, 4));
        Assert::AreEqual (std::string ("mockingboard-c"), GetEnabledCard (merged, 5));
    }


    //  An emptied slot is saved in the form a turned-off card has, which
    //  every version loads.
    TEST_METHOD (EmptiedSlot_IsSavedAsTurnedOff)
    {
        JsonValue  diff = UserConfigStore::DiffJson (ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "slots": [ { "slot": 6, "device": "disk-ii", "rom": "Disk2.rom" } ]
        })JSON"), ParseOrFail (kTwoCards));

        JsonValue  expected = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "slots": [ { "slot": 4, "enabled": false } ]
        })JSON");



        Assert::IsTrue (UserConfigStore::AreJsonEqual (expected, diff));
    }


    //  Settings saved before emptied slots were written load the shipped card.
    TEST_METHOD (SettingsWithoutARecordOfAnEmptiedSlot_LoadTheShippedCard)
    {
        JsonValue  merged = UserConfigStore::MergeJson (ParseOrFail (kTwoCards), ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "slots": [ { "slot": 5, "device": "liron-card", "enabled": true } ]
        })JSON"));



        Assert::AreEqual (std::string ("mockingboard-c"), GetEnabledCard (merged, 4));
        Assert::AreEqual (std::string ("liron-card"),     GetEnabledCard (merged, 5));
        Assert::AreEqual (std::string ("disk-ii"),        GetEnabledCard (merged, 6));
    }


    // A user file that says nothing about connectors leaves the card
    // describing the two drives it shipped with.
    TEST_METHOD (Merge_SilentUserEntry_KeepsDefaultPorts)
    {
        JsonValue  m;



        JsonValue d = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "slots": [
                { "slot": 6, "device": "disk-ii", "enabled": true,
                  "ports": ["disk-ii-drive", "disk-ii-drive"] }
            ]
        })JSON");

        JsonValue u = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "slots": [
                { "slot": 6, "enabled": false }
            ]
        })JSON");

        m = UserConfigStore::MergeJson (d, u);
        JsonValue expected = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "slots": [
                { "slot": 6, "device": "disk-ii", "enabled": false,
                  "ports": ["disk-ii-drive", "disk-ii-drive"] }
            ]
        })JSON");

        Assert::IsTrue (UserConfigStore::AreJsonEqual (expected, m));
    }


    // The whole trip the settings dialog takes: stage a detach, write the
    // delta, load it back. What comes out is what the dialog will show.
    TEST_METHOD (RoundTrip_DetachedDrive_SurvivesDiffThenMerge)
    {
        const JsonValue  * slots = nullptr;
        const JsonValue  * ports = nullptr;
        std::string        rom;
        JsonValue          delta;
        JsonValue          merged;



        JsonValue d = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "slots": [
                { "slot": 6, "device": "disk-ii", "rom": "Disk2.rom", "enabled": true,
                  "ports": ["disk-ii-drive", "disk-ii-drive"] }
            ]
        })JSON");

        JsonValue c = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "slots": [
                { "slot": 6, "device": "disk-ii", "rom": "Disk2.rom", "enabled": true,
                  "ports": ["disk-ii-drive", ""] }
            ]
        })JSON");

        delta  = UserConfigStore::DiffJson (c, d);
        merged = UserConfigStore::MergeJson (d, delta);

        AssertSucceeded (merged.GetArray ("slots", slots));
        Assert::AreEqual<size_t> (1u, slots->GetArraySize());

        const JsonValue & slot0 = slots->GetArrayElement (0);

        AssertSucceeded (slot0.GetArray ("ports", ports));
        Assert::AreEqual<size_t> (2u, ports->GetArraySize());
        Assert::AreEqual (std::string (""), ports->GetArrayElement (1).GetString());

        AssertSucceeded (slot0.GetString ("rom", rom));
        Assert::AreEqual (std::string ("Disk2.rom"), rom);
    }


    TEST_METHOD (Diff_UiPrefs_UsesImplicitDefaultsForSpeedShadowing)
    {
        const JsonValue  * ui   = nullptr;
        JsonValue          diff;



        JsonValue d = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "name": "Apple2e"
        })JSON");

        JsonValue c = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "name": "Apple2e",
            "$cassoUiPrefs": {
                "speedMode": "double",
                "colorMode": "color",
                "floppySoundEnabled": true,
                "floppyMechanism": "shugart",
                "writeProtect": [ false, false ]
            }
        })JSON");

        diff = UserConfigStore::DiffJson (c, d);

        AssertSucceeded (diff.GetObject ("$cassoUiPrefs", ui));
        Assert::IsTrue (ui != nullptr);
        if (ui == nullptr) { return; }
        // speedMode differs from the table, so it is written. colorMode
        // MATCHES the table and is written anyway: its real default is a
        // property of the machine's monitor, so a difference from the
        // hardware-independent table says nothing about what the user wants
        // and dropping it discards a deliberate choice. Everything else here
        // matches the table and is dropped, which is the shadowing this test
        // is about.
        Assert::AreEqual<size_t> (2u, ui->GetObjectEntries().size());
        Assert::AreEqual (string ("speedMode"), ui->GetObjectEntries()[0].first);
        Assert::AreEqual (string ("colorMode"), ui->GetObjectEntries()[1].first);
    }


    TEST_METHOD (Merge_SpeedShadow_PreservesDefaultFallthroughFields)
    {
        const JsonValue  * nf = nullptr;
        const JsonValue  * ui = nullptr;
        JsonValue          m;



        JsonValue d = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "newField": { "fromDefault": true }
        })JSON");
        JsonValue u = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "$cassoUiPrefs": { "speedMode": "maximum" }
        })JSON");

        m = UserConfigStore::MergeJson (d, u);

        AssertSucceeded (m.GetObject ("newField", nf));
        AssertSucceeded (m.GetObject ("$cassoUiPrefs", ui));
        Assert::AreEqual (std::string ("maximum"), ui->GetObjectEntries()[0].second.GetString());
    }

    TEST_METHOD (Merge_LastMountedImages_UserOnly_Preserved)
    {
        const JsonValue  * arr = nullptr;
        JsonValue          m;



        JsonValue  d = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3
        })JSON");
        JsonValue  u = ParseOrFail (R"JSON({
            "$cassoMachineVersion": 3,
            "lastMountedImages": ["C:\\disk0.dsk", ""]
        })JSON");

        m = UserConfigStore::MergeJson (d, u);

        AssertSucceeded (m.GetArray ("lastMountedImages", arr));
        Assert::AreEqual (size_t (2), arr->GetArraySize());
        Assert::AreEqual (std::string ("C:\\disk0.dsk"), arr->GetArrayElement (0).GetString());
    }


    TEST_METHOD (LoadAll_CorruptPrefs_ReportsWhereTheParseBroke)
    {
        InMemoryFileSystem           fs;
        GlobalUserPrefs              prefs;
        HRESULT                      hr     = S_OK;
        UserConfigStore::LoadReport  report;
        UserConfigStore     store (L"C:\\Casso");



        // Valid up to the third line, then a bare word where a value belongs.
        hr = fs.WriteAllText (store.GetUserPrefsFilePath(),
                              "{\n"
                              "    \"activeTheme\": \"Retro Terminal\",\n"
                              "    \"speedMode\": oops\n"
                              "}\n");
        AssertSucceeded (hr);

        hr = store.LoadAll (prefs, fs, report);

        AssertFailed (hr,
            L"A prefs file that exists but does not parse must fail, not "
            L"silently fall back to defaults");
        Assert::IsFalse (report.parseDetail.empty(),
            L"The caller needs somewhere to point the user -- an empty detail "
            L"leaves them with 'Casso lost my settings' and no reason");
        Assert::IsTrue (report.parseDetail.find (L"line 3") != std::wstring::npos,
            L"The detail must identify the line the parse broke on");
        Assert::IsTrue (report.parseDetail.find (store.GetUserPrefsFilePath()) != std::wstring::npos,
            L"The detail must identify the file, so the user can go fix it");
    }


    TEST_METHOD (LoadAll_MissingPrefs_ReportsNoParseDetail)
    {
        InMemoryFileSystem           fs;
        GlobalUserPrefs              prefs;
        HRESULT                      hr     = S_OK;
        UserConfigStore::LoadReport  report;
        UserConfigStore     store (L"C:\\Casso");



        // First run: no file at all is normal, not a corruption to report.
        hr = store.LoadAll (prefs, fs, report);

        Assert::IsTrue (report.parseDetail.empty(),
            L"A missing file is a first run, not a broken one -- warning the "
            L"user here would be crying wolf");
        UNREFERENCED_PARAMETER (hr);
    }


    TEST_METHOD (UnifiedPrefs_RoundTrip_GlobalAndMachineValuesStick)
    {
        InMemoryFileSystem           fs;
        GlobalUserPrefs              prefs;
        GlobalUserPrefs              reloadedPrefs;
        JsonValue                    merged;
        HRESULT                      hr            = S_OK;
        UserConfigStore::LoadReport  report;
        UserConfigStore     store (L"C:\\Casso");
        UserConfigStore     reloadedStore (L"C:\\Casso");
        JsonValue           defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":2,\"speedMode\":\"authentic\"}");
        JsonValue           currentJson = ParseOrFail ("{\"$cassoMachineVersion\":2,\"speedMode\":\"maximum\"}");


        // Nothing on disk yet: a first run succeeds with struct defaults.
        hr = store.LoadAll (prefs, fs, report);
        AssertSucceeded (hr);

        prefs.activeTheme = "Retro Terminal";
        hr = store.SaveDelta ("Apple //e Enhanced", currentJson, defaultJson, fs);
        AssertSucceeded (hr);
        hr = store.SaveAll (prefs, fs);
        AssertSucceeded (hr);

        hr = reloadedStore.LoadAll (reloadedPrefs, fs, report);
        AssertSucceeded (hr);
        Assert::AreEqual (std::string ("Retro Terminal"), reloadedPrefs.activeTheme);

        hr = reloadedStore.Load ("Apple //e Enhanced", defaultJson, fs, merged);
        AssertSucceeded (hr);
        Assert::AreEqual (std::string ("maximum"), FindObjectValueForTest (merged, "speedMode")->GetString());
    }


    TEST_METHOD (UnifiedPrefs_MigratesLegacyFilesAndDeletesOldFiles)
    {
        InMemoryFileSystem           fs;
        GlobalUserPrefs              prefs;
        HRESULT                      hr     = S_OK;
        UserConfigStore::LoadReport  report;
        JsonValue                    foo;
        JsonValue                    bar;
        std::wstring        baseDir = L"C:\\Casso";
        UserConfigStore     store (baseDir);


        hr = fs.WriteAllText (LegacyGlobalPathForTest (baseDir),
                              "{\"$cassoGlobalPrefsVersion\":1,\"activeTheme\":\"DarkModern\",\"futureKey\":\"keep\"}");
        AssertSucceeded (hr);
        hr = fs.WriteAllText (LegacyMachinePathForTest (baseDir, "Foo"),
                              "{\"$cassoMachineVersion\":2,\"speedMode\":\"maximum\"}");
        AssertSucceeded (hr);
        hr = fs.WriteAllText (LegacyMachinePathForTest (baseDir, "Bar"),
                              "{\"colorMode\":\"green\"}");
        AssertSucceeded (hr);

        hr = store.LoadAll (prefs, fs, report);
        AssertSucceeded (hr);
        Assert::AreEqual (std::string ("DarkModern"), prefs.activeTheme);
        Assert::IsTrue (fs.Exists (store.GetUserPrefsFilePath()));
        Assert::IsFalse (fs.Exists (LegacyGlobalPathForTest (baseDir)));
        Assert::IsFalse (fs.Exists (LegacyMachinePathForTest (baseDir, "Foo")));
        Assert::IsFalse (fs.Exists (LegacyMachinePathForTest (baseDir, "Bar")));

        foo = ReadMachineOrFail (fs, store, "foo");
        bar = ReadMachineOrFail (fs, store, "bar");
        Assert::AreEqual (std::string ("maximum"), FindObjectValueForTest (foo, "speedMode")->GetString());
        Assert::AreEqual (std::string ("green"), FindObjectValueForTest (bar, "colorMode")->GetString());
        Assert::AreEqual (1, (int) FindObjectValueForTest (bar, "$cassoMachineVersion")->GetNumber());
    }


    // The upgrade used to copy the legacy document straight into the new
    // file's global section while its sibling branch wrote prefs.ToJson(),
    // so whatever loading had normalized or converted was thrown away -- and
    // the legacy file is deleted right after, leaving no other copy.
    TEST_METHOD (UnifiedPrefs_Migration_WritesWhatWasLoadedNotWhatWasRead)
    {
        InMemoryFileSystem           fs;
        GlobalUserPrefs              prefs;
        HRESULT                      hr      = S_OK;
        UserConfigStore::LoadReport  report;
        JsonWriter::Options          opts;
        std::string                  expected;
        std::wstring                 baseDir = L"C:\\Casso";
        UserConfigStore              store (baseDir);


        hr = fs.WriteAllText (LegacyGlobalPathForTest (baseDir),
                              "{\"$cassoGlobalPrefsVersion\":1,\"activeTheme\":\"DarkModern\","
                              "\"crt\":{\"green\":{\"userOverride\":true,\"brightness\":1.42}}}");
        AssertSucceeded (hr);

        hr = store.LoadAll (prefs, fs, report);
        AssertSucceeded (hr);

        opts.fPretty = true;
        hr = JsonWriter::Write (prefs.ToJson(), opts, expected);
        AssertSucceeded (hr);

        Assert::AreEqual (expected, GlobalTextOrFail (fs, store));
    }


    // The conversion runs inside FromJson, so it reaches the file only if the
    // upgrade writes what FromJson produced. This is the concrete case the
    // previous test generalizes.
    TEST_METHOD (UnifiedPrefs_Migration_CarriesALegacyCrtBlockAcrossAsOverrides)
    {
        InMemoryFileSystem           fs;
        GlobalUserPrefs              prefs;
        HRESULT                      hr      = S_OK;
        UserConfigStore::LoadReport  report;
        std::string                  global;
        std::wstring                 baseDir = L"C:\\Casso";
        UserConfigStore              store (baseDir);


        hr = fs.WriteAllText (LegacyGlobalPathForTest (baseDir),
                              "{\"$cassoGlobalPrefsVersion\":1,"
                              "\"crt\":{\"green\":{\"userOverride\":true,\"brightness\":1.42}}}");
        AssertSucceeded (hr);

        hr = store.LoadAll (prefs, fs, report);
        AssertSucceeded (hr);

        global = GlobalTextOrFail (fs, store);

        Assert::IsTrue  (global.find ("crtOverrides")         != std::string::npos);
        Assert::IsTrue  (global.find ("AppleMonitorII/green") != std::string::npos);
        Assert::IsFalse (global.find ("userOverride")         != std::string::npos);
    }


    // ToJson has to round-trip what it did not recognize, or agreeing with the
    // sibling branch would trade one kind of loss for another.
    TEST_METHOD (UnifiedPrefs_Migration_KeepsAnUnknownTopLevelKey)
    {
        InMemoryFileSystem           fs;
        GlobalUserPrefs              prefs;
        HRESULT                      hr      = S_OK;
        UserConfigStore::LoadReport  report;
        std::wstring                 baseDir = L"C:\\Casso";
        UserConfigStore              store (baseDir);


        hr = fs.WriteAllText (LegacyGlobalPathForTest (baseDir),
                              "{\"$cassoGlobalPrefsVersion\":1,\"activeTheme\":\"DarkModern\","
                              "\"futureKey\":\"keep me\"}");
        AssertSucceeded (hr);

        hr = store.LoadAll (prefs, fs, report);
        AssertSucceeded (hr);

        Assert::IsTrue (GlobalTextOrFail (fs, store).find ("keep me") != std::string::npos);
    }


    TEST_METHOD (UnifiedPrefs_MigrationIsIdempotent)
    {
        InMemoryFileSystem           fs;
        GlobalUserPrefs              prefs;
        GlobalUserPrefs              secondPrefs;
        HRESULT                      hr          = S_OK;
        UserConfigStore::LoadReport  report;
        std::string                  firstText;
        std::string                  secondText;
        std::wstring        baseDir = L"C:\\Casso";
        UserConfigStore     store (baseDir);
        UserConfigStore     secondStore (baseDir);


        hr = fs.WriteAllText (LegacyMachinePathForTest (baseDir, "Foo"),
                              "{\"$cassoMachineVersion\":2,\"speedMode\":\"maximum\"}");
        AssertSucceeded (hr);

        hr = store.LoadAll (prefs, fs, report);
        AssertSucceeded (hr);
        firstText = fs.PeekContent (store.GetUserPrefsFilePath());

        hr = secondStore.LoadAll (secondPrefs, fs, report);
        AssertSucceeded (hr);
        secondText = fs.PeekContent (secondStore.GetUserPrefsFilePath());

        Assert::AreEqual (firstText, secondText);
        Assert::IsFalse (fs.Exists (LegacyMachinePathForTest (baseDir, "Foo")));
    }


    // ------------------------------------------------------------------
    //  SpliceUiPrefs
    //
    //  The read-modify-write every per-machine setting goes through. What it
    //  must never do is drop a key it was not asked about: a save that
    //  rewrote the block from scratch would take the user's color mode and
    //  mounted disks with it.
    // ------------------------------------------------------------------

    static const JsonValue * GetUiPrefsOrFail (const JsonValue & doc)
    {
        const JsonValue *  uiPrefs = nullptr;
        bool               found   = doc.HasObject ("$cassoUiPrefs", uiPrefs);

        Assert::IsTrue (found, L"no $cassoUiPrefs block");
        return uiPrefs;
    }


    TEST_METHOD (SpliceUiPrefs_ReplacesExistingKey_AndKeepsTheRest)
    {
        JsonValue                                       doc = ParseOrFail (
            "{\"name\":\"Apple2e\",\"$cassoUiPrefs\":"
            "{\"colorMode\":\"green\",\"speedMode\":\"maximum\"}}");
        std::vector<std::pair<std::string, JsonValue>>  values;
        JsonValue                                       updated;
        const JsonValue                               * uiPrefs = nullptr;
        std::string                                     colorMode;
        std::string                                     speedMode;
        std::string                                     name;


        values.emplace_back ("colorMode", JsonValue (std::string ("amber")));

        updated = UserConfigStore::SpliceUiPrefs (doc, values);
        uiPrefs = GetUiPrefsOrFail (updated);

        Assert::IsTrue (uiPrefs->HasString ("colorMode", colorMode));
        Assert::AreEqual (std::string ("amber"), colorMode);

        // Untouched neighbors survive -- the whole point of a splice.
        Assert::IsTrue (uiPrefs->HasString ("speedMode", speedMode));
        Assert::AreEqual (std::string ("maximum"), speedMode);

        Assert::IsTrue (updated.HasString ("name", name));
        Assert::AreEqual (std::string ("Apple2e"), name);
    }


    TEST_METHOD (SpliceUiPrefs_AppendsUnknownKeys_AndWritesABatchAtOnce)
    {
        JsonValue                                       doc = ParseOrFail (
            "{\"$cassoUiPrefs\":{\"colorMode\":\"green\"}}");
        std::vector<std::pair<std::string, JsonValue>>  values;
        JsonValue                                       updated;
        const JsonValue                               * uiPrefs = nullptr;
        std::string                                     pointer;
        bool                                            arrows  = false;
        std::string                                     colorMode;


        values.emplace_back ("arrowsToJoystick", JsonValue (true));
        values.emplace_back ("pointerMapping",   JsonValue (std::string ("mouse")));

        updated = UserConfigStore::SpliceUiPrefs (doc, values);
        uiPrefs = GetUiPrefsOrFail (updated);

        Assert::IsTrue (uiPrefs->HasBool ("arrowsToJoystick", arrows));
        Assert::IsTrue (arrows);

        Assert::IsTrue (uiPrefs->HasString ("pointerMapping", pointer));
        Assert::AreEqual (std::string ("mouse"), pointer);

        Assert::IsTrue (uiPrefs->HasString ("colorMode", colorMode));
        Assert::AreEqual (std::string ("green"), colorMode);
    }


    TEST_METHOD (SpliceUiPrefs_CreatesTheBlock_WhenTheDocumentHasNone)
    {
        JsonValue                                       doc = ParseOrFail ("{\"name\":\"Apple2c\"}");
        std::vector<std::pair<std::string, JsonValue>>  values;
        JsonValue                                       updated;
        const JsonValue                               * uiPrefs = nullptr;
        bool                                            arrows  = false;


        values.emplace_back ("arrowsToJoystick", JsonValue (true));

        updated = UserConfigStore::SpliceUiPrefs (doc, values);
        uiPrefs = GetUiPrefsOrFail (updated);

        Assert::IsTrue (uiPrefs->HasBool ("arrowsToJoystick", arrows));
        Assert::IsTrue (arrows);
    }


    TEST_METHOD (SpliceUiPrefs_NonObjectDocument_IsReturnedUnchanged)
    {
        JsonValue                                       doc = ParseOrFail ("[1,2,3]");
        std::vector<std::pair<std::string, JsonValue>>  values;
        JsonValue                                       updated;


        values.emplace_back ("arrowsToJoystick", JsonValue (true));

        updated = UserConfigStore::SpliceUiPrefs (doc, values);

        Assert::IsTrue (updated.GetType() == JsonType::Array);
        Assert::AreEqual (size_t (3), updated.GetArraySize());
    }


    // The keys the input mapping uses must NOT be in the UI-prefs default
    // table, or the delta would drop them whenever they matched -- and an
    // absent key means "fall back to the old global setting", not "off". A
    // user who turned the mapping off on one machine would get it back.
    TEST_METHOD (SaveDelta_KeepsInputMappingKeys_EvenAtTheirDefaultValues)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     prefs;
        UserConfigStore     store (L"C:\\Casso");
        JsonValue           defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"name\":\"Apple2e\"}");
        JsonValue           current     = ParseOrFail (
            "{\"$cassoMachineVersion\":1,\"name\":\"Apple2e\",\"$cassoUiPrefs\":"
            "{\"arrowsToJoystick\":false,\"pointerMapping\":\"off\"}}");
        JsonValue           stored;
        const JsonValue   * uiPrefs     = nullptr;
        std::string         pointer;
        bool                arrows      = true;
        HRESULT             hr          = S_OK;


        hr = store.SaveDelta ("Apple2e", current, defaultJson, fs);
        AssertSucceeded (hr);

        stored  = ReadMachineOrFail (fs, store, "Apple2e");
        uiPrefs = GetUiPrefsOrFail (stored);

        Assert::IsTrue (uiPrefs->HasBool ("arrowsToJoystick", arrows));
        Assert::IsFalse (arrows);

        Assert::IsTrue (uiPrefs->HasString ("pointerMapping", pointer));
        Assert::AreEqual (std::string ("off"), pointer);
    }


    // A store that never ran LoadAll holds no global prefs, so every save path
    // through one must leave the on-disk global section exactly as it found
    // it. Casso builds such stores during startup -- to read a remembered disk
    // path, to fold a machine delta over the shipped config -- and each of the
    // three saves below fires from one. Writing constructed defaults there
    // resets every global preference the user ever set, and the only visible
    // symptom is settings that quietly revert on the next launch.

    TEST_METHOD (TemporaryMachine_SaveAllAndSaveDelta_WriteNothing)
    {
        InMemoryFileSystem  fs;
        HRESULT             hr          = S_OK;
        std::string         before;
        std::string         after;
        UserConfigStore     store (L"C:\\Casso");
        GlobalUserPrefs     prefs;
        MachineConfig       running;
        JsonValue           defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Authentic\"}");
        JsonValue           currentJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Double\"}");


        hr = fs.WriteAllText (store.GetUserPrefsFilePath(), kpszSeededPrefs);
        AssertSucceeded (hr);
        hr = fs.ReadAllText (store.GetUserPrefsFilePath(), before);
        AssertSucceeded (hr);

        running.isTemporary = true;
        store.SetRunningMachine (running);
        prefs.activeTheme   = "changed";

        hr = store.SaveAll (prefs, fs);
        AssertSucceeded (hr);
        hr = store.SaveDelta ("Apple2e", currentJson, defaultJson, fs);
        AssertSucceeded (hr);
        hr = store.Reset ("Apple2e", fs);
        AssertSucceeded (hr);

        hr = fs.ReadAllText (store.GetUserPrefsFilePath(), after);
        AssertSucceeded (hr);
        Assert::AreEqual (before, after);
        Assert::AreEqual (size_t (1), fs.FileCount());
    }


    TEST_METHOD (SavedMachine_AfterTemporary_WritesAgain)
    {
        InMemoryFileSystem  fs;
        HRESULT             hr          = S_OK;
        std::string         text;
        UserConfigStore     store (L"C:\\Casso");
        MachineConfig       running;
        JsonValue           defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Authentic\"}");
        JsonValue           currentJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Double\"}");


        running.isTemporary = true;
        store.SetRunningMachine (running);
        running.isTemporary = false;
        store.SetRunningMachine (running);

        hr = store.SaveDelta ("Apple2e", currentJson, defaultJson, fs);
        AssertSucceeded (hr);

        hr = fs.ReadAllText (store.GetUserPrefsFilePath(), text);
        AssertSucceeded (hr);
        Assert::IsTrue (text.find ("Double") != std::string::npos);
    }


    //  The user changes both machines' settings in a temporary Apple2e's
    //  session, then opens the Apple2c. The Apple2c has the change, and the
    //  Apple2e doesn't.
    TEST_METHOD (SavedMachine_AfterTemporary_DropsChangesToTheOthers)
    {
        InMemoryFileSystem  fs;
        HRESULT             hr          = S_OK;
        std::string         text;
        UserConfigStore     store (L"C:\\Casso");
        MachineConfig       running;
        JsonValue           merged;
        JsonValue           defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Authentic\"}");
        JsonValue           savedJson   = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Double\"}");
        JsonValue           changedJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Maximum\"}");
        JsonValue           openedJson  = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Triple\"}");



        hr = store.SaveDelta ("Apple2e", savedJson, defaultJson, fs);
        AssertSucceeded (hr);

        running.isTemporary = true;
        running.machineId   = "Apple2e";
        store.SetRunningMachine (running);

        hr = store.SaveDelta ("Apple2e", changedJson, defaultJson, fs);
        AssertSucceeded (hr);
        hr = store.SaveDelta ("Apple2c", openedJson, defaultJson, fs);
        AssertSucceeded (hr);

        running.isTemporary = false;
        running.machineId   = "Apple2c";
        store.SetRunningMachine (running);

        hr = store.SaveDelta ("Apple2c", openedJson, defaultJson, fs);
        AssertSucceeded (hr);
        hr = fs.ReadAllText (store.GetUserPrefsFilePath(), text);
        AssertSucceeded (hr);

        Assert::IsTrue (text.find ("Double")  != std::string::npos, L"the Apple2e's saved speed");
        Assert::IsTrue (text.find ("Maximum") == std::string::npos, L"the change to the Apple2e");
        Assert::IsTrue (text.find ("Triple")  != std::string::npos, L"the change to the Apple2c");
    }


    //  A store whose preferences are loaded with a temporary machine running,
    //  which the user then changes and opens a saved machine.
    struct TemporarySession
    {
        InMemoryFileSystem  fs;
        UserConfigStore     store   { L"C:\\Casso" };
        GlobalUserPrefs     prefs;
        MachineConfig       running;



        explicit TemporarySession (const GlobalUserPrefs & saved)
        {
            UserConfigStore              earlier (L"C:\\Casso");
            UserConfigStore::LoadReport  report;
            HRESULT                      hr      = S_OK;



            hr = earlier.SaveAll (saved, fs);
            AssertSucceeded (hr);

            running.isTemporary = true;
            store.SetRunningMachine (running);

            hr = store.LoadAll (prefs, fs, report);
            AssertSucceeded (hr);
        }


        void OpenSaved()
        {
            running.isTemporary = false;
            store.SetRunningMachine (running);
        }


        GlobalUserPrefs Save()
        {
            HRESULT  hr = store.SaveAll (prefs, fs);



            AssertSucceeded (hr);
            return Read();
        }


        GlobalUserPrefs Read()
        {
            GlobalUserPrefs  written;
            HRESULT          hr      = store.ReadGlobalPrefs (fs, written);



            AssertSucceeded (hr);
            return written;
        }
    };


    TEST_METHOD (GlobalPrefs_ChangedWhileTemporary_AreNotWritten)
    {
        GlobalUserPrefs  saved;
        GlobalUserPrefs  written;
        JsonValue        defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Authentic\"}");
        JsonValue        currentJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Double\"}");
        HRESULT          hr          = S_OK;



        saved.activeTheme            = "Skeuomorphic";
        saved.debugger.keyScheme     = "AppleWin";
        saved.lastSelectedMachine    = "Apple2c";

        TemporarySession  session (saved);

        session.prefs.activeTheme         = "Green";
        session.prefs.masterMuted         = !saved.masterMuted;
        session.prefs.debugger.keyScheme  = "GSSquared";
        session.OpenSaved();
        session.prefs.showStatusBar       = !saved.showStatusBar;
        session.prefs.lastSelectedMachine = "Apple2e";

        written = session.Save();
        Assert::AreEqual (saved.activeTheme,        written.activeTheme);
        Assert::AreEqual (saved.masterMuted,        written.masterMuted);
        Assert::AreEqual (saved.debugger.keyScheme, written.debugger.keyScheme);
        Assert::AreEqual (!saved.showStatusBar,     written.showStatusBar, L"changed after the switch");
        Assert::AreEqual (std::string ("Apple2e"),  written.lastSelectedMachine);
        Assert::AreEqual (std::string ("Green"),    session.prefs.activeTheme, L"this session's theme");

        hr = session.store.SaveDelta ("Apple2e", currentJson, defaultJson, session.fs);
        AssertSucceeded (hr);
        Assert::AreEqual (saved.activeTheme, session.Read().activeTheme, L"a machine's save");

        //  Changed after the switch, and then to the temporary one's value.
        session.prefs.activeTheme = "Amber";
        Assert::AreEqual (std::string ("Amber"), session.Save().activeTheme);
        session.prefs.activeTheme = "Green";
        Assert::AreEqual (std::string ("Green"), session.Save().activeTheme);
    }


    //  A machine switch runs on the CPU thread, and only the thread that loaded
    //  the prefs can read them.
    TEST_METHOD (GlobalPrefs_ChangedWhileTemporary_AreNotWrittenAfterASwitchOnAnotherThread)
    {
        GlobalUserPrefs  saved;
        GlobalUserPrefs  written;
        JsonValue        defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Authentic\"}");
        JsonValue        currentJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Double\"}");
        HRESULT          hrThread    = E_PENDING;



        saved.activeTheme         = "Skeuomorphic";
        saved.lastSelectedMachine = "Apple2c";

        TemporarySession  session (saved);

        session.prefs.activeTheme         = "Green";
        session.prefs.lastSelectedMachine = "Apple2e";
        Assert::IsFalse (session.store.TakeTemporaryEnd());

        std::thread  cpu ([&]
        {
            session.OpenSaved();
            hrThread = session.store.SaveDelta ("Apple2e", currentJson, defaultJson, session.fs);
        });

        cpu.join();
        AssertSucceeded  (hrThread);
        Assert::AreEqual (saved.activeTheme,         session.Read().activeTheme, L"the switch's save");
        Assert::AreEqual (saved.lastSelectedMachine, session.Read().lastSelectedMachine);
        Assert::IsTrue   (session.store.TakeTemporaryEnd(),  L"the new machine's name is due a save");
        Assert::IsFalse  (session.store.TakeTemporaryEnd());

        written = session.Save();
        Assert::AreEqual (saved.activeTheme,       written.activeTheme);
        Assert::AreEqual (std::string ("Apple2e"), written.lastSelectedMachine);

        session.prefs.showStatusBar = !saved.showStatusBar;
        Assert::AreEqual (!saved.showStatusBar, session.Save().showStatusBar, L"changed after the switch");
    }


    //  A machine switch runs on the CPU thread, and only the thread that loaded
    //  the prefs can read them. It then calls SyncTemporaryPrefs. The user
    //  changes a preference before any save.
    TEST_METHOD (GlobalPrefs_ChangedAfterASwitchOnAnotherThread_AreWritten)
    {
        GlobalUserPrefs  saved;
        GlobalUserPrefs  written;
        JsonValue        defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Authentic\"}");
        JsonValue        currentJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Double\"}");
        HRESULT          hrThread    = E_PENDING;



        saved.activeTheme         = "Skeuomorphic";
        saved.lastSelectedMachine = "Apple2c";

        TemporarySession  session (saved);

        session.prefs.activeTheme         = "Green";
        session.prefs.lastSelectedMachine = "Apple2e";
        Assert::IsFalse (session.store.TakeTemporaryEnd());

        std::thread  cpu ([&]
        {
            session.OpenSaved();
            hrThread = session.store.SaveDelta ("Apple2e", currentJson, defaultJson, session.fs);
        });

        cpu.join();
        AssertSucceeded  (hrThread);
        Assert::AreEqual (saved.activeTheme,         session.Read().activeTheme,         L"the switch's save");
        Assert::AreEqual (saved.lastSelectedMachine, session.Read().lastSelectedMachine, L"the other thread doesn't read the prefs");

        session.store.SyncTemporaryPrefs();
        session.prefs.showStatusBar = !saved.showStatusBar;

        Assert::IsTrue   (session.store.TakeTemporaryEnd(), L"the new machine's name is due a save");
        Assert::IsFalse  (session.store.TakeTemporaryEnd());

        written = session.Save();
        Assert::AreEqual (saved.activeTheme,       written.activeTheme);
        Assert::AreEqual (std::string ("Apple2e"), written.lastSelectedMachine);
        Assert::AreEqual (!saved.showStatusBar,    written.showStatusBar, L"changed after the switch, before any save");
    }


    TEST_METHOD (GlobalPrefs_ChangedInASecondTemporaryMachine_AreNotWritten)
    {
        GlobalUserPrefs  saved;
        GlobalUserPrefs  written;



        saved.activeTheme = "Skeuomorphic";

        TemporarySession  session (saved);

        session.prefs.activeTheme     = "Green";
        session.OpenSaved();
        session.running.isTemporary   = true;
        session.store.SetRunningMachine (session.running);
        session.prefs.printOutputDpi  = saved.printOutputDpi + 1;
        session.OpenSaved();

        written = session.Save();
        Assert::AreEqual (saved.activeTheme,    written.activeTheme);
        Assert::AreEqual (saved.printOutputDpi, written.printOutputDpi);
    }


    //  A disk loaded while the machine was temporary isn't written with one
    //  loaded later, and each time stays with its disk.
    TEST_METHOD (RecentDisks_LoadedWhileTemporary_AreNotWritten)
    {
        GlobalUserPrefs            saved;
        GlobalUserPrefs            written;
        std::vector<std::string>   paths = { "new.dsk", "a.dsk", "b.dsk" };
        std::vector<std::int64_t>  times = { 9, 2, 1 };
        std::vector<std::string>   seen  = { "topic", "later" };



        saved.recentDisks              = { "a.dsk", "b.dsk" };
        saved.recentDiskLoadedAt       = { 2, 1 };
        saved.debugger.walkthroughsSeen = { "topic" };

        TemporarySession  session (saved);

        session.prefs.recentDisks               = { "b.dsk", "temporary.dsk", "a.dsk" };
        session.prefs.recentDiskLoadedAt        = { 6, 5, 2 };
        session.prefs.debugger.walkthroughsSeen = { "topic", "temporary" };
        session.OpenSaved();
        session.prefs.recentDisks               = { "new.dsk", "b.dsk", "temporary.dsk", "a.dsk" };
        session.prefs.recentDiskLoadedAt        = { 9, 6, 5, 2 };
        session.prefs.debugger.walkthroughsSeen = { "topic", "temporary", "later" };

        written = session.Save();
        Assert::IsTrue (written.recentDisks        == paths);
        Assert::IsTrue (written.recentDiskLoadedAt == times);
        Assert::IsTrue (written.debugger.walkthroughsSeen == seen);
    }


    //  A window moved while the machine was temporary is where the file has it,
    //  and one moved later has the current position and size.
    TEST_METHOD (Placements_ChangedWhileTemporary_AreNotWritten)
    {
        GlobalUserPrefs                saved;
        GlobalUserPrefs                written;
        GlobalUserPrefs::WindowBounds  before { 10, 20, 300, 400 };
        GlobalUserPrefs::WindowBounds  during { 50, 60, 700, 800 };



        saved.window.placements["desk"]         = before;
        saved.window.debuggerPlacements["desk"] = before;

        TemporarySession  session (saved);

        session.prefs.window.placements["desk"]         = during;
        session.prefs.window.debuggerPlacements["desk"] = during;
        session.prefs.window.touched                    = { "desk" };
        session.prefs.window.touchedDebugger            = { "desk" };
        session.OpenSaved();
        session.prefs.window.placements["desk"].x       = 90;

        written = session.Save();
        Assert::AreEqual (90,       written.window.placements["desk"].x);
        Assert::AreEqual (during.w, written.window.placements["desk"].w);
        Assert::AreEqual (before.x, written.window.debuggerPlacements["desk"].x);
        Assert::AreEqual (before.w, written.window.debuggerPlacements["desk"].w);
    }


    TEST_METHOD (SaveDelta_WithoutLoadAll_PreservesGlobalSection)
    {
        InMemoryFileSystem  fs;
        HRESULT             hr          = S_OK;
        std::string         before;
        std::string         after;
        UserConfigStore     store (L"C:\\Casso");
        JsonValue           defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Authentic\"}");
        JsonValue           currentJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Double\"}");


        hr = fs.WriteAllText (store.GetUserPrefsFilePath(), kpszSeededPrefs);
        AssertSucceeded (hr);
        before = GlobalTextOrFail (fs, store);

        hr = store.SaveDelta ("Apple2e", currentJson, defaultJson, fs);
        AssertSucceeded (hr);

        after = GlobalTextOrFail (fs, store);
        Assert::AreEqual (before, after);
    }


    TEST_METHOD (Reset_WithoutLoadAll_PreservesGlobalSection)
    {
        InMemoryFileSystem  fs;
        HRESULT             hr = S_OK;
        std::string         before;
        std::string         after;
        UserConfigStore     store (L"C:\\Casso");


        hr = fs.WriteAllText (store.GetUserPrefsFilePath(), kpszSeededPrefs);
        AssertSucceeded (hr);
        before = GlobalTextOrFail (fs, store);

        hr = store.Reset ("Apple2e", fs);
        AssertSucceeded (hr);

        after = GlobalTextOrFail (fs, store);
        Assert::AreEqual (before, after);
    }


    TEST_METHOD (Load_MigratingWithoutLoadAll_PreservesGlobalSection)
    {
        InMemoryFileSystem  fs;
        JsonValue           merged;
        JsonValue           savedMachine;
        HRESULT             hr          = S_OK;
        std::string         before;
        std::string         after;
        UserConfigStore     store (L"C:\\Casso");
        JsonValue           defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":2,\"speedMode\":\"Authentic\"}");


        hr = fs.WriteAllText (store.GetUserPrefsFilePath(), kpszSeededPrefs);
        AssertSucceeded (hr);
        before = GlobalTextOrFail (fs, store);

        // The seeded entry is stamped version 1 against a version-2 default,
        // so Load migrates it and writes the whole document back.
        hr = store.Load ("Apple2e", defaultJson, fs, merged);
        AssertSucceeded (hr);

        savedMachine = ReadMachineOrFail (fs, store, "Apple2e");
        Assert::AreEqual (2, (int) FindObjectValueForTest (savedMachine, "$cassoMachineVersion")->GetNumber());

        after = GlobalTextOrFail (fs, store);
        Assert::AreEqual (before, after);
    }


    // The counterpart on a store that DID load: preserving the on-disk section
    // must not cost a loaded store its writes, so the live prefs object is
    // still what reaches disk.

    TEST_METHOD (SaveDelta_AfterLoadAll_WritesLivePrefs)
    {
        InMemoryFileSystem           fs;
        GlobalUserPrefs              prefs;
        JsonValue                    savedGlobal;
        HRESULT                      hr          = S_OK;
        UserConfigStore::LoadReport  report;
        UserConfigStore     store (L"C:\\Casso");
        JsonValue           defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Authentic\"}");
        JsonValue           currentJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Double\"}");


        hr = fs.WriteAllText (store.GetUserPrefsFilePath(), kpszSeededPrefs);
        AssertSucceeded (hr);

        hr = store.LoadAll (prefs, fs, report);
        AssertSucceeded (hr);
        Assert::AreEqual (std::string ("Retro Terminal"), prefs.activeTheme);

        prefs.activeTheme = "DarkModern";
        hr = store.SaveDelta ("Apple2e", currentJson, defaultJson, fs);
        AssertSucceeded (hr);

        savedGlobal = ParseOrFail (GlobalTextOrFail (fs, store).c_str());
        Assert::AreEqual (std::string ("DarkModern"),
                          FindObjectValueForTest (savedGlobal, "activeTheme")->GetString());
    }


    // A machine's save from another thread writes the global section back as
    // the file has it, not the loading thread's prefs, which that thread may
    // be changing.
    TEST_METHOD (SaveDelta_OnAnotherThread_LeavesTheGlobalSectionAsWritten)
    {
        InMemoryFileSystem           fs;
        GlobalUserPrefs              prefs;
        JsonValue                    savedGlobal;
        JsonValue                    machine;
        std::string                  speedMode;
        HRESULT                      hr          = S_OK;
        HRESULT                      hrThread    = E_FAIL;
        UserConfigStore::LoadReport  report;
        UserConfigStore              store (L"C:\\Casso");
        JsonValue                    defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Authentic\"}");
        JsonValue                    currentJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Double\"}");



        hr = fs.WriteAllText (store.GetUserPrefsFilePath(), kpszSeededPrefs);
        AssertSucceeded (hr);

        hr = store.LoadAll (prefs, fs, report);
        AssertSucceeded (hr);

        //  The loading thread's prefs, changed and not saved.
        prefs.activeTheme = "DarkModern";

        {
            std::thread  cpu ([&] { hrThread = store.SaveDelta ("Apple2e", currentJson, defaultJson, fs); });

            cpu.join();
        }

        AssertSucceeded (hrThread);

        machine = ReadMachineOrFail (fs, store, "Apple2e");
        Assert::IsTrue   (machine.HasString ("speedMode", speedMode), L"the machine's delta is saved");
        Assert::AreEqual (std::string ("Double"), speedMode);

        savedGlobal = ParseOrFail (GlobalTextOrFail (fs, store).c_str());
        Assert::AreEqual (std::string ("Retro Terminal"),
                          FindObjectValueForTest (savedGlobal, "activeTheme")->GetString(),
                          L"and the global section is as the file had it");
    }


    // A save of the global prefs while another thread's save is partway
    // through waits for it, and the file has both writes.
    TEST_METHOD (SaveAll_WhileAnotherThreadIsSaving_WaitsAndKeepsBothWrites)
    {
        GatedFileSystem              fs;
        GlobalUserPrefs              prefs;
        JsonValue                    savedGlobal;
        JsonValue                    machine;
        std::string                  speedMode;
        HRESULT                      hr               = S_OK;
        HRESULT                      hrCpu            = E_FAIL;
        HRESULT                      hrUi             = E_FAIL;
        bool                         isBlocked        = false;
        bool                         isDoneEarly      = false;
        std::atomic<bool>            isUiDone         = false;
        UserConfigStore::LoadReport  report;
        UserConfigStore              store (L"C:\\Casso");
        JsonValue                    defaultJson      = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Authentic\"}");
        JsonValue                    currentJson      = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Double\"}");
        std::chrono::steady_clock::time_point  deadline;



        hr = fs.WriteAllText (store.GetUserPrefsFilePath(), kpszSeededPrefs);
        AssertSucceeded (hr);

        hr = store.LoadAll (prefs, fs, report);
        AssertSucceeded (hr);

        fs.Arm();

        {
            std::thread  cpu ([&] { hrCpu = store.SaveDelta ("Apple2e", currentJson, defaultJson, fs); });
            std::thread  ui;

            isBlocked = fs.WaitUntilBlocked (std::chrono::seconds (5));

            if (isBlocked)
            {
                prefs.activeTheme = "DarkModern";

                ui = std::thread ([&] { hrUi = store.SaveAll (prefs, fs); isUiDone = true; });

                deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds (200);

                while (!isUiDone && std::chrono::steady_clock::now() < deadline)
                {
                    std::this_thread::sleep_for (std::chrono::milliseconds (5));
                }

                isDoneEarly = isUiDone;
            }

            //  Both threads are joined before any assertion, so a failure
            //  cannot destroy a joinable thread.
            fs.Release();
            cpu.join();

            if (ui.joinable())
            {
                ui.join();
            }
        }

        Assert::IsTrue  (isBlocked, L"the machine's save blocks at the gate");
        Assert::IsFalse (isDoneEarly, L"the global save waits for it");
        AssertSucceeded (hrCpu);
        AssertSucceeded (hrUi);

        savedGlobal = ParseOrFail (GlobalTextOrFail (fs, store).c_str());
        Assert::AreEqual (std::string ("DarkModern"),
                          FindObjectValueForTest (savedGlobal, "activeTheme")->GetString(),
                          L"the file has the global save");

        machine = ReadMachineOrFail (fs, store, "Apple2e");
        Assert::IsTrue   (machine.HasString ("speedMode", speedMode), L"and the machine's delta");
        Assert::AreEqual (std::string ("Double"), speedMode);
    }


    // Two threads writing different keys of one machine's UI prefs both
    // land: each read-modify-write is whole.
    TEST_METHOD (UpdateUiPrefs_FromTwoThreads_KeepsBothKeys)
    {
        GatedFileSystem              fs;
        JsonValue                    merged;
        const JsonValue            * uiPrefs      = nullptr;
        std::string                  disk2Path;
        std::string                  colorMode;
        HRESULT                      hr           = S_OK;
        HRESULT                      hrFirst      = E_FAIL;
        HRESULT                      hrSecond     = E_FAIL;
        bool                         isBlocked    = false;
        bool                         isDoneEarly  = false;
        std::atomic<bool>            isSecondDone = false;
        UserConfigStore              store (L"C:\\Casso");
        UserConfigStore              reader (L"C:\\Casso");
        JsonValue                    defaultJson  = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Authentic\"}");
        std::chrono::steady_clock::time_point  deadline;
        std::vector<std::pair<std::string, JsonValue>>  first  { { "disk2Path", JsonValue (std::string ("C:\\Disks\\second.dsk")) } };
        std::vector<std::pair<std::string, JsonValue>>  second { { "colorMode", JsonValue (std::string ("green")) } };



        hr = fs.WriteAllText (store.GetUserPrefsFilePath(), kpszSeededPrefs);
        AssertSucceeded (hr);

        fs.Arm();

        {
            std::thread  one ([&] { hrFirst = store.UpdateUiPrefs ("Apple2e", defaultJson, first, fs); });
            std::thread  two;

            isBlocked = fs.WaitUntilBlocked (std::chrono::seconds (5));

            if (isBlocked)
            {
                two = std::thread ([&] { hrSecond = store.UpdateUiPrefs ("Apple2e", defaultJson, second, fs); isSecondDone = true; });

                deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds (200);

                while (!isSecondDone && std::chrono::steady_clock::now() < deadline)
                {
                    std::this_thread::sleep_for (std::chrono::milliseconds (5));
                }

                isDoneEarly = isSecondDone;
            }

            fs.Release();
            one.join();

            if (two.joinable())
            {
                two.join();
            }
        }

        Assert::IsTrue  (isBlocked, L"the first update blocks at the gate");
        Assert::IsFalse (isDoneEarly, L"the second waits for it");
        AssertSucceeded (hrFirst);
        AssertSucceeded (hrSecond);

        hr = reader.Load ("Apple2e", defaultJson, fs, merged);
        AssertSucceeded (hr);

        uiPrefs = GetUiPrefsOrFail (merged);
        Assert::IsTrue (uiPrefs->HasString ("disk2Path", disk2Path), L"the first update's key is saved");
        Assert::IsTrue (uiPrefs->HasString ("colorMode", colorMode), L"and so is the second's");
    }


    // Reset has to take the entry out of the WRITTEN FILE, not just this
    // store's cache. BuildCombinedJson reads the file back and merges every
    // machine it finds, so an erase that stops at the cache is undone before
    // the document is written and Reset returns S_OK having changed nothing.

    TEST_METHOD (Reset_RemovesTheMachineFromTheWrittenFile)
    {
        InMemoryFileSystem  fs;
        JsonValue           other;
        std::string         globalBefore;
        std::string         globalAfter;
        HRESULT             hr = S_OK;
        UserConfigStore     store (L"C:\\Casso");


        hr = fs.WriteAllText (store.GetUserPrefsFilePath(), kpszTwoMachinePrefs);
        AssertSucceeded (hr);
        globalBefore = GlobalTextOrFail (fs, store);

        hr = store.Reset ("Apple2e", fs);
        AssertSucceeded (hr);

        Assert::IsFalse (HasMachineOnDisk (fs, store, "Apple2e"));

        // The read-back that used to resurrect the reset entry is the same one
        // that preserves machines this process never loaded, so removing one
        // machine must leave the other and the global section standing.
        other = ReadMachineOrFail (fs, store, "Apple2plus");
        Assert::AreEqual (std::string ("green"),
                          FindObjectValueForTest (other, "colorMode")->GetString());

        globalAfter = GlobalTextOrFail (fs, store);
        Assert::AreEqual (globalBefore, globalAfter);
    }


    // A plain regression test, not a pin on where the on-disk skip lives: the
    // erasure set is cleared when Reset returns, so this passes wherever the
    // skip is applied. It guards the sequence a restore-defaults button would
    // produce.
    TEST_METHOD (Reset_ThenSaveDelta_WritesTheNewDelta)
    {
        InMemoryFileSystem  fs;
        JsonValue           afterSave;
        HRESULT             hr          = S_OK;
        UserConfigStore     store (L"C:\\Casso");
        JsonValue           defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Authentic\"}");
        JsonValue           currentJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Double\"}");


        hr = fs.WriteAllText (store.GetUserPrefsFilePath(), kpszTwoMachinePrefs);
        AssertSucceeded (hr);

        hr = store.Reset ("Apple2e", fs);
        AssertSucceeded (hr);
        Assert::IsFalse (HasMachineOnDisk (fs, store, "Apple2e"));

        hr = store.SaveDelta ("Apple2e", currentJson, defaultJson, fs);
        AssertSucceeded (hr);

        afterSave = ReadMachineOrFail (fs, store, "Apple2e");
        Assert::AreEqual (std::string ("Double"),
                          FindObjectValueForTest (afterSave, "speedMode")->GetString());
    }


    TEST_METHOD (Reset_WhenPrefsFileMissing_WritesNothing)
    {
        InMemoryFileSystem  fs;
        HRESULT             hr = S_OK;
        UserConfigStore     store (L"C:\\Casso");


        hr = store.Reset ("Apple2e", fs);
        AssertSucceeded (hr);

        // Creating a file here would cost a user upgrading from an older build
        // everything they have: LoadAll gates the legacy-file migration on the
        // unified file being absent, so an empty one written here strands the
        // legacy files permanently unread.
        Assert::IsFalse (fs.Exists (store.GetUserPrefsFilePath()));
        Assert::AreEqual (size_t (0), fs.FileCount());
    }


    TEST_METHOD (Reset_FailedWrite_KeepsTheMachineInTheCache)
    {
        InMemoryFileSystem           fs;
        GlobalUserPrefs              prefs;
        JsonValue                    merged;
        UserConfigStore::LoadReport  report;
        HRESULT                      hr     = S_OK;
        UserConfigStore     store (L"C:\\Casso");
        JsonValue           defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Authentic\"}");


        hr = fs.WriteAllText (store.GetUserPrefsFilePath(), kpszTwoMachinePrefs);
        AssertSucceeded (hr);

        hr = store.LoadAll (prefs, fs, report);
        AssertSucceeded (hr);

        hr = fs.SetReadOnlyAttribute (store.GetUserPrefsFilePath(), true);
        AssertSucceeded (hr);

        hr = store.Reset ("Apple2e", fs);
        AssertFailed (hr);

        // The write is what removes the entry, so a failed write leaves it on
        // disk and the cache has to agree. A cache that dropped it anyway
        // answers with the shipped defaults for the rest of the session, and
        // because the cache still holds the OTHER machine, Load's re-read
        // guard never fires to correct it.
        hr = store.Load ("Apple2e", defaultJson, fs, merged);
        AssertSucceeded (hr);
        Assert::AreEqual (std::string ("Maximum"),
                          FindObjectValueForTest (merged, "speedMode")->GetString());
    }


    // LoadAll promises, through the dialog EmulatorShell composes from its
    // result, that a settings file it could not read was not destroyed. That
    // promise has two halves and both are pinned here: the file is moved aside
    // under a stamped name when its bytes are in hand, and saving is refused
    // for as long as an unreadable file is still sitting there.

    TEST_METHOD (LoadAll_CorruptPrefs_MovesTheFileAsideAndKeepsEveryByte)
    {
        InMemoryFileSystem           fs;
        GlobalUserPrefs              prefs;
        UserConfigStore::LoadReport  report;
        std::string                  preservedText;
        HRESULT                      hr            = S_OK;
        UserConfigStore     store (L"C:\\Casso");
        std::string         original = "{\"global\":{\"activeTheme\":\"Retro Terminal\"},}";


        store.SetTimestampSource ([] { return kFixedStamp; });

        hr = fs.WriteAllText (store.GetUserPrefsFilePath(), original);
        AssertSucceeded (hr);

        hr = store.LoadAll (prefs, fs, report);
        AssertFailed (hr);

        // Every byte survived, under a name that ends in .json so the user can
        // open it, and the unreadable original is gone.
        Assert::IsFalse (report.preservedPath.empty());
        Assert::IsTrue (report.preservedPath.ends_with (L".original.json"));
        Assert::IsFalse (fs.Exists (store.GetUserPrefsFilePath()));

        hr = fs.ReadAllText (report.preservedPath, preservedText);
        AssertSucceeded (hr);
        Assert::AreEqual (original, preservedText);
    }


    TEST_METHOD (SaveAll_AfterCorruptPrefsWereMovedAside_WritesNormally)
    {
        InMemoryFileSystem           fs;
        GlobalUserPrefs              prefs;
        UserConfigStore::LoadReport  report;
        std::string                  preservedText;
        HRESULT                      hr            = S_OK;
        UserConfigStore     store (L"C:\\Casso");


        store.SetTimestampSource ([] { return kFixedStamp; });

        hr = fs.WriteAllText (store.GetUserPrefsFilePath(), "{not json at all");
        AssertSucceeded (hr);

        hr = store.LoadAll (prefs, fs, report);
        AssertFailed (hr);

        // Moving the file aside is what buys back the right to write: the
        // unreadable file is no longer there to be overwritten, so the session
        // saves normally instead of being stuck.
        prefs = GlobalUserPrefs {};
        prefs.activeTheme = "DarkModern";

        hr = store.SaveAll (prefs, fs);
        AssertSucceeded (hr);

        hr = fs.ReadAllText (report.preservedPath, preservedText);
        AssertSucceeded (hr);
        Assert::AreEqual (std::string ("{not json at all"), preservedText);
    }


    TEST_METHOD (SaveAll_AfterALoadThatCouldNotMoveTheFileAside_StaysRefused)
    {
        FaultyFileSystem             fs;
        GlobalUserPrefs              prefs;
        GlobalUserPrefs              reloaded;
        UserConfigStore::LoadReport  report;
        HRESULT                      hr       = S_OK;
        UserConfigStore              store (L"C:\\Casso");
        std::string                  original = "{\"global\":{\"activeTheme\":\"Retro Terminal\"}}";


        hr = fs.WriteAllText (store.GetUserPrefsFilePath(), original);
        AssertSucceeded (hr);

        // A read that fails leaves no bytes to copy, so nothing can be moved
        // aside and the original -- which is perfectly good JSON -- stays put.
        // An editor, a backup tool or a virus scanner holding the file is
        // enough, and it lets go again a moment later.
        fs.fFailRead = true;

        hr = store.LoadAll (prefs, fs, report);
        AssertFailed (hr);
        Assert::IsTrue (report.preservedPath.empty());

        hr = store.SaveAll (prefs, fs);
        AssertFailed (hr);

        // The lock clears. The store still holds nothing it read from that
        // file: the caller has since reset prefs to defaults, exactly as
        // EmulatorShell does. Resuming saves here would write those defaults
        // over a global section that was intact the whole time, so the refusal
        // has to outlive the condition that caused it.
        fs.fFailRead = false;
        prefs = GlobalUserPrefs {};

        hr = store.SaveAll (prefs, fs);
        AssertFailed (hr);
        Assert::AreEqual (original, fs.PeekContent (store.GetUserPrefsFilePath()));

        // A load that succeeds is what clears it, because that is the point at
        // which the store holds the file's own contents again.
        hr = store.LoadAll (reloaded, fs, report);
        AssertSucceeded (hr);
        Assert::AreEqual (std::string ("Retro Terminal"), reloaded.activeTheme);

        hr = store.SaveAll (reloaded, fs);
        AssertSucceeded (hr);
    }


    TEST_METHOD (LoadAll_WhenTheOriginalCannotBeDeleted_ReportsNoPreservedPath)
    {
        FaultyFileSystem             fs;
        GlobalUserPrefs              prefs;
        UserConfigStore::LoadReport  report;
        HRESULT                      hr     = S_OK;
        UserConfigStore   store (L"C:\\Casso");


        store.SetTimestampSource ([] { return kFixedStamp; });
        fs.blockedDeletePath = store.GetUserPrefsFilePath();

        hr = fs.WriteAllText (store.GetUserPrefsFilePath(), "{broken");
        AssertSucceeded (hr);

        hr = store.LoadAll (prefs, fs, report);
        AssertFailed (hr);

        // The copy landed but the original stayed, so the move did not finish.
        // Reporting a path here would tell the caller the file is safe to
        // overwrite when it is exactly the file still at risk.
        Assert::IsTrue (report.preservedPath.empty());
        Assert::IsTrue (fs.Exists (store.GetUserPrefsFilePath()));

        // And the copy is taken back out. The original is intact, so the copy
        // protects nothing, and leaving it would stack up one more on every
        // launch for as long as the file stays unreadable and undeletable.
        Assert::AreEqual (size_t (1), fs.FileCount());

        hr = store.SaveAll (prefs, fs);
        AssertFailed (hr);
    }


    TEST_METHOD (SaveDelta_OverACorruptFile_DoesNotDestroyIt)
    {
        InMemoryFileSystem  fs;
        HRESULT             hr          = S_OK;
        UserConfigStore     store (L"C:\\Casso");
        JsonValue           defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Authentic\"}");
        JsonValue           currentJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Double\"}");
        std::string         original    = "{\"global\":{},}";


        hr = fs.WriteAllText (store.GetUserPrefsFilePath(), original);
        AssertSucceeded (hr);

        // A store that never ran LoadAll has no idea the file is corrupt, and
        // this is the path Casso takes during startup before the shell reads
        // anything. It must not write over a file it could not read.
        hr = store.SaveDelta ("Apple2e", currentJson, defaultJson, fs);
        AssertFailed (hr);
        Assert::AreEqual (original, fs.PeekContent (store.GetUserPrefsFilePath()));
    }


    TEST_METHOD (ComposeLoadFailureMessage_SaysWhereTheCopyWentOrThatSavingIsRefused)
    {
        UserConfigStore::LoadReport  movedReport;
        UserConfigStore::LoadReport  stayedReport;
        UserConfigStore::LoadReport  neverWrittenReport;
        std::wstring                 moved;
        std::wstring                 stayed;
        std::wstring                 neverWritten;


        movedReport.hadPrefsFile  = true;
        movedReport.preservedPath = L"C:\\Casso\\UserPrefs.20260903-141530.original.json";
        movedReport.parseDetail   = L"line 2, column 1: trailing comma";

        moved = UserConfigStore::ComposeLoadFailureMessage (
                    L"C:\\Casso", L"C:\\Casso\\UserPrefs.json", movedReport);

        Assert::IsTrue (moved.find (L"UserPrefs.20260903-141530.original.json") != std::wstring::npos);
        Assert::IsTrue (moved.find (L"line 2, column 1") != std::wstring::npos);

        // The old message promised the file was left untouched. It is moved
        // now, so the words that said otherwise must be gone.
        Assert::IsTrue (moved.find (L"left untouched") == std::wstring::npos);

        stayedReport.hadPrefsFile = true;

        stayed = UserConfigStore::ComposeLoadFailureMessage (
                     L"C:\\Casso", L"C:\\Casso\\UserPrefs.json", stayedReport);

        // Nothing was moved, so the message reports the original and says
        // saving is refused rather than implying the session keeps anything.
        Assert::IsTrue (stayed.find (L"UserPrefs.json") != std::wstring::npos);
        Assert::IsTrue (stayed.find (L"not be saved") != std::wstring::npos);

        // No prefs file at all: the failure came from the legacy migration, so
        // pointing at UserPrefs.json would send the user after a file that is
        // not there, and saving is not refused either.
        neverWritten = UserConfigStore::ComposeLoadFailureMessage (
                           L"C:\\Casso", L"C:\\Casso\\UserPrefs.json",
                           neverWrittenReport);

        Assert::IsTrue (neverWritten.find (L"older layout") != std::wstring::npos);
        Assert::IsTrue (neverWritten.find (L"not be saved") == std::wstring::npos);
        Assert::IsTrue (neverWritten.find (L"still where it was") == std::wstring::npos);

        // It must point at the DIRECTORY. There is no UserPrefs.json in this
        // case -- that is why this branch exists -- so printing its path sends
        // the user after a file that is not there.
        Assert::IsTrue (neverWritten.find (L"UserPrefs.json") == std::wstring::npos);
        Assert::IsTrue (neverWritten.find (L"C:\\Casso") != std::wstring::npos);
    }


    TEST_METHOD (Load_WhenMigrationCannotSaveOverACorruptFile_StillSucceeds)
    {
        InMemoryFileSystem           fs;
        GlobalUserPrefs              prefs;
        JsonValue                    merged;
        UserConfigStore::LoadReport  report;
        HRESULT                      hr     = S_OK;
        UserConfigStore     store (L"C:\\Casso");
        JsonValue           defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":2,\"speedMode\":\"Authentic\"}");
        std::string         corrupt     = "{\"global\":{},}";


        hr = fs.WriteAllText (store.GetUserPrefsFilePath(), kpszSeededPrefs);
        AssertSucceeded (hr);

        hr = store.LoadAll (prefs, fs, report);
        AssertSucceeded (hr);

        // The file read cleanly at startup and was hand-edited into garbage
        // since. Loading a machine whose delta needs migrating now cannot
        // write the result back.
        hr = fs.WriteAllText (store.GetUserPrefsFilePath(), corrupt);
        AssertSucceeded (hr);

        // Migration failure is deliberately non-fatal, and it has to stay that
        // way: EmulatorShell answers a failed Load with CHRA, so propagating
        // the refused save would turn an unreadable prefs file into a debug
        // assert -- exactly what the startup path's own banner forbids.
        hr = store.Load ("Apple2e", defaultJson, fs, merged);
        AssertSucceeded (hr);
        Assert::AreEqual (std::string ("Maximum"),
                          FindObjectValueForTest (merged, "speedMode")->GetString());

        // And the file the save refused to touch is still exactly as it was.
        Assert::AreEqual (corrupt, fs.PeekContent (store.GetUserPrefsFilePath()));
    }


    TEST_METHOD (LoadAll_WhenOnlyTheGlobalSectionIsBad_KeepsTheMachineDeltas)
    {
        InMemoryFileSystem           fs;
        GlobalUserPrefs              prefs;
        JsonValue                    machine;
        UserConfigStore::LoadReport  report;
        HRESULT                      hr      = S_OK;
        UserConfigStore     store (L"C:\\Casso");
        std::string         original = "{\"global\":42,\"machines\":{\"Apple2e\":{\"$cassoMachineVersion\":1,\"speedMode\":\"Maximum\"}}}";


        store.SetTimestampSource ([] { return kFixedStamp; });

        hr = fs.WriteAllText (store.GetUserPrefsFilePath(), original);
        AssertSucceeded (hr);

        // The document parses and its machines section is perfectly readable;
        // only the global section is wrong. The whole file is still set aside,
        // because the global is what could not be loaded -- but the deltas were
        // readable, so they must survive into the file that replaces it. Losing
        // them costs the user their slot configuration and remembered disks
        // over a fault in a different section.
        hr = store.LoadAll (prefs, fs, report);
        AssertFailed (hr);
        Assert::IsFalse (report.preservedPath.empty());

        hr = store.SaveAll (prefs, fs);
        AssertSucceeded (hr);

        machine = ReadMachineOrFail (fs, store, "Apple2e");
        Assert::AreEqual (std::string ("Maximum"),
                          FindObjectValueForTest (machine, "speedMode")->GetString());
    }


    // One unreadable legacy file must not cost the user the others. The whole
    // migration used to fail on it, which wrote nothing and deleted nothing --
    // and once anything else created the unified file, LoadAll's migration gate
    // never opened again, so every legacy file was stranded unread.

    TEST_METHOD (LoadAll_WhenOneLegacyFileIsUnreadable_MigratesTheRest)
    {
        InMemoryFileSystem           fs;
        GlobalUserPrefs              prefs;
        JsonValue                    foo;
        UserConfigStore::LoadReport  report;
        HRESULT                      hr     = S_OK;
        std::wstring        baseDir = L"C:\\Casso";
        UserConfigStore     store (baseDir);


        hr = fs.WriteAllText (LegacyGlobalPathForTest (baseDir),
                              "{\"$cassoGlobalPrefsVersion\":1,\"activeTheme\":\"DarkModern\"}");
        AssertSucceeded (hr);
        hr = fs.WriteAllText (LegacyMachinePathForTest (baseDir, "Foo"),
                              "{\"$cassoMachineVersion\":2,\"speedMode\":\"maximum\"}");
        AssertSucceeded (hr);
        hr = fs.WriteAllText (LegacyMachinePathForTest (baseDir, "Bar"), "{ truncated");
        AssertSucceeded (hr);

        hr = store.LoadAll (prefs, fs, report);
        AssertSucceeded (hr);

        // The readable files came across and are gone from disk.
        Assert::AreEqual (std::string ("DarkModern"), prefs.activeTheme);
        Assert::IsTrue (fs.Exists (store.GetUserPrefsFilePath()));
        Assert::IsFalse (fs.Exists (LegacyGlobalPathForTest (baseDir)));
        Assert::IsFalse (fs.Exists (LegacyMachinePathForTest (baseDir, "Foo")));

        foo = ReadMachineOrFail (fs, store, "foo");
        Assert::AreEqual (std::string ("maximum"),
                          FindObjectValueForTest (foo, "speedMode")->GetString());

        // The one that could not be read stays on disk. Casso can do nothing
        // with it, so deleting it would destroy the only copy of whatever the
        // user still has in there.
        Assert::IsTrue (fs.Exists (LegacyMachinePathForTest (baseDir, "Bar")));
        Assert::AreEqual (std::string ("{ truncated"),
                          fs.PeekContent (LegacyMachinePathForTest (baseDir, "Bar")));
    }


    TEST_METHOD (LoadAll_WhenTheLegacyGlobalIsUnreadable_StillMigratesTheMachines)
    {
        InMemoryFileSystem           fs;
        GlobalUserPrefs              prefs;
        JsonValue                    foo;
        UserConfigStore::LoadReport  report;
        HRESULT                      hr     = S_OK;
        std::wstring        baseDir = L"C:\\Casso";
        UserConfigStore     store (baseDir);


        hr = fs.WriteAllText (LegacyGlobalPathForTest (baseDir), "{ truncated");
        AssertSucceeded (hr);
        hr = fs.WriteAllText (LegacyMachinePathForTest (baseDir, "Foo"),
                              "{\"$cassoMachineVersion\":2,\"speedMode\":\"maximum\"}");
        AssertSucceeded (hr);

        hr = store.LoadAll (prefs, fs, report);
        AssertSucceeded (hr);

        foo = ReadMachineOrFail (fs, store, "foo");
        Assert::AreEqual (std::string ("maximum"),
                          FindObjectValueForTest (foo, "speedMode")->GetString());

        Assert::AreEqual (std::string ("Skeuomorphic"), prefs.activeTheme);
        Assert::IsTrue (fs.Exists (LegacyGlobalPathForTest (baseDir)));
    }


    // The review that produced these found the branch's own gate covered only
    // one of two writers, and that three of the paths around it left the store
    // or the sheet out of step with disk. Each test below pins one of those.

    TEST_METHOD (SaveDelta_WhenTheWriteIsRefused_KeepsTheOldDelta)
    {
        FaultyFileSystem             fs;
        GlobalUserPrefs              prefs;
        JsonValue                    merged;
        UserConfigStore::LoadReport  report;
        HRESULT                      hr          = S_OK;
        UserConfigStore              store (L"C:\\Casso");
        JsonValue                    defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Authentic\"}");
        JsonValue                    currentJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Double\"}");


        hr = fs.WriteAllText (store.GetUserPrefsFilePath(), kpszSeededPrefs);
        AssertSucceeded (hr);

        hr = store.LoadAll (prefs, fs, report);
        AssertSucceeded (hr);

        // The file becomes unreadable behind the store's back, so the save is
        // refused. The cache has to fall back with it: keeping the new delta
        // makes every later read answer with a value that never reached disk.
        fs.fFailRead = true;

        hr = store.SaveDelta ("Apple2e", currentJson, defaultJson, fs);
        AssertFailed (hr);

        fs.fFailRead = false;

        hr = store.Load ("Apple2e", defaultJson, fs, merged);
        AssertSucceeded (hr);
        Assert::AreEqual (std::string ("Maximum"),
                          FindObjectValueForTest (merged, "speedMode")->GetString());
    }


    TEST_METHOD (Load_WhenOnlyTheGlobalIsBad_StillAnswersAHelperStore)
    {
        InMemoryFileSystem  fs;
        JsonValue           merged;
        HRESULT             hr          = S_OK;
        UserConfigStore     store (L"C:\\Casso");
        JsonValue           defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Authentic\"}");
        std::string         original    = "{\"global\":42,\"machines\":{\"Apple2e\":{\"$cassoMachineVersion\":1,\"speedMode\":\"Maximum\"}}}";


        hr = fs.WriteAllText (store.GetUserPrefsFilePath(), original);
        AssertSucceeded (hr);

        // A store that never ran LoadAll -- Casso builds several during
        // startup to read a remembered disk or fold a machine delta. The
        // global section is the only thing wrong here, and it is not what this
        // caller came for, so failing over it would cost the machine's
        // overrides for the whole launch.
        hr = store.Load ("Apple2e", defaultJson, fs, merged);
        AssertSucceeded (hr);
        Assert::AreEqual (std::string ("Maximum"),
                          FindObjectValueForTest (merged, "speedMode")->GetString());
    }


    TEST_METHOD (LoadAll_WhenALegacyFileIsSkipped_ReportsItForTheUser)
    {
        InMemoryFileSystem           fs;
        GlobalUserPrefs              prefs;
        UserConfigStore::LoadReport  report;
        std::wstring                 message;
        HRESULT                      hr      = S_OK;
        std::wstring                 baseDir = L"C:\\Casso";
        UserConfigStore              store (baseDir);


        hr = fs.WriteAllText (LegacyMachinePathForTest (baseDir, "Foo"),
                              "{\"$cassoMachineVersion\":2}");
        AssertSucceeded (hr);
        hr = fs.WriteAllText (LegacyMachinePathForTest (baseDir, "Bar"), "{ truncated");
        AssertSucceeded (hr);

        hr = store.LoadAll (prefs, fs, report);
        AssertSucceeded (hr);

        // Reporting success while one file did not come across is the whole
        // hazard: the unified file now exists, so the migration gate never
        // opens again and nothing would ever mention Bar.
        Assert::AreEqual (size_t (1), report.skippedLegacyFiles.size());

        message = UserConfigStore::ComposeSkippedLegacyMessage (baseDir, report);
        Assert::IsFalse (message.empty());
        Assert::IsTrue (message.find (report.skippedLegacyFiles[0]) != std::wstring::npos);
    }


    TEST_METHOD (ComposeSkippedLegacyMessage_IsEmptyWhenNothingWasSkipped)
    {
        UserConfigStore::LoadReport  report;


        // The caller shows whatever comes back, so a clean migration has to
        // produce nothing rather than a message about no files.
        Assert::IsTrue (UserConfigStore::ComposeSkippedLegacyMessage (
                            L"C:\\Casso", report).empty());
    }


    TEST_METHOD (Load_AfterATransientReadFailure_GoesBackForTheFile)
    {
        FaultyFileSystem             fs;
        GlobalUserPrefs              prefs;
        JsonValue                    merged;
        UserConfigStore::LoadReport  report;
        HRESULT                      hr          = S_OK;
        UserConfigStore              store (L"C:\\Casso");
        JsonValue                    defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":1,\"speedMode\":\"Authentic\"}");


        hr = fs.WriteAllText (store.GetUserPrefsFilePath(), kpszSeededPrefs);
        AssertSucceeded (hr);

        fs.fFailRead = true;

        hr = store.LoadAll (prefs, fs, report);
        AssertFailed (hr);

        // The read never happened, so the store established nothing about the
        // document. Once the lock clears a machine load has to go and get it:
        // treating the failed attempt as "already read" left every machine on
        // shipped defaults for the rest of the session over a readable file.
        fs.fFailRead = false;

        hr = store.Load ("Apple2e", defaultJson, fs, merged);
        AssertSucceeded (hr);
        Assert::AreEqual (std::string ("Maximum"),
                          FindObjectValueForTest (merged, "speedMode")->GetString());
    }

    TEST_METHOD (Merge_InternalDeviceTheMachineLacks_IsNotAdded)
    {
        JsonValue  m;



        JsonValue d = ParseOrFail (R"JSON({
            "internalDevices": [
                { "type": "apple2e-family-keyboard" }
            ]
        })JSON");

        //  A file asking for hardware this machine does not have.
        JsonValue u = ParseOrFail (R"JSON({
            "internalDevices": [
                { "type": "apple2e-family-keyboard" },
                { "type": "apple2-family-keyboard" }
            ]
        })JSON");

        m = UserConfigStore::MergeJson (d, u);

        JsonValue expected = ParseOrFail (R"JSON({
            "internalDevices": [
                { "type": "apple2e-family-keyboard" }
            ]
        })JSON");

        Assert::IsTrue (UserConfigStore::AreJsonEqual (expected, m),
                        L"a device the machine lacks must not appear because a file named it");
    }


    TEST_METHOD (Merge_InternalDeviceCapabilityFlag_IsNotTheUsersToChange)
    {
        JsonValue  m;



        JsonValue d = ParseOrFail (R"JSON({
            "internalDevices": [
                { "type": "apple2-family-speaker", "capabilityFlag": "platform-locked" }
            ]
        })JSON");

        //  Soldered in, and a file claiming otherwise does not make it a card.
        JsonValue u = ParseOrFail (R"JSON({
            "internalDevices": [
                { "type": "apple2-family-speaker", "capabilityFlag": "optional" }
            ]
        })JSON");

        m = UserConfigStore::MergeJson (d, u);

        Assert::IsTrue (UserConfigStore::AreJsonEqual (d, m),
                        L"the machine's own entry stands when the user changed more than enablement");
    }


    TEST_METHOD (Merge_SlotTheUserAdded_IsStillHonored)
    {
        JsonValue  m;



        JsonValue d = ParseOrFail (R"JSON({
            "slots": [
                { "slot": 6, "device": "disk-ii" }
            ]
        })JSON");

        //  A card in a slot the shipped config left empty IS the owner's call,
        //  so the tightening above must not have caught slots with it.
        JsonValue u = ParseOrFail (R"JSON({
            "slots": [
                { "slot": 6, "device": "disk-ii" },
                { "slot": 4, "device": "mockingboard-c" }
            ]
        })JSON");

        m = UserConfigStore::MergeJson (d, u);

        Assert::IsTrue (UserConfigStore::AreJsonEqual (u, m),
                        L"a user-added slot card must survive the merge");
    }


    //  An entry with ports alone, as one typed in a text editor has, is the
    //  shipped card with those ports.
    TEST_METHOD (Merge_SettingsWithNoCardOrEnablement_ApplyToTheShippedCard)
    {
        JsonValue  m;



        JsonValue d = ParseOrFail (R"JSON({
            "slots": [
                { "slot": 2, "device": "super-serial" }
            ]
        })JSON");

        JsonValue u = ParseOrFail (R"JSON({
            "slots": [
                { "slot": 2, "ports": ["modem"] }
            ]
        })JSON");

        JsonValue expected = ParseOrFail (R"JSON({
            "slots": [
                { "slot": 2, "device": "super-serial", "enabled": true, "ports": ["modem"] }
            ]
        })JSON");

        m = UserConfigStore::MergeJson (d, u);

        Assert::IsTrue (UserConfigStore::AreJsonEqual (expected, m), L"the card stays, with the user's ports");
    }


    TEST_METHOD (Merge_EnablementForASlotTheMachineLacks_IsDropped)
    {
        JsonValue  m;



        JsonValue d = ParseOrFail (R"JSON({
            "slots": [
                { "slot": 4, "device": "mockingboard-c" },
                { "slot": 6, "device": "disk-ii" }
            ]
        })JSON");

        //  An enablement saved for a card in slot 3, which this machine's
        //  config does not have, with no device or ROM of its own.
        JsonValue u = ParseOrFail (R"JSON({
            "slots": [
                { "slot": 3, "enabled": true }
            ]
        })JSON");

        m = UserConfigStore::MergeJson (d, u);

        Assert::IsTrue (UserConfigStore::AreJsonEqual (d, m),
                        L"an enablement with no card must not become a slot entry");
    }


    TEST_METHOD (Merge_ChangesToACardNoLongerShipped_AreDropped)
    {
        JsonValue  m;



        JsonValue d = ParseOrFail (R"JSON({
            "slots": [
                { "slot": 6, "device": "disk-ii" }
            ]
        })JSON");

        //  Saved when slot 7 shipped a SCSI card, so only the changes were
        //  kept and the device was left out.
        JsonValue u = ParseOrFail (R"JSON({
            "slots": [
                { "slot": 6, "device": "disk-ii" },
                { "slot": 7, "enabled": true, "ports": [ "", "" ] }
            ]
        })JSON");

        JsonValue expected = ParseOrFail (R"JSON({
            "slots": [
                { "slot": 6, "device": "disk-ii" }
            ]
        })JSON");

        m = UserConfigStore::MergeJson (d, u);

        Assert::IsTrue (UserConfigStore::AreJsonEqual (expected, m),
                        L"a slot entry without a device or ROM must not survive the merge");
    }


    //  Saves one ui pref into a machine's block the way the shell does:
    //  splice into $cassoUiPrefs, then SaveDelta. The game-port adapter key is
    //  what builds before the Joyport setting went global wrote here.
    static void SaveUiPref (InMemoryFileSystem & fs, UserConfigStore & store,
                            const std::string & machine, const char * key, const char * token)
    {
        JsonValue  defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":1}");
        JsonValue  merged;
        JsonValue  updated;

        AssertSucceeded (store.Load (machine, defaultJson, fs, merged));
        updated = UserConfigStore::SpliceUiPrefs (merged, { { key, JsonValue (std::string (token)) } });
        AssertSucceeded (store.SaveDelta (machine, updated, defaultJson, fs));
    }


    TEST_METHOD (GamePortAdapter_NoneIsTheDefaultAndIsNotStored)
    {
        InMemoryFileSystem  fs;
        UserConfigStore     store (L"C:\\Casso\\User");

        SaveUiPref (fs, store, "Apple2e", "gamePortAdapter", "none");

        Assert::IsTrue (MachineTextOrFail (fs, store, "Apple2e").find ("gamePortAdapter") == std::string::npos,
                        L"a machine with no adapter carries no key for it");
    }


    //  Nothing writes the per-machine key now, and nothing drops it either:
    //  a later save of the machine's block leaves it as an older build wrote
    //  it, so that build still finds its setting.
    TEST_METHOD (GamePortAdapter_ALegacyKeySurvivesALaterSaveUntouched)
    {
        InMemoryFileSystem  fs;
        UserConfigStore     store (L"C:\\Casso\\User");
        std::string         text;



        SaveUiPref (fs, store, "Apple2e", "gamePortAdapter", "siriusJoyport");
        SaveUiPref (fs, store, "Apple2e", "speedMode",       "maximum");

        text = MachineTextOrFail (fs, store, "Apple2e");

        Assert::IsTrue (text.find ("siriusJoyport") != std::string::npos, L"the //e's legacy key is still there");
        Assert::IsTrue (text.find ("maximum")       != std::string::npos, L"beside the pref the later save wrote");
    }


    //  Two stores over one file stand in for two running instances: the
    //  second writes an update record after the first has loaded, and the
    //  first reads it back without reloading.
    TEST_METHOD (ReadGlobalPrefs_SeesTheUpdateRecordAnotherInstanceWrote)
    {
        InMemoryFileSystem           fs;
        UserConfigStore              waiter (L"C:\\Casso\\User");
        UserConfigStore              holder (L"C:\\Casso\\User");
        GlobalUserPrefs              waiterPrefs;
        GlobalUserPrefs              holderPrefs;
        GlobalUserPrefs              read;
        UserConfigStore::LoadReport  report;



        AssertSucceeded (waiter.LoadAll (waiterPrefs, fs, report));
        AssertSucceeded (waiter.SaveAll (waiterPrefs, fs));
        AssertSucceeded (holder.LoadAll (holderPrefs, fs, report));

        holderPrefs.lastUpdateCheckUtc = 1790000000;
        holderPrefs.latestKnownVersion = "1.31.0";
        holderPrefs.skippedVersion     = "1.30.5";
        AssertSucceeded (holder.SaveUpdateFields (holderPrefs, fs));

        AssertSucceeded (waiter.ReadGlobalPrefs (fs, read));

        Assert::AreEqual ((long long) 1790000000, (long long) read.lastUpdateCheckUtc);
        Assert::AreEqual (std::string ("1.31.0"), read.latestKnownVersion);
        Assert::AreEqual (std::string ("1.30.5"), read.skippedVersion);
        Assert::AreEqual ((long long) 0, (long long) waiterPrefs.lastUpdateCheckUtc, L"the loaded prefs are not touched");
    }


    TEST_METHOD (ReadGlobalPrefs_UnreadableFileFailsAndStaysWhereItIs)
    {
        InMemoryFileSystem  fs;
        UserConfigStore     store (L"C:\\Casso\\User");
        GlobalUserPrefs     read;
        std::string         text;
        HRESULT             hr = S_OK;



        AssertSucceeded (fs.WriteAllText (store.GetUserPrefsFilePath(), "{ not json"));

        hr = store.ReadGlobalPrefs (fs, read);

        Assert::IsTrue  (FAILED (hr), L"a file that will not parse is a failed read");
        AssertSucceeded (fs.ReadAllText (store.GetUserPrefsFilePath(), text));
        Assert::AreEqual (std::string ("{ not json"), text, L"and is not moved aside");
    }


    TEST_METHOD (ReadGlobalPrefs_MissingFileFails)
    {
        InMemoryFileSystem  fs;
        UserConfigStore     store (L"C:\\Casso\\User");
        GlobalUserPrefs     read;
        HRESULT             hr = S_OK;



        hr = store.ReadGlobalPrefs (fs, read);

        Assert::IsTrue  (FAILED (hr));
        Assert::IsFalse (fs.Exists (store.GetUserPrefsFilePath()), L"a read writes nothing");
    }


    TEST_METHOD (AnUpdatesNewCardIsMergedWithTheUsersChange)
    {
        InMemoryFileSystem  fs;
        JsonValue           merged;
        std::string         text;
        HRESULT             hr       = S_OK;



        SaveCardChange (fs);

        {
            UserConfigStore  store (L"C:\\Casso");



            hr = store.Load ("Apple2e", ParseOrFail (s_kpszStockWithSerial), fs, merged);
            AssertSucceeded (hr);

            Assert::AreEqual (std::string (R"([{"slot":4,"device":"mockingboard","enabled":false},{"slot":5,"device":"super-serial-card"}])"), GetSlotsText (merged));
            Assert::IsTrue   (store.GetCardConflicts ("Apple2e").empty(), L"no conflict");
        }

        hr = fs.ReadAllText (L"C:\\Casso\\UserPrefs.json", text);
        AssertSucceeded (hr);
        Assert::IsTrue (text.find ("super-serial-card") != std::string::npos, L"the merge is saved with the new stock cards");
    }


    TEST_METHOD (ASlotBothChangedIsAConflictUntilResolved)
    {
        InMemoryFileSystem  fs;
        JsonValue           merged;
        JsonValue           stock    = ParseOrFail (s_kpszStockWithSerialInSlot4);
        std::string         before;
        std::string         after;
        HRESULT             hr       = S_OK;



        SaveCardChange (fs);

        hr = fs.ReadAllText (L"C:\\Casso\\UserPrefs.json", before);
        AssertSucceeded (hr);

        {
            UserConfigStore  store (L"C:\\Casso");



            hr = store.Load ("Apple2e", stock, fs, merged);
            AssertSucceeded (hr);

            Assert::AreEqual (std::string (R"([{"slot":4,"device":"mockingboard","enabled":false}])"), GetSlotsText (merged), L"the user's card until resolved");
            Assert::AreEqual (size_t (1), store.GetCardConflicts ("Apple2e").size());

            hr = fs.ReadAllText (L"C:\\Casso\\UserPrefs.json", after);
            AssertSucceeded (hr);
            Assert::AreEqual (before, after, L"nothing saved before the user picks");

            hr = store.ResolveCards ("Apple2e", stock, { true }, fs, merged);
            AssertSucceeded (hr);

            Assert::AreEqual (std::string (R"([{"slot":4,"device":"super-serial-card"}])"), GetSlotsText (merged));
        }

        {
            UserConfigStore  store (L"C:\\Casso");



            hr = store.Load ("Apple2e", stock, fs, merged);
            AssertSucceeded (hr);

            Assert::AreEqual (std::string (R"([{"slot":4,"device":"super-serial-card"}])"), GetSlotsText (merged), L"the pick is saved");
            Assert::IsTrue   (store.GetCardConflicts ("Apple2e").empty());
        }
    }


    TEST_METHOD (AConflictResolvedWithNoPicksKeepsTheUsersCard)
    {
        InMemoryFileSystem  fs;
        JsonValue           merged;
        JsonValue           stock    = ParseOrFail (s_kpszStockWithSerialInSlot4);
        HRESULT             hr       = S_OK;



        SaveCardChange (fs);

        {
            UserConfigStore  store (L"C:\\Casso");



            hr = store.ResolveCards ("Apple2e", stock, {}, fs, merged);
            AssertSucceeded (hr);
        }

        {
            UserConfigStore  store (L"C:\\Casso");



            hr = store.Load ("Apple2e", stock, fs, merged);
            AssertSucceeded (hr);

            Assert::AreEqual (std::string (R"([{"slot":4,"device":"mockingboard","enabled":false}])"), GetSlotsText (merged));
            Assert::IsTrue   (store.GetCardConflicts ("Apple2e").empty(), L"the conflict is settled");
        }
    }


private:

    static constexpr const char *  s_kpszStock                   = R"({"$cassoMachineVersion":1,"slots":[{"slot":4,"device":"mockingboard"}]})";
    static constexpr const char *  s_kpszStockWithSerial         = R"({"$cassoMachineVersion":1,"slots":[{"slot":4,"device":"mockingboard"},{"slot":5,"device":"super-serial-card"}]})";
    static constexpr const char *  s_kpszStockWithSerialInSlot4  = R"({"$cassoMachineVersion":1,"slots":[{"slot":4,"device":"super-serial-card"}]})";


    //  The user turns off the stock Mockingboard in slot 4, and the change is
    //  saved.
    static void SaveCardChange (InMemoryFileSystem & fs)
    {
        UserConfigStore  store (L"C:\\Casso");
        HRESULT          hr    = S_OK;



        hr = store.SaveDelta ("Apple2e",
                              ParseOrFail (R"({"$cassoMachineVersion":1,"slots":[{"slot":4,"device":"mockingboard","enabled":false}]})"),
                              ParseOrFail (s_kpszStock),
                              fs);
        AssertSucceeded (hr);
    }


    static std::string GetSlotsText (const JsonValue & root)
    {
        const JsonValue  * slots = nullptr;



        Assert::IsTrue (root.HasArray ("slots", slots), L"slots");

        return JsonWriter::Write (*slots);
    }


    // Edits of the kind each window makes ahead of its OK, and one change
    // that neither window makes.
    static void EditMachineConfigFields (GlobalUserPrefs & prefs)
    {
        prefs.crtOverrides["color/color"].brightness = 0.25f;
        prefs.colorMonitorTextMode                   = ColorMonitorTextMode::Amber;
        prefs.printOutputDpi                         = 288;
        prefs.printerAudioEnabled                    = false;
    }


    static void EditSettingsFields (GlobalUserPrefs & prefs)
    {
        prefs.screenshotMode     = "crt";
        prefs.screenshotSaveFile = false;
        prefs.screenshotFolder   = "C:\\Shots";
    }


    static GlobalUserPrefs SaveAndReload (UserConfigStore & store, const GlobalUserPrefs & prefs, InMemoryFileSystem & fs)
    {
        GlobalUserPrefs  reloaded;
        HRESULT          hr = store.SaveAll (prefs, fs);



        AssertSucceeded (hr);

        hr = store.ReadGlobalPrefs (fs, reloaded);
        AssertSucceeded (hr);

        return reloaded;
    }


    TEST_METHOD (UnsavedMachineConfigEdits_AreNotWrittenByASave)
    {
        InMemoryFileSystem  fs;
        UserConfigStore     store (L"C:\\Casso");
        GlobalUserPrefs     prefs;
        GlobalUserPrefs     baseline;
        GlobalUserPrefs     reloaded;
        std::string         liveBefore;



        store.SetUnsavedEdits (PrefsWindow::MachineConfig, baseline);

        EditMachineConfigFields (prefs);
        EditSettingsFields      (prefs);
        prefs.activeTheme = "DarkModern";
        liveBefore        = JsonWriter::Write (prefs.ToJson());

        reloaded = SaveAndReload (store, prefs, fs);

        Assert::IsFalse (reloaded.HasMachineConfigEdits (baseline), L"the baseline's CRT, text color and printing values are written");
        Assert::IsFalse (reloaded.HasSettingsEdits (prefs),         L"the Settings window has no baseline, so its fields are the caller's");
        Assert::AreEqual (std::string ("DarkModern"), reloaded.activeTheme);
        Assert::AreEqual (liveBefore, JsonWriter::Write (prefs.ToJson()), L"the caller's preferences are as they were");
    }


    TEST_METHOD (UnsavedSettingsEdits_AreNotWrittenByASave)
    {
        InMemoryFileSystem  fs;
        UserConfigStore     store (L"C:\\Casso");
        GlobalUserPrefs     prefs;
        GlobalUserPrefs     baseline;
        GlobalUserPrefs     reloaded;



        store.SetUnsavedEdits (PrefsWindow::Settings, baseline);

        EditMachineConfigFields (prefs);
        EditSettingsFields      (prefs);

        reloaded = SaveAndReload (store, prefs, fs);

        Assert::IsFalse (reloaded.HasSettingsEdits (baseline),   L"the baseline's Screenshots values are written");
        Assert::IsFalse (reloaded.HasMachineConfigEdits (prefs), L"the Machine configuration fields are the caller's");
    }


    TEST_METHOD (UnsavedEditsOfBothWindows_AreNotWrittenByASave)
    {
        InMemoryFileSystem  fs;
        UserConfigStore     store (L"C:\\Casso");
        GlobalUserPrefs     prefs;
        GlobalUserPrefs     machineBaseline;
        GlobalUserPrefs     settingsBaseline;
        GlobalUserPrefs     reloaded;



        machineBaseline.printOutputDpi    = 288;
        settingsBaseline.screenshotFolder = "C:\\Before";

        store.SetUnsavedEdits (PrefsWindow::MachineConfig, machineBaseline);
        store.SetUnsavedEdits (PrefsWindow::Settings,      settingsBaseline);

        EditMachineConfigFields (prefs);
        EditSettingsFields      (prefs);
        prefs.masterVolume = 0.5f;

        reloaded = SaveAndReload (store, prefs, fs);

        Assert::IsFalse (reloaded.HasMachineConfigEdits (machineBaseline));
        Assert::IsFalse (reloaded.HasSettingsEdits (settingsBaseline));
        Assert::AreEqual (0.5f, reloaded.masterVolume);
    }


    TEST_METHOD (ClearedUnsavedEdits_AreWrittenByTheNextSave)
    {
        InMemoryFileSystem  fs;
        UserConfigStore     store (L"C:\\Casso");
        GlobalUserPrefs     prefs;
        GlobalUserPrefs     baseline;
        GlobalUserPrefs     reloaded;



        store.SetUnsavedEdits (PrefsWindow::MachineConfig, baseline);
        store.SetUnsavedEdits (PrefsWindow::Settings,      baseline);

        EditMachineConfigFields (prefs);
        EditSettingsFields      (prefs);

        store.ClearUnsavedEdits (PrefsWindow::MachineConfig);
        reloaded = SaveAndReload (store, prefs, fs);

        Assert::IsFalse (reloaded.HasMachineConfigEdits (prefs), L"the cleared window's edits are written");
        Assert::IsFalse (reloaded.HasSettingsEdits (baseline),   L"the other window's are not");

        store.ClearUnsavedEdits (PrefsWindow::Settings);
        reloaded = SaveAndReload (store, prefs, fs);

        Assert::IsFalse (reloaded.HasSettingsEdits (prefs));
    }


    // A machine save writes the global section from the loaded preferences,
    // so it must not write a window's unsaved edits either.
    TEST_METHOD (UnsavedEdits_AreNotWrittenByAMachineSave)
    {
        InMemoryFileSystem           fs;
        UserConfigStore              store (L"C:\\Casso");
        UserConfigStore::LoadReport  report;
        GlobalUserPrefs              prefs;
        GlobalUserPrefs              baseline;
        GlobalUserPrefs              reloaded;
        HRESULT                      hr          = S_OK;
        JsonValue                    defaultJson = ParseOrFail ("{\"$cassoMachineVersion\":2,\"speedMode\":\"authentic\"}");
        JsonValue                    currentJson = ParseOrFail ("{\"$cassoMachineVersion\":2,\"speedMode\":\"maximum\"}");



        hr = store.LoadAll (prefs, fs, report);
        AssertSucceeded (hr);

        baseline = prefs;
        store.SetUnsavedEdits (PrefsWindow::MachineConfig, baseline);
        store.SetUnsavedEdits (PrefsWindow::Settings,      baseline);

        EditMachineConfigFields (prefs);
        EditSettingsFields      (prefs);
        prefs.activeTheme = "DarkModern";

        hr = store.SaveDelta ("Apple //e Enhanced", currentJson, defaultJson, fs);
        AssertSucceeded (hr);

        hr = store.ReadGlobalPrefs (fs, reloaded);
        AssertSucceeded (hr);

        Assert::AreEqual (std::string ("DarkModern"), reloaded.activeTheme, L"the machine save wrote the global section");
        Assert::IsFalse (reloaded.HasMachineConfigEdits (baseline));
        Assert::IsFalse (reloaded.HasSettingsEdits (baseline));
    }
};
