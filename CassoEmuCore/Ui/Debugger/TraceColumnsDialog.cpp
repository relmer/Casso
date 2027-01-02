#include "Pch.h"

#include "Ui/Debugger/TraceColumnsDialog.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceColumnsDialog::Run
//
////////////////////////////////////////////////////////////////////////////////

std::optional<TraceColumns> TraceColumnsDialog::Run (HWND owner, const IDxuiTheme * theme, const std::wstring & prompt, const TraceColumns & columns, bool hasZ80)
{
    ChooseDetailsModel  model = MakeModel (columns, hasZ80);
    bool                isOk  = ChooseDetailsDialog::Run (owner, theme, model, { L"Choose columns", prompt });



    return isOk ? std::optional<TraceColumns> (GetColumns (model)) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceColumnsDialog::MakeModel
//
////////////////////////////////////////////////////////////////////////////////

ChooseDetailsModel TraceColumnsDialog::MakeModel (const TraceColumns & columns, bool hasZ80)
{
    ChooseDetailsModel                       model;
    std::vector<ChooseDetailsModel::Column>  entries;
    std::vector<size_t>                      order   = columns.GetOrder();



    //  The columns that are only for a machine with a Z80 are the last ones.
    for (size_t c = 0; c < (hasZ80 ? TraceColumns::kCount : (size_t) TraceColumn::Cpu); c++)
    {
        entries.push_back ({ TraceColumns::GetTitle ((TraceColumn) c), true, columns.IsShown ((TraceColumn) c), false });
    }

    std::erase_if (order, [&entries] (size_t column) { return column >= entries.size(); });
    model.Build (entries, order, {}, {});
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
    std::vector<size_t>         order  (result.order.begin(), result.order.end());
    TraceColumns                columns;



    for (size_t column : columns.GetOrder())
    {
        if (!std::ranges::contains (order, column))
        {
            order.push_back (column);
        }
    }

    (void) columns.SetOrder (order);

    //  The list didn't have the ones for a Z80.
    if (result.chosen.size() < TraceColumns::kCount)
    {
        columns.TakeZ80Places (TraceColumns());
    }

    for (bool isShown : { true, false })
    {
        for (size_t c = 0; c < result.chosen.size(); c++)
        {
            if (result.chosen[c] == isShown)
            {
                (void) columns.SetShown ((TraceColumn) c, isShown);
            }
        }
    }

    return columns;
}
