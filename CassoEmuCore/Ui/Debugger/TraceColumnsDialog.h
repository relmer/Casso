#pragma once

#include "CassoExplorer/ChooseDetailsDialog.h"
#include "Debugger/TraceColumns.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceColumnsDialog
//
//  The dialog that chooses the instruction trace's columns and their order,
//  for the Trace pane and for a saved trace: a check list of the columns the
//  machine has, and buttons that move them and check or clear them.
//
////////////////////////////////////////////////////////////////////////////////

class TraceColumnsDialog : public ChooseDetailsDialog
{
public:
    //  Runs the dialog over `owner`; the columns when OK ended it.
    static std::optional<TraceColumns>  Run (HWND owner, const IDxuiTheme * theme, const std::wstring & prompt, const TraceColumns & columns, bool hasZ80);

    //  The dialog's list for columns, and the columns of a list.
    static ChooseDetailsModel  MakeModel  (const TraceColumns & columns, bool hasZ80);
    static TraceColumns        GetColumns (const ChooseDetailsModel & model);
};
