#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/IAppleDiagnostic.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticCatalog
//
//  The tests a CassoLink Apple can run, in the order they were added. A test
//  id appears once.
//
////////////////////////////////////////////////////////////////////////////////

class DiagnosticCatalog
{
public:
    HRESULT  Add (std::shared_ptr<IAppleDiagnostic> diagnostic);

    const std::vector<std::shared_ptr<IAppleDiagnostic>> &  GetAll() const { return m_diagnostics; }

    IAppleDiagnostic *  FindByTestId (Byte testId) const;

private:
    std::vector<std::shared_ptr<IAppleDiagnostic>>  m_diagnostics;
};
