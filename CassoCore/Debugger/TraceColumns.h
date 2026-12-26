#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceColumn
//
//  The columns of an instruction trace. The first ones, up to Access, are
//  visible by default; A to Flags are one register each.
//
////////////////////////////////////////////////////////////////////////////////

enum class TraceColumn : Byte
{
    Cycles,
    Pc,
    Bytes,
    Label,
    Instruction,
    Registers,
    Access,
    A,
    X,
    Y,
    Sp,
    Flags,
};





////////////////////////////////////////////////////////////////////////////////
//
//  TraceColumns
//
//  Which columns of the trace are visible, and their order, for the Trace
//  pane and HISTORY SAVE. A hidden column has a place in the order too, so
//  one hidden and then made visible is where it was.
//
////////////////////////////////////////////////////////////////////////////////

class TraceColumns
{
public:
    static constexpr size_t  kCount = 12;

    struct Place
    {
        TraceColumn  column  = TraceColumn::Cycles;
        bool         isShown = false;

        bool  operator== (const Place &) const = default;
    };

    using Places = std::array<Place, kCount>;

    //  The default columns in the default order.
    TraceColumns ();

    bool  operator== (const TraceColumns &) const = default;

    const Places            & GetPlaces  () const { return m_places; }
    std::vector<TraceColumn>  GetShown   () const;
    bool                      IsShown    (TraceColumn column) const;

    //  Makes a column visible or hidden, in its place. The only visible one
    //  can't be hidden; false when nothing changed.
    bool  SetShown (TraceColumn column, bool isShown);

    //  Every column's index, in the order displayed. An order without each
    //  column once is not taken.
    std::vector<size_t>  GetOrder () const;
    bool                 SetOrder (const std::vector<size_t> & order);

    //  The word for a column in a COLUMNS list, and its heading.
    static const char     * GetWord  (TraceColumn column);
    static const wchar_t  * GetTitle (TraceColumn column);

    //  The visible columns as a COLUMNS list, "PC,INSTR,A", in either case.
    //  A list with a word that isn't a column, or one twice, is not taken.
    std::string  FormatShown   () const;
    static bool  TryParseShown (const std::string & text, TraceColumns & outColumns);

    //  Every column in order, a hidden one with a minus sign, for the saved
    //  settings.
    std::string  FormatAll   () const;
    static bool  TryParseAll (const std::string & text, TraceColumns & outColumns);

    //  The visible columns' headings, "PC, Instruction, A".
    std::wstring  GetTitles () const;

    struct Text;

private:
    Places  m_places;
};
