#include "Pch.h"

#include "Ui/Debugger/SoftRegisterLayout.h"

#include "Core/TextEncoding.h"
#include "Debugger/CSoftRegisters.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterLayout::GetViewAt
//
//  A segment past the control's end is the default.
//
////////////////////////////////////////////////////////////////////////////////

SoftRegisterLayout::View SoftRegisterLayout::GetViewAt (int segment)
{
    return (segment >= 0 && segment < kViewCount) ? (View) segment : kDefaultView;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterLayout::GetSegmentOf
//
////////////////////////////////////////////////////////////////////////////////

int SoftRegisterLayout::GetSegmentOf (View view)
{
    return (int) view;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterLayout::IsWordRow
//
////////////////////////////////////////////////////////////////////////////////

bool SoftRegisterLayout::IsWordRow (const DebuggerViewSnapshot::RegisterRow & row)
{
    return CSoftRegisters::IsWordName (row.name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterLayout::GetShownRows
//
////////////////////////////////////////////////////////////////////////////////

std::vector<size_t> SoftRegisterLayout::GetShownRows (const std::vector<DebuggerViewSnapshot::RegisterRow> & rows, View view)
{
    std::vector<size_t>    shown;
    std::optional<size_t>  pointer;



    for (size_t i = 0; i < rows.size(); i++)
    {
        bool  isWord = IsWordRow (rows[i]);

        if (view == View::Both || (view == View::Rs) == isWord)
        {
            shown.push_back (i);
        }
        else if (rows[i].name == kpszSoftStackPointerName)
        {
            pointer = i;
        }
    }

    if (pointer.has_value())
    {
        shown.push_back (*pointer);
    }

    return shown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterLayout::GetSoftStackPointerText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring SoftRegisterLayout::GetSoftStackPointerText (const std::vector<DebuggerViewSnapshot::RegisterRow> & rows)
{
    for (const DebuggerViewSnapshot::RegisterRow & row : rows)
    {
        if (row.name == kpszSoftStackPointerName)
        {
            return std::format (L"{}: ${}", kpszSoftStackPointerTip, TextEncoding::NarrowToWide (row.value));
        }
    }

    return std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterLayout::GetCellText
//
//  The name is padded to the longest, so the values in a column line up.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring SoftRegisterLayout::GetCellText (const DebuggerViewSnapshot::RegisterRow & row)
{
    std::wstring  name  = TextEncoding::NarrowToWide (row.name);
    std::wstring  value = TextEncoding::NarrowToWide (row.value);



    return std::format (L"{:<{}} ${}", name, kNameChars, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterLayout::GetCellTip
//
////////////////////////////////////////////////////////////////////////////////

std::wstring SoftRegisterLayout::GetCellTip (const std::string & name, bool isChanged, const std::wstring & changedText)
{
    std::wstring  tip;



    if (name == kpszSoftStackPointerName)
    {
        tip = kpszSoftStackPointerTip;
    }

    if (isChanged)
    {
        tip += tip.empty() ? std::wstring() : std::wstring (L"\n");
        tip += changedText;
    }

    return tip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterLayout::GetColumnCount
//
////////////////////////////////////////////////////////////////////////////////

int SoftRegisterLayout::GetColumnCount (int widthPx, int cellWidthPx, int cellCount)
{
    int  columns = (cellWidthPx > 0) ? widthPx / cellWidthPx : 1;



    return (std::clamp) (columns, 1, (std::max) (cellCount, 1));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterLayout::GetRowCount
//
////////////////////////////////////////////////////////////////////////////////

int SoftRegisterLayout::GetRowCount (int cellCount, int columnCount)
{
    return (columnCount > 0 && cellCount > 0) ? (cellCount + columnCount - 1) / columnCount : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterLayout::GetNeighbor
//
//  The cells run down each column and then across, so Up and Down stay in the
//  column and Left and Right move by a column's rows. A column the last
//  column can't match in length takes Right to the last cell. Page Up and
//  Page Down go to the top and bottom of the column.
//
////////////////////////////////////////////////////////////////////////////////

int SoftRegisterLayout::GetNeighbor (int position, WPARAM vk, int rowCount, int cellCount)
{
    int   row           = (rowCount > 0) ? position % rowCount : 0;
    int   top           = position - row;
    int   next          = position;
    bool  hasNextColumn = top + rowCount < cellCount;



    if (position < 0 || position >= cellCount || rowCount <= 0)
    {
        return position;
    }

    switch (vk)
    {
    case VK_UP:     next = (row > 0) ? position - 1 : position;                                        break;
    case VK_DOWN:   next = (row < rowCount - 1 && position + 1 < cellCount) ? position + 1 : position; break;
    case VK_LEFT:   next = (position >= rowCount) ? position - rowCount : position;                    break;
    case VK_RIGHT:  next = hasNextColumn ? (std::min) (position + rowCount, cellCount - 1) : position; break;
    case VK_HOME:   next = 0;                                                                          break;
    case VK_END:    next = cellCount - 1;                                                              break;
    case VK_PRIOR:  next = top;                                                                        break;
    case VK_NEXT:   next = (std::min) (top + rowCount - 1, cellCount - 1);                             break;
    default:                                                                                           break;
    }

    return next;
}
