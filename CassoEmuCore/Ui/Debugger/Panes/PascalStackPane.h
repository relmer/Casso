#pragma once

#include "Ui/Debugger/Panes/PascalValuePane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStackPane
//
//  The words the running procedure pushed on the evaluation stack, newest
//  first.
//
////////////////////////////////////////////////////////////////////////////////

class PascalStackPane : public PascalValuePane
{
public:
    explicit PascalStackPane (const DebuggerPaneParts & parts);
    ~PascalStackPane() override;

    static std::vector<Row>  GetViewRows (const PascalView & view);

protected:
    std::vector<DxuiListView::Column>  GetColumns   () const override;
    std::vector<Row>                   MakeRows     (const PascalView & view) const override { return GetViewRows (view); }
    const char                       * GetPauseNote () const override { return "Pause the machine to edit the Pascal stack."; }
};
