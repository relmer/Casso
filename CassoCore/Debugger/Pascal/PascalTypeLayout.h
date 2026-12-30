#pragma once

#include "Debugger/Pascal/PascalDeclarations.h"
#include "Debugger/Pascal/PascalTypeInference.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout
//
//  Makes the declarations of a decompiled program from its type nodes: each word of
//  a frame is in one variable, with an identifier from its place. A type the program
//  has to declare gets an identifier too, and so does each field.
//
////////////////////////////////////////////////////////////////////////////////

class PascalTypeLayout
{
public:
    PascalTypeLayout (PascalTree & tree, PascalTypeInference & inference) : m_tree (tree), m_inference (inference), m_graph (inference.GetGraph()) {}

    //  A scope for each procedure of the tree, by the same index. After them
    //  are those of the units and the system whose variables the program uses.
    void  Run (PascalDeclarations & outDeclarations);

    //  The types that need a declaration, each after the ones it is made of.
    const std::vector<int>           & GetTypes () const { return m_declared; }

    //  The type of the record each WITH has, by its cell.
    const std::map<PascalCell, int>  & GetWiths () const { return m_withs; }

    //  The identifiers of variables of the frames that aren't in the file.
    const std::map<int, int>         & GetOthers() const { return m_others; }

private:
    using Kind = PascalTypeNode::Kind;
    using Node = PascalTypeNode;

    struct Item
    {
        int   offset = 0;
        int   words  = 1;
        int   type   = 0;
        int   bit    = 0;
        int   width  = 0;
    };

    static constexpr int  kProgram = 1;       // the segment of a program's outer block

    void         Fill            (int node, int room, int depth);
    void         FillArray       (int node, int room, int depth);
    void         FillRecord      (int node, int room, int depth);

    int          MakeType        (int node);
    int          MakeWord        (int node);
    int          MakeSet         (int node);
    int          MakeArray       (int node);
    int          MakeRecord      (int node);
    int          MakeVariants    (const std::vector<int> & types);
    int          MakePacked      (int node, const std::vector<Item> & parts, const std::vector<Item> & packed);
    int          MakeBits        (const std::vector<Item> & items);
    int          MakeFiller      (int words);
    int          MakeRange       (int low, int high);
    int          MakeCharRange   (int low, int high);
    int          MakeColor       ();
    void         MakeTargets     ();

    void         Declare         (int type);
    void         DeclareTypes    ();
    void         AddProcedure    (int procedure);
    bool         IsOuter         (int procedure) const { return procedure == m_tree.program || m_tree.procedures[(size_t) procedure].unit == procedure; }
    void         AddParameters   (int procedure, PascalScope & ioScope);
    void         AddLocals       (int procedure, PascalScope & ioScope);
    void         AddOthers       ();
    void         AddVariable     (PascalScope & ioScope, const std::string & identifier, int type, int offset);
    std::string  GetSuffix       (int procedure) const;
    static bool  IsPrintable     (int low, int high) { return low >= ' ' && high <= '~'; }

    PascalTree                          & m_tree;
    PascalTypeInference                 & m_inference;
    PascalTypeGraph                     & m_graph;
    PascalDeclarations                  * m_declarations = nullptr;
    std::map<int, int>                    m_types;   // by node
    std::set<int>                         m_filled;
    std::set<int>                         m_making;
    std::deque<std::pair<int, int>>       m_pointers;   // a pointer's type, and the node of its target
    std::map<PascalCell, int>             m_withs;
    std::map<int, int>                    m_others;   // the scope of the variables of a unit or the system
    std::map<int, int>                    m_pointerTypes;   // by the node of the target
    std::vector<int>                      m_declared;
    std::set<int>                         m_visited;
    std::set<int>                         m_plain;   // the nodes of words that can't be a record: parameters and results
    std::deque<int>                       m_targets;   // of pointers, which can be declared after them
    std::map<std::string, std::string>    m_definitions;   // the identifiers of types by what they are
    std::set<std::string>                 m_needed;   // the types that need an identifier, by what they are
    std::map<std::string, int>            m_counts;   // of the identifiers with each prefix
    int                                   m_records      = 0;
    int                                   m_color        = -1;
};
