#pragma once

#include "Pch.h"

class DiagnosticReport;





////////////////////////////////////////////////////////////////////////////////
//
//  IAppleDiagnostic
//
//  One test that runs on an Apple through a CassoLink module. Every module
//  writes the same results header, so a test is a class that has its test id,
//  the module it needs, and a decoder from the results area's bytes to a
//  report. A later test is one class and one DiagnosticCatalog entry.
//
////////////////////////////////////////////////////////////////////////////////

class IAppleDiagnostic
{
public:
    virtual ~IAppleDiagnostic() = default;

    virtual Byte         GetTestId      () const = 0;
    virtual std::string  GetDisplayName () const = 0;
    virtual Byte         GetModuleId    () const = 0;
    virtual bool         WritesToDisk   () const = 0;

    virtual HRESULT      Decode         (std::span<const Byte> results, DiagnosticReport & outReport) const = 0;
};
