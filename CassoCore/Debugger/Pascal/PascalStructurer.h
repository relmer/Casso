#pragma once

#include "Debugger/Pascal/PascalTree.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStructurer
//
//  Puts a procedure's statements in a row together as a program has them. The
//  compiler writes one form of code for each kind of statement, and the statements
//  in it are between the form's jumps, so the forms are found from the outside in.
//  A jump that isn't part of a form is a GOTO.
//
//  What the compiler adds at a procedure's start and end is left out: the copies
//  of parameters, the files it opens and closes, and the segments it loads.
//
////////////////////////////////////////////////////////////////////////////////

class PascalStructurer
{
public:
    PascalStructurer (PascalTree & tree, int procedure) : m_tree (tree), m_procedure (tree.procedures[(size_t) procedure]), m_index (procedure) {}

    //  False for a jump to a place that isn't the start of a statement, or a
    //  case table the compiler doesn't write, at GetFailedOffset.
    bool  Run             (std::vector<PascalStatement> statements);
    int   GetFailedOffset () const { return m_failedOffset; }

private:
    using Kind = PascalStatement::Kind;

    void  Fail            (int offset);
    void  TrimSegments    ();
    void  TrimUnits       ();
    void  TrimFiles       ();
    void  TrimCopies      ();
    void  MapOffsets      ();
    int   FindIndex       (int offset, size_t from, size_t to, int end) const;     // -1 for none in the range

    bool  IsWhole         (size_t from, size_t to, int end) const;

    void  Parse           (size_t from, size_t to, int end, std::vector<PascalStatement> & outBody);
    bool  TryParseFor     (size_t & ioAt, size_t to, int end, std::vector<PascalStatement> & outBody);
    bool  TryParseLoop    (size_t & ioAt, size_t to, int end, std::vector<PascalStatement> & outBody);
    void  ParseIf         (size_t & ioAt, size_t to, int end, std::vector<PascalStatement> & outBody);
    void  ParseCase       (size_t & ioAt, size_t to, int end, std::vector<PascalStatement> & outBody);

    static bool  IsLoadOf (const PascalExpression * expression, const PascalExpression & place);
    static bool  IsSame   (const PascalExpression & a, const PascalExpression & b);
    static bool  IsStep   (const PascalStatement & statement, const PascalExpression & place, PascalOperator op);

    static void  FindGotos     (const std::vector<PascalStatement> & body, std::set<int> & outTargets);
    static void  PlaceLabels   (std::vector<PascalStatement> & ioBody, std::set<int> & ioTargets, bool isForEnds);
    static void  RemoveEmpties (std::vector<PascalStatement> & ioBody);

    PascalTree                    & m_tree;
    PascalTreeProcedure           & m_procedure;
    int                             m_index        = 0;
    std::vector<PascalStatement>    m_flat;
    std::map<int, size_t>           m_indexes;          // of statements, by their first offsets
    int                             m_end          = 0;
    bool                            m_isGood       = true;
    int                             m_failedOffset = 0;
};
