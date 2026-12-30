#pragma once

#include "Debugger/Pascal/PascalTree.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack
//
//  The p-machine's stack with expressions for its values, and the statements that
//  the instructions so far have made. PCodeExpressionBuilder runs the instructions.
//
////////////////////////////////////////////////////////////////////////////////

class PCodeExpressionStack
{
public:
    PCodeExpressionStack (PascalTree & tree, int procedure) :
        m_tree      (tree),
        m_procedure (procedure)
    {
    }

    const std::vector<PascalStatement>  & GetStatements  () const { return m_statements; }
    std::vector<PascalStatement>          TakeStatements ()      { return std::move (m_statements); }

    //  The first word of the frame that has a value the compiler put there for
    //  a string function, or 0.
    int                                   GetFirstTemporary () const { return m_firstTemporary; }

protected:
    using Kind  = PascalExpression::Kind;
    using Class = PascalValueClass;

    static constexpr int  kRealWords    = 2;

    void                Fail          () { m_isGood = false; }
    void                Push          (PascalExpression * expression) { m_stack.push_back (expression); }
    void                PushAddress   (PascalExpression * place);
    void                PushLoad      (PascalExpression * place, int words);
    PascalExpression *  Pop           ();
    PascalExpression *  PopReal       ();
    PascalExpression *  PopSet        ();
    PascalExpression *  PopLong       ();
    PascalExpression *  PopCounted    (Class value);
    PascalExpression *  PopPlace      ();
    PascalExpression *  PopBits       ();
    PascalExpression *  PopString     ();
    PascalExpression *  PopArgument   (int & ioWords);
    int                 PopConstant   ();

    PascalExpression *  Add           (Kind kind);
    PascalExpression *  AddUnary      (PascalOperator op, Class value, PascalExpression * a, int words);
    PascalExpression *  AddBinary     (PascalOperator op, Class value, PascalExpression * a, PascalExpression * b, int words);
    PascalExpression *  AddCompare    (PascalOperator op, Class value, PascalExpression * a, PascalExpression * b, int words);
    PascalExpression *  AddRoutine    (std::string_view identifier, std::vector<PascalExpression *> arguments);
    PascalExpression *  AddVariable   (int scope, int offset);
    PascalExpression *  AddPart       (PascalExpression * place, int words);
    PascalExpression *  GetPlace      (PascalExpression * address);
    PascalExpression *  AsString      (PascalExpression * address);
    PascalExpression *  AsBytes       (PascalExpression * address, PascalExpression * index);
    void                SetIndex      (PascalExpression & ioElement, PascalExpression * index);

    int                 FindScope     (int levels) const;

    PascalStatement  &  AddStatement  (PascalStatement::Kind kind);
    void                AddAssign     (PascalExpression * target, PascalExpression * value, int words);
    void                AddCall       (PascalExpression * call);
    void                AddWrite      (Class type, int fields);
    void                AddRead       (Class type, int words);
    void                AddIo         (PascalExpression * call);
    void                NoteTemporary (const PascalCell & cell);

    PascalTree                               & m_tree;
    int                                        m_procedure      = 0;
    std::vector<PascalExpression *>            m_stack;
    std::vector<PascalStatement>               m_statements;
    std::map<PascalCell, PascalExpression *>   m_strings;                // the string in a word the compiler added
    std::set<PascalCell>                       m_emptied;                // such words with an empty string
    int                                        m_firstTemporary = 0;
    bool                                       m_isGood         = true;
    int                                        m_offset         = 0;     // of the instruction
    int                                        m_next           = 0;     // of the one after it
    int                                        m_start          = 0;     // of the statement
    int                                        m_code           = -1;
};
