#pragma once

#include "Ui/Debugger/Panes/PascalValuePane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalRegistersPane
//
//  The p-machine's registers, and then the segment, the procedure, and the
//  offset they come to.
//
////////////////////////////////////////////////////////////////////////////////

class PascalRegistersPane : public PascalValuePane
{
public:
    explicit PascalRegistersPane (const DebuggerPaneParts & parts);
    ~PascalRegistersPane() override;

    static std::vector<Row>  GetViewRows (const PascalView & view);

protected:
    std::vector<DxuiListView::Column>  GetColumns   () const override;
    std::vector<Row>                   MakeRows     (const PascalView & view) const override { return GetViewRows (view); }
    const char                       * GetPauseNote () const override { return "Pause the machine to edit the Pascal registers."; }
};
