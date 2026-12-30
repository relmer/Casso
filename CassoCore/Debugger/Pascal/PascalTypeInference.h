#pragma once

#include "Debugger/Pascal/PascalTree.h"
#include "Debugger/Pascal/PascalTypeGraph.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalInferredParameter
//
//  A parameter of a procedure: its first word, its size there, and whether the
//  word has the address of the caller's variable.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalInferredParameter
{
    int   offset        = 0;
    int   words         = 1;
    bool  isByReference = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference
//
//  Works out the types of a program's variables from what the code does with
//  them. An instruction's kind sets the type of what it uses, and a value that goes
//  from one variable to another, or to a parameter, makes both the same type.
//
////////////////////////////////////////////////////////////////////////////////

class PascalTypeInference
{
public:
    explicit PascalTypeInference (PascalTree & tree) : m_tree (tree) {}

    void  Run();

    PascalTypeGraph                             & GetGraph      ()       { return m_graph; }
    const std::map<PascalCell, int>             & GetCells      () const { return m_cells; }
    std::vector<PascalInferredParameter>          GetParameters (int procedure) const;

    //  The first word of a procedure's frame that the compiler added, or the one
    //  after its last.
    int                                           GetFirstTemporary (int procedure) const { return m_firstTemporaries[(size_t) procedure]; }

    //  The node of a procedure's variable at a word, made when there isn't one.
    int                                           GetCell       (const PascalCell & cell);

private:
    using Kind      = PascalExpression::Kind;
    using Class     = PascalValueClass;
    using Statement = PascalStatement;
    using Node      = PascalTypeNode;

    //  A copy of more than a word, by the nodes of its two places.
    struct Move
    {
        int  target = -1;
        int  source = -1;
        int  words  = 0;
    };

    void  FindWiths           (int procedure, std::vector<Statement> & ioBody);
    bool  IsWith              (int procedure, const std::vector<Statement> & body, size_t at) const;
    bool  IsOnlyWith          (int procedure, const PascalCell & cell);
    void  FindFirstTemporary  (int procedure);
    void  CheckFirstTemporary (int procedure);
    void  NoteFiles           (int procedure);
    void  NoteCopies          (int procedure);

    void  VisitBody        (const std::vector<Statement> & body);
    void  VisitStatement   (const Statement & statement);
    void  VisitAssign      (const Statement & statement);
    void  VisitItems       (const Statement & statement);
    void  VisitWith        (const Statement & statement);
    void  VisitCall        (const PascalExpression & call);
    void  VisitRoutine     (const PascalExpression & call);
    void  VisitArgument    (int procedure, int offset, const PascalExpression & argument);
    void  VisitClass       (const PascalExpression & value, Class type);
    void  Visit            (const PascalExpression & value);
    int   VisitPlace       (const PascalExpression & place);
    void  VisitIndex       (int array, const PascalExpression & place);
    void  VisitFile        (const PascalExpression & place);
    void  VisitElement     (const PascalExpression & value, const PascalExpression & set);
    void  VisitCompare     (const PascalExpression & value);
    void  VisitSet         (int node, const PascalExpression & value);

    int   GetValueWord     (const PascalExpression & value);           // the word node a value is from, or -1
    int   GetValueUses     (const PascalExpression & value) const;     // what it is used as when it has no node
    void  Flow             (const PascalExpression & value, int word);
    void  Flow             (const PascalExpression & a, const PascalExpression & b);
    void  SetRange         (int word, int low, int high);

    void  FindReferences   ();
    void  GuessReferences  ();
    void  FlowMoves        ();
    void  FlowPointers     ();
    void  FlowUses         ();
    void  JoinCells        ();
    bool  HasMore          (int node) const;

    PascalTree                                      & m_tree;
    PascalTypeGraph                                   m_graph;
    std::map<PascalCell, int>                         m_cells;
    std::map<PascalCell, PascalCell>                  m_joined;   // the variable each part of one is in
    std::map<PascalCell, int>                         m_parameters;   // the sizes of parameters, by their words
    std::set<PascalCell>                              m_references;   // the ones with a variable's address
    std::vector<std::pair<PascalCell, PascalCell>>    m_passed;   // a parameter a caller passes on, and the one it is passed to
    std::vector<Move>                                 m_moves;   // copies of more than a word
    std::vector<std::pair<int, int>>                  m_flows;   // words that have each other's values
    std::vector<int>                                  m_firstTemporaries;
    int                                               m_withs            = 0;
};
