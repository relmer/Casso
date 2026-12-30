#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCell
//
//  A variable's first word: the procedure whose frame it is in, by its index in
//  the tree, and its word there, from 1. A system cell is a variable of Apple's
//  operating system, and a unit cell is one of a unit in another segment.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalCell
{
    static constexpr int  kSystem   = -1;   // a variable of the operating system
    static constexpr int  kLastFile = 4;   // of the operating system's variables, INPUT, OUTPUT, and KEYBOARD are 2 to 4
    static constexpr int  kUnit     = -100;   // less a segment's number: a variable of that unit

    int  scope  = 0;
    int  offset = 0;

    auto  operator<=> (const PascalCell & other) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalOperator
//
////////////////////////////////////////////////////////////////////////////////

enum class PascalOperator
{
    None,
    Add, Subtract, Multiply, Divide, Div, Mod,
    And, Or, Not, Negate,
    Equal, NotEqual, Less, LessEqual, Greater, GreaterEqual, In,
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueClass
//
//  What the p-code uses a value as. Word is one the code doesn't settle: an
//  integer, a character, a Boolean, or a pointer.
//
////////////////////////////////////////////////////////////////////////////////

enum class PascalValueClass
{
    None,            // a statement, with no value
    Word,
    Integer,
    Boolean,
    Char,
    Pointer,
    Real,
    String,
    LongInteger,
    Set,
    PackedChars,
    Structure,       // words compared or copied as a whole
    Variable,        // the address of any variable, as MOVELEFT takes
    Color,           // TURTLEGRAPHICS' SCREENCOLOR
    File,
};





struct PascalRoutine;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpression
//
//  A node of a decompiled statement: a value, or a place that has one. A place is
//  a variable or a part of one, and its address is a value too. The nodes of a
//  program are in its PascalTree, which frees them.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalExpression
{
    enum class Kind
    {
        //  Values
        Number,            // a word's constant, `number`
        Nil,
        Words,             // a constant of several words: a real, a set, or a long integer
        Chars,             // a constant's characters, `text`
        Address,           // of the place `a`
        Load,              // the `words` words at the place `a`
        Check,             // `a`, with a range check from `low` to `high`
        Unary,
        Binary,
        Compare,
        Float,             // the integer `a` as a real, which has no text
        Lengthen,          // the integer `a` as a long integer, which has no text
        Adjust,            // the set or long integer `a` made `words` long, which has no text
        SetOne,            // the set of `a`
        SetRange,          // the set from `a` to `b`
        Call,              // of a procedure of the program
        Routine,           // of a predeclared one
        //  Places
        Variable,          // `cell`
        Target,            // what the address in the value `a` is of
        Part,              // `low` words into the place `a`
        Element,           // `b` of an array at `a`, whose elements take `words`
        PackedElement,     // `b` of an array at `a` with `low` elements of `high` bits in a word
        Byte,              // the character `b` of a string or of packed characters at `a`
        Bits,              // `low` bits from bit `high` of the word at `a`
    };

    Kind                                   kind       = Kind::Number;
    PascalOperator                         op         = PascalOperator::None;
    PascalValueClass                       value      = PascalValueClass::Word;     // of a constant, an operation or a compare's operands
    PascalExpression                     * a          = nullptr;
    PascalExpression                     * b          = nullptr;
    int                                    number     = 0;
    int                                    words      = 1;
    int                                    low        = 0;
    int                                    high       = 0;
    int                                    base       = 0;          // an index's least value, which the code subtracts
    bool                                   isLong     = false;      // a constant written with LDCI
    bool                                   isChecked  = false;      // an index with a range check, `low` to `high` or a string's
    bool                                   isPacked   = false;      // characters that aren't a string
    bool                                   hasCount   = false;      // a set with its count, as it is on the stack
    std::string                            text;
    std::vector<Word>                      constant;
    PascalCell                             cell;
    const PascalRoutine                  * routine    = nullptr;
    int                                    segment    = 0;          // of a call
    int                                    procedure  = 0;
    std::vector<PascalExpression *>        arguments;               // in the order the source has them
    int                                    offset     = 0;          // of the first instruction, from the procedure's first

    //  What the value is, where `value` can be what its operands are.
    PascalValueClass  GetClass () const { return (kind == Kind::Compare) ? PascalValueClass::Boolean : value; }

    bool  IsPlace  () const { return kind >= Kind::Variable; }
    bool  IsNumber () const { return kind == Kind::Number; }
    bool  IsNumber (int other) const { return kind == Kind::Number && number == other; }

    //  A Boolean the compiler has made 0 or 1.
    bool  IsOrdinalBoolean () const { return kind == Kind::Binary && op == PascalOperator::And && b->IsNumber (1); }
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriteItem
//
//  A value of a WRITE, with its field widths, or null for one the code has no
//  width for.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalWriteItem
{
    PascalValueClass    type   = PascalValueClass::Integer;
    PascalExpression  * value  = nullptr;
    PascalExpression  * width  = nullptr;
    PascalExpression  * digits = nullptr;     // after a real's point
    int                 count  = 0;           // of packed characters
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStatement
//
//  A statement, or before PascalStructurer has run, one the code has in a row: an
//  assignment, a call, or a jump. `first` to `end` is the code of its first line.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalCaseArm
{
    std::vector<int>                     labels;
    std::vector<struct PascalStatement>  body;
};


struct PascalStatement
{
    enum class Kind
    {
        Assign,          // `target` := `value`
        Call,            // `value`
        Write,           // WRITE or WRITELN of `items` to `target`
        Read,            // READ or READLN
        Jump,            // to `jump`
        Branch,          // to `jump` when `value` is false
        Select,          // the jump to a case table, by `value`
        Table,           // the case table
        Return,
        //  From here, made by PascalStructurer
        Empty,           // only a place for a label
        If,
        While,
        Repeat,
        For,
        With,
        Case,
        Goto,
        Block,
    };

    Kind                           kind       = Kind::Assign;
    int                            first      = 0;
    int                            code       = 0;           // the first instruction that isn't a NOP
    int                            end        = 0;
    PascalExpression             * target     = nullptr;
    PascalExpression             * value      = nullptr;
    PascalExpression             * limit      = nullptr;     // of a FOR
    int                            words      = 1;           // assigned
    int                            jump       = -1;
    bool                           isLine     = false;       // WRITELN or READLN
    bool                           isIo       = false;       // it can have a check of IORESULT after it
    bool                           isDown     = false;       // DOWNTO
    bool                           isChecked  = false;       // it has the check
    bool                           hasLabel   = false;       // the target of a GOTO
    int                            label      = -1;          // the offset a GOTO to it has
    std::vector<PascalWriteItem>   items;
    std::vector<PascalStatement>   body;
    std::vector<PascalStatement>   otherwise;                // ELSE
    std::vector<PascalCaseArm>     arms;
    std::vector<int>               targets;                  // a table's, for each value from `low`, or -1 for the one with no arm
    int                            low        = 0;
    int                            tail       = -1;          // the code after the body, that ends a loop
    int                            tailEnd    = -1;
    PascalCell                     temporary;                // of a WITH or a FOR
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCopy
//
//  A structured value parameter: the parameter's word has an address, and the
//  procedure's first instructions copy the value from it.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalCopy
{
    int   parameter = 0;
    int   offset    = 0;
    int   words     = 0;
    int   length    = 0;          // a string's, or 0
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalFileOpening
//
//  A file variable, which the procedure's first instructions open. `words` is the
//  size of the file's components, or one of these.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalFileOpening
{
    static constexpr int  kInteractive = 0;
    static constexpr int  kUntyped     = -1;
    static constexpr int  kText        = -2;

    int  offset = 0;
    int  words  = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTreeProcedure
//
////////////////////////////////////////////////////////////////////////////////

struct PascalTreeProcedure
{
    static constexpr int  kResultWords = 2;                    // the frame's first words, for a function of any type

    int                           segment        = 0;
    int                           number         = 0;
    int                           lexLevel       = 0;
    int                           parent         = -1;         // the index of the procedure it is declared in
    int                           frame          = -1;         // the index of the one whose frame it uses: this one, or the program for a unit's body
    int                           unit           = -1;         // the index of the body of the unit it is declared in, for a unit's body too
    int                           address        = 0;          // in its segment
    int                           parameterWords = 0;          // with a function's two result words
    int                           dataWords      = 0;
    int                           resultWords    = 0;
    int                           length         = 0;          // the offset of its return
    bool                            isAssembly     = false;
    std::string                     failure;   // why it isn't decompiled, or empty
    int                             failureOffset  = 0;
    std::vector<PascalStatement>    statements;
    std::vector<PascalCopy>         copies;
    int                             firstTemporary = 0;   // the first word the compiler added, or 0 for none
    std::vector<PascalFileOpening>  files;   // the files of its variables, in the order it opens them
    std::vector<int>                loadedSegments;   // the units and segments the program loads as it starts
    std::vector<int>                startedUnits;   // the units whose bodies it runs as it starts
    std::map<int, std::string>      identifiers;   // those the code file has for its variables, by word
    int                             firstPrivate   = 0;   // the first word of the ones a unit has after IMPLEMENTATION, or 0

    bool  IsFunction () const { return resultWords > 0; }
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTree
//
//  The procedures of a code file as statements and expressions.
//
////////////////////////////////////////////////////////////////////////////////

class PascalTree
{
public:
    //  The first word of a cell that is a WITH's address, and not a word of a
    //  frame.
    static constexpr int  kFirstWith = 0x10000;

    PascalExpression &                 Add           (PascalExpression::Kind kind);
    PascalExpression &                 AddNumber     (int number);
    int                                Find          (int segment, int number) const;     // the index, or -1

    //  The outer block whose variables a procedure's global loads are of.
    int                                GetBase       (int procedure) const;
    int                                GetFrame      (int procedure) const { return procedures[(size_t) procedure].frame; }

    //  How many procedures one is inside, 0 for the program's outer block.
    int                                GetDepth      (int procedure) const { return procedures[(size_t) procedure].lexLevel - ((program >= 0) ? procedures[(size_t) program].lexLevel : 0); }

    std::vector<PascalTreeProcedure>  procedures;
    std::map<int, std::string>        segments;       // identifiers, by number
    int                               program = -1;   // the index of the outer block, or -1 for a unit alone

private:
    std::deque<PascalExpression>      m_expressions;
};
