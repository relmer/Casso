#pragma once

#include "Pch.h"

struct DiagnosticRun;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHelp
//
//  The help page of Casso Drive Test, and the key of the section for a test or a
//  saved run, as ReleaseNotesView::GetHeadingKey makes it from the heading. The
//  limits in the text are the tests' constants, which DriveTestHelpTests
//  compares.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestHelp
{
public:
    static const char  * GetMarkdown ();

    //  Empty for an id with no section.
    static std::string  GetTestSection (Byte testId);
    static std::string  GetRunSection  (const DiagnosticRun & run);

    static constexpr const char  * kFullSuiteSection  = "full-suite";
    static constexpr const char  * kQuickSuiteSection = "quick-suite";
};





