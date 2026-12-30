#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPart
//
//  A field of a record or an element of an array: its type, the word it is in
//  from the start of the whole, and its bits in that word when it is packed. A
//  width of 0 is a part that takes whole words.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalPart
{
    int  type      = -1;
    int  offset    = 0;
    int  bitOffset = 0;
    int  bitWidth  = 0;

    bool  operator== (const PascalPart & other) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalField
//
////////////////////////////////////////////////////////////////////////////////

struct PascalField
{
    std::string  identifier;
    PascalPart   part;
    std::string  variant;     // the case labels of its variant, empty for a field every record has
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalType
//
//  A type of an Apple Pascal variable. The types it is made from are indexes
//  into the PascalTypes it is in, so a record can have a pointer to itself.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalType
{
    enum class Kind
    {
        Unknown,         // a word that nothing declares
        Integer,
        LongInteger,     // `length` digits
        Real,
        Boolean,
        Char,
        String,          // `length` characters at most
        Subrange,
        Enumeration,
        Set,
        Array,
        Record,
        Pointer,
        File,            // with no base, an untyped FILE
        Count_,
    };

    Kind                      kind     = Kind::Unknown;
    std::string               identifier;       // of a type a program declares, or a predeclared one
    int                       size     = 1;     // in words
    int                       bits     = 0;     // the bits a packed one takes, or 0 when it takes whole words
    int                       first    = 0;     // the ordinals of a subrange, an enumeration, or an array's index
    int                       last     = 0;
    int                       length   = 0;
    int                       base     = -1;    // what a subrange, set, array, pointer, or file is of
    int                       index    = -1;    // the type of an array's index
    bool                      isPacked = false;
    int                       perWord  = 0;     // the elements in a word of a packed array, or 0
    std::vector<std::string>  identifiers;      // of an enumeration
    std::vector<PascalField>  fields;           // of a record, in the order the program has them
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes
//
//  The types of a program, with the sizes and the packing of the compiler. Every
//  Make returns the index of the type it adds, or that of an unknown word when
//  the type can't be made.
//
////////////////////////////////////////////////////////////////////////////////

class PascalTypes
{
public:

    //  The predeclared types, which every program has.
    static constexpr int  kUnknown     = 0;
    static constexpr int  kInteger     = 1;
    static constexpr int  kReal        = 2;
    static constexpr int  kBoolean     = 3;
    static constexpr int  kChar        = 4;
    static constexpr int  kString      = 5;
    static constexpr int  kText        = 6;
    static constexpr int  kInteractive = 7;

    static constexpr int  kWordBits        = 16;
    static constexpr int  kCharBits        = 8;
    static constexpr int  kCharsPerWord    = 2;
    static constexpr int  kDigitsPerWord   = 4;
    static constexpr int  kMaxStringLength = 255;
    static constexpr int  kMaxLongDigits   = 36;
    static constexpr int  kMaxSetOrdinal   = 511;
    static constexpr int  kMaxSize         = 0x7FFF;     // words in 64K

    //  A file variable: its state, and then the block of its disk and the
    //  buffer variable of a typed one. On the Apple ///, a file with no type has
    //  the room for a block too.
    static constexpr int  kFileStateSize         = 40;
    static constexpr int  kFileBufferStart       = 300;
    static constexpr int  kApple3FileBufferStart = 550;

    PascalTypes();

    const PascalType  & Get      (int type) const { return m_types[IsType (type) ? (size_t) type : 0]; }
    bool                IsType   (int type) const { return type >= 0 && type < (int) m_types.size(); }
    size_t              GetCount () const { return m_types.size(); }

    //  Files of the sizes they have on the Apple ///, for every file type made
    //  after it, TEXT, and INTERACTIVE.
    void  SetApple3          ();
    int   GetFileStateSize   () const { return m_isApple3 ? kApple3FileBufferStart : kFileStateSize; }
    int   GetFileBufferStart () const { return m_isApple3 ? kApple3FileBufferStart : kFileBufferStart; }

    //  The parts of a file's state. The Apple /// has two of them in one word.
    PascalPart  GetFileEof  () const { return m_isApple3 ? PascalPart { kBoolean, 1, 1, 1 } : PascalPart { kBoolean, 2, 0, 0 }; }
    PascalPart  GetFileEoln () const { return m_isApple3 ? PascalPart { kBoolean, 1, 0, 1 } : PascalPart { kBoolean, 1, 0, 0 }; }
    PascalPart  GetFileOpen () const { return PascalPart { kBoolean, m_isApple3 ? 3 : 5, 0, 0 }; }

    int   MakeUnknown     (int size);
    int   MakeSubrange    (int base, int first, int last);
    int   MakeEnumeration (std::vector<std::string> identifiers);
    int   MakeSet         (int base);
    int   MakeArray       (int index, int element, bool isPacked);
    int   MakeRecord      (std::vector<PascalField> fields, int size, bool isPacked);
    int   MakePointer     (int target);
    int   MakeFile        (int element);
    int   MakeString      (int length);
    int   MakeLongInteger (int digits);

    //  Whether a part of a record is in the words or the bits of another.
    static bool  IsWithin (const PascalPart & part, const PascalPart & whole, const PascalTypes & types);

    //  Fields in place of a record's.
    void  SetFields       (int type, std::vector<PascalField> fields) { m_types[(size_t) type].fields = std::move (fields); }

    //  A type with an identifier. A type that has one already is
    //  copied, since both identifiers are the program's.
    int   SetIdentifier   (int type, const std::string & identifier);

    //  A pointer's target, for one the program declares after the pointer.
    void  SetTarget       (int pointer, int target) { m_types[(size_t) pointer].base = target; }

    //  The type a subrange is of, or the type itself.
    int   GetHost         (int type) const;
    bool  IsOrdinal       (int type) const;

    //  A value of several words that a procedure gets by its address.
    bool  IsStructured    (int type) const;

    //  The element with an index's ordinal, which is in the array's range.
    PascalPart   GetElement (int array, int ordinal) const;

    //  As a program writes it: the identifier, or the type for one with none.
    std::string  GetText    (int type) const;

    //  What a declaration of the type has after its `=`. A record's fields
    //  aren't in it.
    std::string  GetDefinition (int type) const;

    //  An ordinal as a program writes it: a number, a character, or an
    //  enumeration's identifier.
    std::string  GetOrdinalText (int type, int ordinal) const;

private:

    int          Add          (PascalType type);
    static int   CountBits    (int last);
    std::string  GetArrayText (const PascalType & type) const;

    std::vector<PascalType>  m_types;
    bool                     m_isApple3 = false;
};
