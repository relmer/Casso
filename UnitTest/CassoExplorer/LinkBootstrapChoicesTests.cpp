#include "Pch.h"
#include "../EhmTestHelper.h"
#include "CassoExplorer/Model/LinkBootstrapChoices.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  LinkBootstrapChoicesTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (LinkBootstrapChoicesTests)
{
public:

    TEST_METHOD (Json_RoundTrip_KeepsEveryChoice)
    {
        LinkBootstrapChoices  choices;
        LinkBootstrapChoices  loaded;

        choices.port    = LinkBootstrapChoices::Port::AppleIIcSerial;
        choices.slot    = 5;
        choices.iicPort = 1;
        choices.os      = LinkBootstrapChoices::Os::ProDos;

        Assert::IsTrue (LinkBootstrapChoices::TryFromJson (choices.ToJson(), loaded));
        Assert::IsTrue (loaded == choices);
    }



    TEST_METHOD (Json_OutOfRange_TakesTheDefaults)
    {
        std::vector<std::pair<std::string, JsonValue>>  fields;
        LinkBootstrapChoices                            loaded;

        fields.emplace_back ("port",    JsonValue (std::string ("parallel")));
        fields.emplace_back ("slot",    JsonValue (9.0));
        fields.emplace_back ("iicPort", JsonValue (3.0));
        fields.emplace_back ("os",      JsonValue (std::string ("cpm")));

        Assert::IsTrue (LinkBootstrapChoices::TryFromJson (JsonValue (std::move (fields)), loaded));
        Assert::IsTrue (loaded == LinkBootstrapChoices());
    }



    TEST_METHOD (Steps_SuperSerialCard_TypesInAndTheSpeed)
    {
        LinkBootstrapChoices                   choices;
        std::vector<LinkBootstrapSteps::Step>  steps;

        choices.slot = 4;
        steps        = LinkBootstrapSteps::Build (choices, {});

        Assert::AreEqual ((size_t) 3, steps.size());
        Assert::AreEqual (std::wstring (L"IN#4"), steps[0].command);
        Assert::AreEqual (std::wstring (L"14B"),  steps[1].command);
        Assert::IsTrue   (steps[2].command.empty());
    }



    TEST_METHOD (Steps_IIcPort2_TypesInOnPort2)
    {
        LinkBootstrapChoices  choices;

        choices.port    = LinkBootstrapChoices::Port::AppleIIcSerial;
        choices.slot    = 6;
        choices.iicPort = 2;

        Assert::AreEqual (std::wstring (L"IN#2"), LinkBootstrapSteps::Build (choices, {})[0].command);
    }



    TEST_METHOD (Steps_IIcPort1NoOs_StartsWithCtrlReset)
    {
        LinkBootstrapChoices                   choices;
        std::vector<LinkBootstrapSteps::Step>  steps;

        choices.port    = LinkBootstrapChoices::Port::AppleIIcSerial;
        choices.iicPort = 1;
        steps           = LinkBootstrapSteps::Build (choices, {});

        Assert::AreEqual ((size_t) 4, steps.size());
        Assert::IsTrue   (steps[0].command.empty());
        Assert::AreEqual (std::wstring (L"IN#1"), steps[1].command);
        Assert::AreEqual (std::wstring (L"POKE 1913,65 : POKE 49306,11 : POKE 49307,30 : POKE 56,5 : POKE 57,193"), steps[2].command);
    }



    TEST_METHOD (Steps_IIcPort1Dos_PokesDosHook)
    {
        LinkBootstrapChoices                   choices;
        std::vector<LinkBootstrapSteps::Step>  steps;

        choices.port    = LinkBootstrapChoices::Port::AppleIIcSerial;
        choices.iicPort = 1;
        choices.os      = LinkBootstrapChoices::Os::Dos33;
        steps           = LinkBootstrapSteps::Build (choices, {});

        Assert::AreEqual ((size_t) 3, steps.size());
        Assert::AreEqual (std::wstring (L"POKE 1913,65 : POKE 49306,11 : POKE 49307,30 : POKE 43605,5 : POKE 43606,193"), steps[1].command);
    }



    TEST_METHOD (Steps_IIcPort1ProDos_PokesProDosHook)
    {
        Assert::AreEqual (std::wstring (L"POKE 1913,65 : POKE 49306,11 : POKE 49307,30 : POKE 48690,5 : POKE 48691,193"),
                          LinkBootstrapSteps::BuildPort1Pokes (LinkBootstrapChoices::Os::ProDos));
    }



    TEST_METHOD (Steps_Cassette_EntersTheMonitorThenReads)
    {
        LinkBootstrapChoices                   choices;
        LinkBootstrapSteps::Cassette           cassette;
        std::vector<LinkBootstrapSteps::Step>  steps;

        choices.port         = LinkBootstrapChoices::Port::Cassette;
        cassette.readCommand = L"800.9FFR";
        cassette.seconds     = 12;
        steps                = LinkBootstrapSteps::Build (choices, cassette);

        Assert::AreEqual ((size_t) 4, steps.size());
        Assert::AreEqual (std::wstring (L"CALL -151"), steps[1].command);
        Assert::AreEqual (std::wstring (L"800.9FFR"),  steps[2].command);
        Assert::IsTrue   (steps[3].text.find (L"12 seconds") != std::wstring::npos);
    }



    TEST_METHOD (Steps_CassetteLink_UsesTheCassetteSteps)
    {
        LinkBootstrapChoices          choices;
        LinkBootstrapSteps::Cassette  cassette;

        cassette.cassetteLink = true;
        cassette.readCommand  = L"800.9FFR";

        Assert::AreEqual (std::wstring (L"CALL -151"), LinkBootstrapSteps::Build (choices, cassette)[1].command);
    }
};
