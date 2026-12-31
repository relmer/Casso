#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceColumn
//
//  The columns of an instruction trace. The first ones, up to Access, are
//  visible by default; A to Flags are one register each. The ones from Cpu on
//  are for a machine with a Z80: which processor ran the instruction, and the
//  Z80's register pairs. A, SP, and Flags have either processor's.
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
    Cpu,
    Af,
    Bc,
    De,
    Hl,
    Ix,
    Iy,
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
    static constexpr size_t  kCount = 19;

    struct Place
    {
        TraceColumn  column  = TraceColumn::Cycles;
        bool         isShown = false;

        bool  operator== (const Place &) const = default;
    };

    using Places = std::array<Place, kCount>;

    //  The default columns in the default order, for a machine with no Z80.
    TraceColumns ();

    //  The default columns, with the processor's on a machine with a Z80.
    static TraceColumns  GetDefault    (bool hasZ80);

    //  Whether a column is only for a machine with a Z80.
    static bool          IsZ80Only     (TraceColumn column) { return column >= TraceColumn::Cpu; }

    //  These columns without the ones a machine with no Z80 doesn't have. The
    //  default ones when no others are visible.
    TraceColumns         GetForMachine (bool hasZ80) const;

    //  Puts the columns that are only for a machine with a Z80 where other has
    //  them, visible or hidden as it has them.
    void                 TakeZ80Places (const TraceColumns & other);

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

    //  TryParseAll for the Trace pane's saved settings. The processor's column
    //  is made visible, ahead of the PC, when the text is from before there
    //  was one.
    static bool  TryParseSaved (const std::string & text, TraceColumns & outColumns);

    //  The visible columns' headings, "PC, Instruction, A".
    std::wstring  GetTitles () const;

    struct Text;

private:
    static const std::array<TraceColumn, kCount>  s_kDefaultOrder;

    Places  m_places;
};
