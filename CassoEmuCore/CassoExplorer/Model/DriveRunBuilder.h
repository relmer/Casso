#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestPageModel.h"
#include "CassoLink/Diagnostics/DiagnosticCatalogModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRunBuilder
//
//  The saved run of a test that ended, built from the drive test page's
//  model: one test, its status, and one report that has the test's id, the
//  drive, a summary, and a results area.
//
//  The speed test's results area is the header and a record for each reading
//  the page has, which is the last minute of them. The verify's is the
//  Apple's layout, built from the grid the page displayed. The capture's is
//  its header, counts, and WOZ file. A failed run has the failure's text as
//  its summary, and the data the run produced before it failed.
//
//  The run has the model's disk ID, and no id, computer, or drive. The
//  caller sets the computer and drive, and SaveRun assigns the run its id.
//
////////////////////////////////////////////////////////////////////////////////

class DriveRunBuilder
{
public:
    static HRESULT  Build (const DriveTestPageModel & model, DriveTestKind kind, const std::string & timestamp, DiagnosticRun & outRun);

    //  The id a test's report has.
    static Byte  GetTestId (DriveTestKind kind);

private:
    static std::string  GetSummary (const DriveTestPageModel & model, DriveTestKind kind);
    static void         BuildArea  (const DriveTestPageModel & model, DriveTestKind kind, Byte status, Byte slot, Byte drive, DiagnosticReport & outReport);
};
