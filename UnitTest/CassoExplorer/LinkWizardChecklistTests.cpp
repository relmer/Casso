#include "Pch.h"
#include "../EhmTestHelper.h"
#include "CassoExplorer/Model/CassoExplorerPrefs.h"
#include "CassoExplorer/Model/LinkWizardChecklist.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardChecklistTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (LinkWizardChecklistTests)
{
public:

    static JsonValue MakeObject (std::vector<std::pair<std::string, JsonValue>> fields)
    {
        return JsonValue (std::move (fields));
    }



    TEST_METHOD (Defaults_AreAnAppleIIeWithNothingChecked)
    {
        LinkWizardChecklist  checklist;

        Assert::IsTrue  (checklist.model == AppleModel::AppleIIe);
        Assert::IsFalse (checklist.hasSuperSerialCard);
        Assert::AreEqual (2, checklist.sscSlot);
        Assert::IsFalse (checklist.hasBuiltInSerial);
        Assert::AreEqual (2, checklist.iicPort);
        Assert::IsFalse (checklist.hasNullModemCable);
        Assert::IsFalse (checklist.hasWifiModem);
        Assert::IsFalse (checklist.hasAudioCable);
        Assert::IsFalse (checklist.hasUthernet2);
        Assert::AreEqual (3, checklist.uthernet2Slot);
        Assert::IsFalse (checklist.hasUthernet);
        Assert::AreEqual (3, checklist.uthernetSlot);
        Assert::IsFalse (checklist.hasAdtProDisk);
        Assert::IsFalse (checklist.hasBlank525);
        Assert::IsFalse (checklist.hasBlank35);
        Assert::IsFalse (checklist.hasFloppyEmulator);
        Assert::IsFalse (checklist.hasStorageCard);
        Assert::IsFalse (checklist.hasDiskWriter);
        Assert::IsFalse (checklist.hasSosDisk);
        Assert::IsTrue  (checklist.sosDiskPath.empty());
    }



    TEST_METHOD (Json_RoundTrip_RestoresEveryField)
    {
        LinkWizardChecklist  saved;
        LinkWizardChecklist  loaded;

        saved.model              = AppleModel::AppleIIgs;
        saved.hasSuperSerialCard = true;
        saved.sscSlot            = 5;
        saved.hasBuiltInSerial   = true;
        saved.hasNullModemCable  = true;
        saved.hasWifiModem       = true;
        saved.hasAudioCable      = true;
        saved.hasUthernet2       = true;
        saved.uthernet2Slot      = 6;
        saved.hasUthernet        = true;
        saved.uthernetSlot       = 7;
        saved.hasAdtProDisk      = true;
        saved.hasBlank525        = true;
        saved.hasBlank35         = true;
        saved.hasFloppyEmulator  = true;
        saved.hasStorageCard     = true;
        saved.hasDiskWriter      = true;
        saved.hasSosDisk         = true;
        saved.sosDiskPath        = L"C:\\Disks\\SOS 1.3.dsk";

        AssertSucceeded (loaded.FromJson (saved.ToJson()));

        Assert::IsTrue (loaded == saved);
    }



    TEST_METHOD (Json_StorageCardAlone_RoundTrips)
    {
        LinkWizardChecklist  saved;
        LinkWizardChecklist  loaded;

        saved.hasStorageCard = true;

        AssertSucceeded (loaded.FromJson (saved.ToJson()));

        Assert::IsTrue  (loaded.hasStorageCard);
        Assert::IsFalse (loaded.hasFloppyEmulator);
    }



    TEST_METHOD (Json_EveryModel_RoundTrips)
    {
        for (AppleModel model : { AppleModel::AppleII, AppleModel::AppleIIe, AppleModel::AppleIIc, AppleModel::AppleIIcPlus, AppleModel::AppleIIgs, AppleModel::Apple3 })
        {
            LinkWizardChecklist  saved;
            LinkWizardChecklist  loaded;

            saved.model = model;

            AssertSucceeded (loaded.FromJson (saved.ToJson()));

            Assert::IsTrue (loaded.model == model);
        }
    }



    TEST_METHOD (Json_ModelKeys_AreTheDocumentedStrings)
    {
        Assert::AreEqual ("apple2",       LinkWizardChecklist::GetModelKey (AppleModel::AppleII));
        Assert::AreEqual ("apple2e",      LinkWizardChecklist::GetModelKey (AppleModel::AppleIIe));
        Assert::AreEqual ("apple2c",      LinkWizardChecklist::GetModelKey (AppleModel::AppleIIc));
        Assert::AreEqual ("apple2cPlus",  LinkWizardChecklist::GetModelKey (AppleModel::AppleIIcPlus));
        Assert::AreEqual ("apple2gs",     LinkWizardChecklist::GetModelKey (AppleModel::AppleIIgs));
        Assert::AreEqual ("apple3",       LinkWizardChecklist::GetModelKey (AppleModel::Apple3));
    }



    TEST_METHOD (Json_UnknownModel_ReadsAsTheDefault)
    {
        LinkWizardChecklist  loaded;
        JsonValue            json = MakeObject ({ { "model", JsonValue (std::string ("apple1")) } });

        loaded.model = AppleModel::Apple3;

        AssertSucceeded (loaded.FromJson (json));

        Assert::IsTrue (loaded.model == LinkWizardChecklist().model);
    }



    TEST_METHOD (Json_SlotOutsideOneToSeven_ReadsAsTheDefault)
    {
        for (double badSlot : { 0.0, 8.0, -1.0, 99.0 })
        {
            LinkWizardChecklist  loaded;
            JsonValue            json = MakeObject ({ { "sscSlot",       JsonValue (badSlot) },
                                                      { "uthernet2Slot", JsonValue (badSlot) },
                                                      { "uthernetSlot",  JsonValue (badSlot) } });

            loaded.sscSlot       = 6;
            loaded.uthernet2Slot = 6;
            loaded.uthernetSlot  = 6;

            AssertSucceeded (loaded.FromJson (json));

            Assert::AreEqual (LinkWizardChecklist::kDefaultSscSlot,      loaded.sscSlot);
            Assert::AreEqual (LinkWizardChecklist::kDefaultUthernetSlot, loaded.uthernet2Slot);
            Assert::AreEqual (LinkWizardChecklist::kDefaultUthernetSlot, loaded.uthernetSlot);
        }
    }



    TEST_METHOD (Json_IIcPort1_RoundTrips)
    {
        LinkWizardChecklist  saved;
        LinkWizardChecklist  loaded;

        saved.iicPort = 1;

        AssertSucceeded (loaded.FromJson (saved.ToJson()));

        Assert::AreEqual (1, loaded.iicPort);
    }



    TEST_METHOD (Json_IIcPortOutsideOneAndTwo_ReadsAsTheDefault)
    {
        for (double badPort : { 0.0, 3.0, -1.0 })
        {
            LinkWizardChecklist  loaded;
            JsonValue            json = MakeObject ({ { "iicPort", JsonValue (badPort) } });

            loaded.iicPort = 1;

            AssertSucceeded (loaded.FromJson (json));

            Assert::AreEqual (LinkWizardChecklist::kDefaultIIcPort, loaded.iicPort);
        }
    }



    TEST_METHOD (Json_SlotBounds_AreAccepted)
    {
        LinkWizardChecklist  loaded;
        JsonValue            json = MakeObject ({ { "sscSlot",      JsonValue (1.0) },
                                                  { "uthernetSlot", JsonValue (7.0) } });

        AssertSucceeded (loaded.FromJson (json));

        Assert::AreEqual (1, loaded.sscSlot);
        Assert::AreEqual (7, loaded.uthernetSlot);
    }



    TEST_METHOD (Json_MissingKeys_LeaveTheFieldsAlone)
    {
        LinkWizardChecklist  loaded;

        loaded.hasWifiModem = true;
        loaded.sscSlot      = 4;

        AssertSucceeded (loaded.FromJson (MakeObject ({})));

        Assert::IsTrue   (loaded.hasWifiModem);
        Assert::AreEqual (4, loaded.sscSlot);
    }



    TEST_METHOD (Json_WrongType_LeavesTheFieldAlone)
    {
        LinkWizardChecklist  loaded;
        JsonValue            json = MakeObject ({ { "wifiModem", JsonValue (std::string ("yes")) } });

        AssertSucceeded (loaded.FromJson (json));

        Assert::IsFalse (loaded.hasWifiModem);
    }



    TEST_METHOD (Json_NotAnObject_FailsWithInvalidArg)
    {
        LinkWizardChecklist  loaded;

        Assert::AreEqual (E_INVALIDARG, loaded.FromJson (JsonValue (true)));
        Assert::IsTrue   (loaded == LinkWizardChecklist());
    }



    TEST_METHOD (Equality_DiffersByAnyField)
    {
        LinkWizardChecklist  a;
        LinkWizardChecklist  b;

        Assert::IsTrue (a == b);

        b.hasDiskWriter = true;

        Assert::IsFalse (a == b);
    }



    TEST_METHOD (Prefs_DefaultChecklist_IsNotWritten)
    {
        CassoExplorerPrefs  prefs;
        std::string         text;

        AssertSucceeded (prefs.ToText (text));

        Assert::IsTrue (text.find ("linkWizard") == std::string::npos);
    }



    TEST_METHOD (Prefs_ChangedChecklist_RoundTripsThroughPrefsJson)
    {
        CassoExplorerPrefs  saved;
        CassoExplorerPrefs  loaded;

        saved.linkWizard.model             = AppleModel::AppleIIcPlus;
        saved.linkWizard.hasNullModemCable = true;
        saved.linkWizard.hasBlank35        = true;
        saved.linkWizard.sosDiskPath       = L"C:\\Disks\\sos.dsk";

        AssertSucceeded (loaded.FromJson (saved.ToJson()));

        Assert::IsTrue (loaded.linkWizard == saved.linkWizard);
    }



    TEST_METHOD (Prefs_ChecklistWithABadSlot_ReadsTheSlotAsTheDefault)
    {
        CassoExplorerPrefs  loaded;
        JsonValue           wizard = MakeObject ({ { "sscSlot", JsonValue (12.0) } });
        JsonValue           root   = MakeObject ({ { "linkWizard", wizard } });

        AssertSucceeded (loaded.FromJson (root));

        Assert::AreEqual (LinkWizardChecklist::kDefaultSscSlot, loaded.linkWizard.sscSlot);
    }
};
