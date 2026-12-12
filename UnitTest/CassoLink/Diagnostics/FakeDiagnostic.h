#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "CassoLink/Diagnostics/IAppleDiagnostic.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiagnostic
//
//  An IAppleDiagnostic with the id and name it is given. Decode sets the
//  report's summary to the number of results bytes and returns decodeResult.
//
////////////////////////////////////////////////////////////////////////////////

class FakeDiagnostic : public IAppleDiagnostic
{
public:
    FakeDiagnostic (Byte testId, std::string name, HRESULT decodeResult = S_OK) : m_testId (testId), m_name (std::move (name)), m_decodeResult (decodeResult) {}

    Byte         GetTestId      () const override { return m_testId; }
    std::string  GetDisplayName () const override { return m_name; }
    Byte         GetModuleId    () const override { return 6; }
    bool         WritesToDisk   () const override { return false; }

    HRESULT      Decode         (std::span<const Byte> results, DiagnosticReport & outReport) const override
    {
        outReport.summary = std::to_string (results.size()) + " bytes";

        return m_decodeResult;
    }

private:
    Byte         m_testId;
    std::string  m_name;
    HRESULT      m_decodeResult;
};
