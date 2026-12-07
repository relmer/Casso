#include "Pch.h"

#include "../UiTests/InMemoryFileSystem.h"
#include "HResultAssert.h"
#include "Config/UserConfigStore.h"
#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Shell/CardReconciler.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;


static constexpr const char *  s_kpszMachine               = "Apple2e";
static constexpr const char *  s_kpszStock                 = R"({"$cassoMachineVersion":1,"slots":[{"slot":4,"device":"mockingboard"}]})";
static constexpr const char *  s_kpszStockWithSerialIn4    = R"({"$cassoMachineVersion":1,"slots":[{"slot":4,"device":"super-serial-card"}]})";
static constexpr const char *  s_kpszStockCards            = R"({"slots":[{"slot":4,"device":"mockingboard"}]})";
static constexpr const char *  s_kpszSavedWithSerialIn5    = R"({"slots":[{"slot":4,"device":"mockingboard"},{"slot":5,"device":"super-serial-card"}]})";





////////////////////////////////////////////////////////////////////////////////
//
//  CardReconcilerTests
//
//  The cards dialog before a machine starts appears only for a conflict
//  between an update's cards and the user's, or for an automatic state saved
//  with other cards, in one dialog when there are both. The answer is saved
//  to settings, or the automatic state is deleted.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CardReconcilerTests)
{
public:

    TEST_METHOD (NoConflictAndNoStateShowsNoDialog)
    {
        Fixture  fixture;



        fixture.Run (s_kpszStock, "");

        Assert::AreEqual (0, fixture.dialogRuns);
        Assert::IsFalse  (fixture.isDeletingAutoState);
    }


    TEST_METHOD (AStateWithTheSameCardsShowsNoDialog)
    {
        Fixture  fixture;



        fixture.Run (s_kpszStock, s_kpszStockCards);

        Assert::AreEqual (0, fixture.dialogRuns);
        Assert::IsFalse  (fixture.isDeletingAutoState);
    }


    TEST_METHOD (AStateWithOtherCardsResumesWithThemWhenChosen)
    {
        Fixture  fixture;



        fixture.decision.isResumingSaved = true;

        fixture.Run (s_kpszStock, s_kpszSavedWithSerialIn5);

        Assert::AreEqual (1, fixture.dialogRuns);
        Assert::AreEqual (size_t (1), fixture.choices.differences.size());
        Assert::IsFalse  (fixture.isDeletingAutoState);
        Assert::AreEqual (std::string (s_kpszSavedWithSerialIn5), fixture.GetCardsInSettings (s_kpszStock), L"the saved cards are in settings");
    }


    TEST_METHOD (AStateWithOtherCardsIsDeletedWhenTheCurrentCardsAreChosen)
    {
        Fixture  fixture;



        fixture.Run (s_kpszStock, s_kpszSavedWithSerialIn5);

        Assert::AreEqual (1, fixture.dialogRuns);
        Assert::IsTrue   (fixture.isDeletingAutoState);
        Assert::AreEqual (std::string (s_kpszStockCards), fixture.GetCardsInSettings (s_kpszStock), L"settings stay as they were");
    }


    TEST_METHOD (AConflictAndAStateShareOneDialog)
    {
        Fixture  fixture;



        fixture.SaveCardChange();
        fixture.decision.takeStock = { true };

        fixture.Run (s_kpszStockWithSerialIn4, s_kpszSavedWithSerialIn5);

        Assert::AreEqual (1, fixture.dialogRuns);
        Assert::AreEqual (size_t (1), fixture.choices.conflicts.size());
        Assert::IsFalse  (fixture.choices.differences.empty(), L"the state's differences are in the same dialog");
        Assert::IsTrue   (fixture.isDeletingAutoState);
        Assert::AreEqual (std::string (R"({"slots":[{"slot":4,"device":"super-serial-card"}]})"),
                          fixture.GetCardsInSettings (s_kpszStockWithSerialIn4),
                          L"the pick is saved");
    }


private:

    //  A store over an in-memory file system, and a dialog replacement that
    //  counts its runs, copies the choices and returns `decision`.
    struct Fixture
    {
        InMemoryFileSystem  fs;
        UserConfigStore     store                 { L"C:\\Casso" };
        CardDecision        decision;
        CardChoices         choices;
        int                 dialogRuns            = 0;
        bool                isDeletingAutoState   = false;


        void Run (const char * stock, const std::string & savedCards)
        {
            HRESULT  hr = S_OK;



            hr = CardReconciler::Run (s_kpszMachine,
                                      Parse (stock),
                                      savedCards,
                                      store,
                                      fs,
                                      WriteCards,
                                      [this] (const CardChoices & listed, const CardReconciler::DifferencesFn &)
                                      {
                                          dialogRuns++;
                                          choices = listed;
                                          return decision;
                                      },
                                      isDeletingAutoState);
            AssertSucceeded (hr, L"Run");
        }


        //  The user turns off the stock Mockingboard in slot 4.
        void SaveCardChange()
        {
            HRESULT  hr = S_OK;



            hr = store.SaveDelta (s_kpszMachine,
                                  Parse (R"({"$cassoMachineVersion":1,"slots":[{"slot":4,"device":"mockingboard","enabled":false}]})"),
                                  Parse (s_kpszStock),
                                  fs);
            AssertSucceeded (hr, L"SaveDelta");
        }


        std::string GetCardsInSettings (const char * stock)
        {
            UserConfigStore  reread (L"C:\\Casso");
            JsonValue        merged;
            std::string      cards;
            HRESULT          hr      = S_OK;



            hr = reread.Load (s_kpszMachine, Parse (stock), fs, merged);
            AssertSucceeded (hr, L"Load");

            hr = WriteCards (merged, cards);
            AssertSucceeded (hr, L"WriteCards");

            return cards;
        }
    };


    //  The slots of a config, standing in for MachineCards::Write.
    static HRESULT WriteCards (const JsonValue & config, std::string & outCards)
    {
        const JsonValue  * slots = nullptr;



        Assert::IsTrue (config.HasArray ("slots", slots), L"slots");

        outCards = JsonWriter::Write (JsonValue (std::vector<std::pair<std::string, JsonValue>> { { "slots", *slots } }));

        return S_OK;
    }


    static JsonValue Parse (const char * text)
    {
        JsonValue       value;
        JsonParseError  error;
        HRESULT         hr    = JsonParser::Parse (text, value, error);



        AssertSucceeded (hr, L"Parse");

        return value;
    }
};
