#include "Pch.h"

#include "Debugger/CWatchTipText.h"
#include "Debugger/CWatchRow.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchTipText::Build
//
//  `struct ball * b = $0FF0`, then `    x = 5` for each row one level under
//  the first, up to the next row at the first's depth. Rows further down
//  are left to the watch pane.
//
////////////////////////////////////////////////////////////////////////////////

std::string CWatchTipText::Build (std::span<const CWatchRow> rows)
{
    std::string  text;
    std::string  name;



    if (rows.empty())
    {
        return text;
    }

    name = (rows[0].depth > 0 && !rows[0].path.empty()) ? rows[0].path : rows[0].name;
    text = std::format ("{} {} = {}", rows[0].typeName, name, rows[0].value);

    if (rows[0].typeName.empty())
    {
        text = std::format ("{} = {}", name, rows[0].value);
    }

    for (size_t i = 1; i < rows.size() && rows[i].depth > rows[0].depth; i++)
    {
        if (rows[i].depth == rows[0].depth + 1)
        {
            text += std::format ("\n{}{} = {}", kpszIndent, rows[i].name, rows[i].value);
        }
    }

    return text;
}
