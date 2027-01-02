#pragma once

#include "Ui/Debugger/DebuggerViewSnapshot.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterLayout
//
//  Which of llvm-mos's imaginary registers are in the Imaginary registers
//  pane, the text of each cell, and where the cells go. The cells fill
//  column by column, as a list that wraps does, in as many columns as fit the
//  pane's width.
//
////////////////////////////////////////////////////////////////////////////////

class SoftRegisterLayout
{
public:
    //  The choices of the pane's segmented control, in its order.
    enum class View
    {
        Rc,
        Rs,
        Both,
    };

    static constexpr int   kViewCount   = 3;
    static constexpr View  kDefaultView = View::Both;

    //  The register name's width in a cell, the characters ahead of the
    //  value's digits (the name, a space and the dollar sign), and the
    //  characters of the widest cell, "RS15 $FFFF".
    static constexpr int   kNameChars      = 4;
    static constexpr int   kValueLeadChars = kNameChars + 2;
    static constexpr int   kCellChars      = 10;

    //  RS0 is llvm-mos's soft stack pointer. A cell has no room for those
    //  words, so they are the cell's tip.
    static constexpr const char     * kpszSoftStackPointerName = "RS0";
    static constexpr const wchar_t  * kpszSoftStackPointerTip  = L"RS0 (soft stack pointer)";

    static View          GetViewAt    (int segment);
    static int           GetSegmentOf (View view);

    //  Whether a row is an RS register, a word; every other row is an RC
    //  register, a byte.
    static bool          IsWordRow    (const DebuggerViewSnapshot::RegisterRow & row);

    //  The indexes of the rows in a view, in the order the rows have.
    //  The RS0 row is always among them: in the RC view, it is the last cell.
    static std::vector<size_t>  GetShownRows (const std::vector<DebuggerViewSnapshot::RegisterRow> & rows, View view);

    //  The line the Soft stack pane has above its rows, "RS0 (soft stack
    //  pointer): $BEFE", empty when the rows have no RS0.
    static std::wstring         GetSoftStackPointerText (const std::vector<DebuggerViewSnapshot::RegisterRow> & rows);

    //  A cell's text: the name, then the value in hex, as "RC5  $1F".
    static std::wstring  GetCellText  (const DebuggerViewSnapshot::RegisterRow & row);

    //  A cell's tip: for RS0, the words for the soft stack pointer; for a
    //  register changed since the last stop, `changedText`; for RS0 changed,
    //  both, on separate lines. Empty for a cell that is neither.
    static std::wstring  GetCellTip   (const std::string & name, bool isChanged, const std::wstring & changedText);

    //  The columns that fit a width when each takes `cellWidthPx`, at least
    //  one and at most one for each cell; and the rows those columns have.
    static int           GetColumnCount (int widthPx, int cellWidthPx, int cellCount);
    static int           GetRowCount    (int cellCount, int columnCount);

    //  The position a key moves to from `position` in a grid of `rowCount`
    //  rows: the arrows, Home, End, Page Up and Page Down. The position
    //  itself for a key that does not move it.
    static int           GetNeighbor    (int position, WPARAM vk, int rowCount, int cellCount);
};
