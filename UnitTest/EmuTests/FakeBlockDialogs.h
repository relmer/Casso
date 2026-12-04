#pragma once

#include "Pch.h"

#include "../CaptureTests/FakeHostDialogs.h"
#include "Ui/DiskInspector/Blocks/BlockInspectorInterfaces.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FakeBlockDialogs
//
//  IBlockDialogs that lists the warnings, the errors and the questions, returns
//  `unsavedAnswer` for each question, and uses FakeHostDialogs for the file
//  dialogs.
//
////////////////////////////////////////////////////////////////////////////////

class FakeBlockDialogs : public IBlockDialogs
{
public:
    std::vector<std::wstring>  warnings;
    std::vector<std::wstring>  errors;
    std::vector<std::wstring>  questions;
    BlockUnsavedChoice         unsavedAnswer = BlockUnsavedChoice::Cancel;
    std::function<void ()>     onAsk;
    FakeHostDialogs            host;

    void                 ShowWarning    (const std::wstring & text) override { warnings.push_back (text); }
    void                 ShowError      (const std::wstring & text) override { errors.push_back (text); }
    BlockUnsavedChoice   AskUnsaved     (const std::wstring & line) override { questions.push_back (line); if (onAsk) { onAsk(); } return unsavedAnswer; }
    HWND                 GetDialogOwner () const override                   { return nullptr; }
    const IDxuiTheme   * GetDialogTheme () const override                   { return nullptr; }
    IHostDialogs       & GetHostDialogs () override                         { return host; }
};
