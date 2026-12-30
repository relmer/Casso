#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeNode
//
//  What the code is known to use some words as. A record has a part for each
//  offset the code uses in it, and a pointer has the node of what it is to. Words
//  the code uses in two ways have an alternate for each, as a variant record does.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalTypeNode
{
    enum class Kind
    {
        None,
        Word,            // an integer, a character, a Boolean, or a pointer
        Real,
        LongInteger,
        Set,
        String,
        Bytes,           // packed characters
        Array,
        PackedArray,
        Record,
        File,
        Alternates,
    };

    //  Bits of `uses`, for what a word is used as.
    static constexpr int  kInteger = 1;
    static constexpr int  kBoolean = 2;
    static constexpr int  kChar    = 4;
    static constexpr int  kPointer = 8;
    static constexpr int  kColor   = 16;
    static constexpr int  kSoft    = 32;        // arithmetic, which a character can have too, in SUCC and PRED
    static constexpr int  kNumber  = 64;        // a constant that isn't 0 or 1
    static constexpr int  kFlag    = 128;       // the constant 0 or 1

    using Bits = std::tuple<int, int, int>;     // a packed field: its word, first bit and width

    Kind                 kind        = Kind::None;
    int                  words       = 0;   // the size, 0 when nothing indicates it
    int                  length      = 0;   // of a string or packed characters
    int                  uses        = 0;
    int                  stored      = 0;   // the uses of the values that are stored in it
    int                  target      = -1;   // of a pointer, and a file's component
    int                  element     = -1;   // of an array or a set
    int                  index       = -1;   // a word with the uses of an array's index
    int                  low         = 0;   // a range check's limits: a word's, or an array index's
    int                  high        = 0;
    int                  largest     = 0;   // the largest constant index
    int                  perWord     = 0;   // elements of a packed array
    int                  bits        = 0;
    bool                 hasRange    = false;
    bool                 isSet       = false;   // bits that are a set
    bool                 isWhole     = false;   // a record even with one field, since a WITH is of it
    bool                 isUnchecked = false;   // stored to with no range check
    std::set<int>        bases;   // what the code subtracts from an index with no range check
    std::map<int, int>   fields;
    std::map<Bits, int>  bitFields;
    std::vector<int>     alternates;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeGraph
//
//  The type nodes of a program. Two nodes the code uses as one type are made
//  one, and then either index leads to it.
//
////////////////////////////////////////////////////////////////////////////////

class PascalTypeGraph
{
public:
    using Kind = PascalTypeNode::Kind;

    int                     Add         (Kind kind = Kind::None);
    PascalTypeNode        & Get         (int node)       { return m_nodes[(size_t) Find (node)]; }
    const PascalTypeNode  & Get         (int node) const { return m_nodes[(size_t) Find (node)]; }
    int                     Find        (int node) const;
    int                     GetWords    (int node) const { return GetWords (node, 0); }

    //  Whether a packed field has a byte that is more bits than its range takes.
    //  The compiler makes one of the last field in a word that isn't the record's
    //  last word.
    static bool             IsWidened   (const PascalTypeNode::Bits & bits, const PascalTypeNode & field);

    //  The node, or the part of it, that is of a kind and a size. A size of 0 is
    //  one that isn't known.
    int                     Need        (int node, Kind kind, int words = 0);
    int                     NeedWord    (int node, int uses = 0);
    //  What a pointer is to is a record until all the code uses is its first
    //  word, as a pointer to a record and one to its first field are the same.
    int                     GetTarget   (int pointer);
    int                     GetField    (int node, int offset);
    int                     GetBits     (int node, int word, int bit, int width);
    int                     GetElement  (int node, int words);
    int                     GetPacked   (int node, int perWord, int bits);
    int                     GetByte     (int node);

    //  The code copies one to the other, or has one parameter for both.
    void                    Unify       (int a, int b);
    void                    SetWords    (int node, int words);

private:
    static constexpr int  kMaxDepth = 64;

    int   GetWords       (int node, int depth) const;
    void  MakeRecord     (int node);
    void  MakeAlternates (int node);
    int   NeedAlternate  (int node, Kind kind, int words);
    void  Merge          (int into, int from);
    bool  IsPart         (int node, int whole) const;

    static bool  IsSmaller (int words, int other) { return words > 0 && other > 0 && words < other; }

    std::vector<PascalTypeNode>  m_nodes;
    std::vector<int>             m_links;     // to the node each was made one with, or itself
};
