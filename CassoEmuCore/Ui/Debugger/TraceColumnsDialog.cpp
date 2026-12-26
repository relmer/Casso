#include "Pch.h"

#include "Ui/Debugger/TraceColumnsDialog.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceColumnsDialog::Run
//
////////////////////////////////////////////////////////////////////////////////

std::optional<TraceColumns> TraceColumnsDialog::Run (HWND owner, const IDxuiTheme * theme, const std::wstring & prompt, const TraceColumns & columns)
{
    ChooseDetailsModel  model = MakeModel (columns);
    bool                isOk  = ChooseDetailsDialog::Run (owner, theme, model, { L"Choose columns", prompt });



    return isOk ? std::optional<TraceColumns> (GetColumns (model)) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceColumnsDialog::MakeModel
//
////////////////////////////////////////////////////////////////////////////////

ChooseDetailsModel TraceColumnsDialog::MakeModel (const TraceColumns & columns)
{
    ChooseDetailsModel                       model;
    std::vector<ChooseDetailsModel::Column>  entries;



    for (size_t c = 0; c < TraceColumns::kCount; c++)
    {
        entries.push_back ({ TraceColumns::GetTitle ((TraceColumn) c), true, columns.IsShown ((TraceColumn) c), false });
    }

    model.Build (entries, columns.GetOrder(), {}, {});
    return model;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceColumnsDialog::GetColumns
//
//  The checked columns are made visible before the others are hidden, since
//  the only visible column can't be hidden.
//
////////////////////////////////////////////////////////////////////////////////

TraceColumns TraceColumnsDialog::GetColumns (const ChooseDetailsModel & model)
{
    ChooseDetailsModel::Result  result = model.GetResult();
    TraceColumns                columns;



    (void) columns.SetOrder (std::vector<size_t> (result.order.begin(), result.order.end()));

    for (bool isShown : { true, false })
    {
        for (size_t c = 0; c < TraceColumns::kCount; c++)
        {
            if (result.chosen[c] == isShown)
            {
                (void) columns.SetShown ((TraceColumn) c, isShown);
            }
        }
    }

    return columns;
}
