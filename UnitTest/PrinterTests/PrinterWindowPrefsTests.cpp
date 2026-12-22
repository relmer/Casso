#include "Pch.h"

#include "Config/PrinterWindowPrefs.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterWindowPrefsTests
//
//  The printer window's saved placement: when it counts as saved, how it
//  round-trips through JSON, and which values a partial or odd object changes.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PrinterWindowPrefsTests)
{
public:

    TEST_METHOD (Default_IsNotSaved)
    {
        PrinterWindowPrefs  prefs;

        Assert::IsFalse (prefs.IsSaved());
    }


    TEST_METHOD (WithASize_IsSaved)
    {
        PrinterWindowPrefs  prefs;

        prefs.w = 560;
        prefs.h = 640;

        Assert::IsTrue (prefs.IsSaved());
    }


    TEST_METHOD (ToJsonThenFromJson_KeepsEveryField)
    {
        PrinterWindowPrefs  saved;
        PrinterWindowPrefs  loaded;

        saved.x           = -1200;
        saved.y           = 80;
        saved.w           = 600;
        saved.h           = 700;
        saved.isMaximized = true;

        loaded.FromJson (saved.ToJson());

        Assert::AreEqual (-1200, loaded.x);
        Assert::AreEqual (80,    loaded.y);
        Assert::AreEqual (600,   loaded.w);
        Assert::AreEqual (700,   loaded.h);
        Assert::IsTrue   (loaded.isMaximized);
    }


    TEST_METHOD (FromJson_KeepsTheValuesOfAbsentKeys)
    {
        PrinterWindowPrefs                 loaded;
        vector<pair<string, JsonValue>>    fields;

        loaded.x = 5;
        loaded.w = 400;
        loaded.h = 300;

        fields.emplace_back ("y", JsonValue ((double) 42));

        loaded.FromJson (JsonValue (std::move (fields)));

        Assert::AreEqual (5,   loaded.x);
        Assert::AreEqual (42,  loaded.y);
        Assert::AreEqual (400, loaded.w);
        Assert::AreEqual (300, loaded.h);
    }


    TEST_METHOD (FromJson_ClampsANegativeSizeToZero)
    {
        PrinterWindowPrefs                 loaded;
        vector<pair<string, JsonValue>>    fields;

        fields.emplace_back ("w", JsonValue ((double) -10));
        fields.emplace_back ("h", JsonValue ((double) -20));

        loaded.FromJson (JsonValue (std::move (fields)));

        Assert::AreEqual (0, loaded.w);
        Assert::AreEqual (0, loaded.h);
        Assert::IsFalse  (loaded.IsSaved());
    }
};
