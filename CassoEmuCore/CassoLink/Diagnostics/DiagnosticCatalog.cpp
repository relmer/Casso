#include "Pch.h"

#include "CassoLink/Diagnostics/DiagnosticCatalog.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticCatalog::Add
//
//  E_INVALIDARG, asserting, for a null test. ERROR_ALREADY_EXISTS, with no
//  assert, when a test with the same id is in the catalog.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticCatalog::Add (std::shared_ptr<IAppleDiagnostic> diagnostic)
{
    HRESULT             hr         = S_OK;
    IAppleDiagnostic *  existing   = nullptr;
    bool                isNotEmpty = diagnostic != nullptr;
    bool                isNew      = false;



    CBRAEx (isNotEmpty, E_INVALIDARG);

    existing = FindByTestId (diagnostic->GetTestId());
    isNew    = existing == nullptr;
    CBREx (isNew, HRESULT_FROM_WIN32 (ERROR_ALREADY_EXISTS));

    m_diagnostics.push_back (std::move (diagnostic));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticCatalog::FindByTestId
//
//  Null when no test has the id.
//
////////////////////////////////////////////////////////////////////////////////

IAppleDiagnostic * DiagnosticCatalog::FindByTestId (Byte testId) const
{
    IAppleDiagnostic *  found = nullptr;



    for (const std::shared_ptr<IAppleDiagnostic> & each : m_diagnostics)
    {
        if (each->GetTestId() == testId)
        {
            found = each.get();
            break;
        }
    }

    return found;
}





