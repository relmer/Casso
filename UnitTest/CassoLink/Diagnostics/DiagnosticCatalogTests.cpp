#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "CassoLink/Diagnostics/DiagnosticCatalog.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "FakeDiagnostic.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticCatalogTests
//
//  The catalog of tests: adding, finding by test id, and decoding through
//  IAppleDiagnostic, using fakes only.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiagnosticCatalogTests)
{
public:

    TEST_METHOD (AddThenFindById)
    {
        DiagnosticCatalog  catalog;



        Assert::AreEqual (S_OK, catalog.Add (std::make_shared<FakeDiagnostic> (1, "Speed")));
        Assert::AreEqual (S_OK, catalog.Add (std::make_shared<FakeDiagnostic> (2, "Format and verify")));

        Assert::AreEqual<size_t> (2, catalog.GetAll().size());
        Assert::AreEqual (std::string ("Speed"), catalog.GetAll()[0]->GetDisplayName(), L"order of adding");

        IAppleDiagnostic *  found = catalog.FindByTestId (2);

        Assert::IsNotNull (found);
        Assert::AreEqual (std::string ("Format and verify"), found->GetDisplayName());
        Assert::IsNull (catalog.FindByTestId (3));
    }



    TEST_METHOD (DuplicateId_IsRejected)
    {
        DiagnosticCatalog  catalog;



        Assert::AreEqual (S_OK, catalog.Add (std::make_shared<FakeDiagnostic> (1, "Speed")));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_ALREADY_EXISTS), catalog.Add (std::make_shared<FakeDiagnostic> (1, "Other")));
        Assert::AreEqual<size_t> (1, catalog.GetAll().size());
        Assert::AreEqual (std::string ("Speed"), catalog.FindByTestId (1)->GetDisplayName());
    }



    TEST_METHOD (NullTest_Asserts)
    {
        DiagnosticCatalog  catalog;
        HRESULT            hr = S_OK;



        {
            UnitTestHelpers::ExpectedEhmAssert  expect;

            hr = catalog.Add (nullptr);
        }

        Assert::AreEqual (HRESULT (E_INVALIDARG), hr);
        Assert::AreEqual<size_t> (0, catalog.GetAll().size());
    }



    TEST_METHOD (SecondDiagnostic_IsListedFoundAndDecoded)
    {
        constexpr Byte  kFirstId   = 1;
        constexpr Byte  kSecondId  = 40;

        DiagnosticCatalog         catalog;
        DiagnosticReport          report;
        const std::vector<Byte>   results = { 0x10, 0x20, 0x30 };



        Assert::AreEqual (S_OK, catalog.Add (std::make_shared<FakeDiagnostic> (kFirstId, "Drive speed")));
        Assert::AreEqual (S_OK, catalog.Add (std::make_shared<FakeDiagnostic> (kSecondId, "Memory test")));

        Assert::AreEqual<size_t> (2, catalog.GetAll().size());
        Assert::AreEqual (std::string ("Memory test"), catalog.GetAll()[1]->GetDisplayName(), L"the added test is listed last");

        IAppleDiagnostic *  found = catalog.FindByTestId (kSecondId);

        Assert::IsNotNull (found);
        Assert::AreEqual<int> (kSecondId, found->GetTestId());
        Assert::AreEqual (S_OK, found->Decode (results, report));
        Assert::AreEqual (std::string ("3 bytes"), report.summary, L"the report was filled in by the added test's decoder");
    }



    TEST_METHOD (Decode_FailureFromTest_IsReturned)
    {
        constexpr Byte  kTestId = 7;

        DiagnosticCatalog         catalog;
        DiagnosticReport          report;
        const std::vector<Byte>   results;



        Assert::AreEqual (S_OK, catalog.Add (std::make_shared<FakeDiagnostic> (kTestId, "Bad results", HRESULT_FROM_WIN32 (ERROR_INVALID_DATA))));

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), catalog.FindByTestId (kTestId)->Decode (results, report));
    }
};





