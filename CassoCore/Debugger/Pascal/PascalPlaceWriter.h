#pragma once

#include "Debugger/Pascal/PascalDeclarations.h"
#include "Debugger/Pascal/PascalTree.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalOptionUse
//
//  Which code of a compiler option a statement has: `has` when the code of a check
//  is there, and `lacks` when it isn't where the option would add it.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalOptionUse
{
    bool  has   = false;
    bool  lacks = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPlaceWriter
//
//  The text of places: variables and the parts of them. A place in the tree is a
//  word of a frame and steps from it, and the declarations have the fields and the
//  elements that are there. The text of an index is PascalExpressionWriter's.
//
////////////////////////////////////////////////////////////////////////////////

class PascalPlaceWriter
{
public:
    using Expression = PascalExpression;

    PascalPlaceWriter (const PascalTree & tree, const PascalDeclarations & declarations, const std::map<PascalCell, int> & withs, const std::map<int, int> & others)
        : m_tree (tree), m_declarations (declarations), m_withs (withs), m_others (others) {}

    virtual ~PascalPlaceWriter() = default;

    PascalOptionUse   TakeRangeUse ()       { return std::exchange (m_range, {}); }
    PascalOptionUse   TakeIoUse    ()       { return std::exchange (m_io, {}); }

    //  Whether something in the text since the last call isn't what the code
    //  has, since no Pascal the declarations allow makes that code.
    bool              TakeInexact    ()       { return std::exchange (m_isInexact, false); }

    static std::string  Quote (std::string_view text);

protected:
    using Kind  = Expression::Kind;
    using Class = PascalValueClass;

    //  How tightly the last operator of a text binds.
    enum class Level
    {
        Relation,
        Sum,
        Term,
        Factor,
    };

    struct Text
    {
        std::string  text;
        Level        level = Level::Factor;
    };

    //  A variable or a part of one, and how many words into it the place is.
    struct Place
    {
        std::string  text;
        int          type      = 0;
        int          offset    = 0;
        bool         isIndexed = false;      // the text ends with an index
    };

    struct Want
    {
        enum class Kind { Word, Pointer, Real, LongInteger, Set, String, Bytes, Packed, Array, Bits, File, Size, Type, Any };

        Kind  kind  = Kind::Any;
        int   words = 0;
        int   bit   = 0;
        int   width = 0;
        int   type  = 0;
    };

    enum class Scalar
    {
        Integer,
        Char,
        Boolean,
        Pointer,
        Enumeration,
    };

    static constexpr int  kAnyType  = -1;
    static constexpr int  kMaxDepth = 12;
    static constexpr int  kMaxFound = 64;

    const PascalType &     Get              (int type) const { return m_declarations.types.Get (type); }
    Scalar                 GetScalar        (int type) const;
    int                    GetClassType     (Class value) const;

    bool                   IsFit            (int type, const Want & want) const;
    void                   Search           (const Place & from, const Want & want, int depth, std::vector<Place> & outFound, bool hasElements = false) const;
    static std::string     JoinIndex        (const Place & array, const std::string & index);
    Place                  Resolve          (const Place & from, const Want & want, int preferred = kAnyType);
    Place                  GetPlace         (const Expression & place);
    Place                  GetPlace         (const Expression & place, const Want & want, int preferred = kAnyType);
    Place                  GetVariable      (const PascalCell & cell);
    Place                  GetTarget        (const Expression & address);
    Place                  GetPointer       (const Place & from, int preferred = kAnyType);
    Place                  GetElement       (const Expression & element);
    Place                  GetByte          (const Expression & byte);
    Place                  GetAddressed     (const Expression & address);
    std::string            GetFile          (const Expression & file);
    void                   AddIndex         (Place & ioPlace, const Expression & element);
    const PascalVariable * FindVariable     (const PascalCell & cell) const;

    //  The type a word's value has with nothing done to it, or kAnyType for a
    //  constant, and the text of a word as a type or as it is.
    virtual int            GetType          (const Expression & value) = 0;
    virtual Text           GetWord          (const Expression & value, int want) = 0;
    virtual Text           GetNatural       (const Expression & value) = 0;

    static std::string     Enclose          (const Text & text, Level level);
    static const char *    GetOperator      (PascalOperator op);
    static Level           GetLevel         (PascalOperator op);

    const PascalTree                  & m_tree;
    const PascalDeclarations          & m_declarations;
    const std::map<PascalCell, int>   & m_withs;
    const std::map<int, int>          & m_others;
    PascalOptionUse                     m_range;
    PascalOptionUse                     m_io;
    bool                                m_isInexact = false;
};
