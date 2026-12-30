#pragma once

#include "Debugger/Pascal/PascalDeclarations.h"
#include "Debugger/Pascal/PascalListingReader.h"
#include "Debugger/Pascal/PascalTokenizer.h"

class PascalRecordLayout;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser
//
//  Reads the declarations of a listing, and places each variable where the
//  compiler did. The listing has the word the next variable goes in on every
//  line, so a type Casso can't read becomes an unknown one of the size up to
//  the next line's offset, and the variables after it are at their words.
//
////////////////////////////////////////////////////////////////////////////////

class PascalDeclarationParser
{
public:

    static PascalDeclarations  Parse (const PascalListing & listing);

    //  A type as a program writes it, for a variable of the scope. False with
    //  outError when the text is not one.
    static bool  TryParseType (std::string_view text, int scope, PascalDeclarations & ioDeclarations, int & outType, std::string & outError);

private:
    static PascalDeclarations  ParseWith (const PascalListing & listing, PascalDeclarations declarations);

    using Lines = std::vector<const PascalListingLine *>;

    struct Token
    {
        PascalToken                token;
        const PascalListingLine  * line = nullptr;     // null for the text of TryParseType
    };

    struct Pointer
    {
        int          type = -1;
        std::string  target;
    };

    //  The variables of a declaration whose type is not known.
    struct Unknown
    {
        size_t                     first = 0;
        const PascalListingLine  * line  = nullptr;     // where the declaration ends, null for none
    };

    //  A type or a procedure this deep is damaged text.
    static constexpr int  kMaxDepth = 32;

    explicit PascalDeclarationParser (PascalDeclarations & declarations) : m_declarations (declarations) {}

    static int   GetHomeSegment (const PascalListing & listing, int & outFirstLine);
    static int   FindUsesEnd    (const PascalListing & listing, int home);
    static void  AddTokens      (std::string_view text, const PascalListingLine * line, PascalTokenizer & ioTokenizer, std::vector<Token> & ioTokens);
    void         SetLines       (Lines lines);

    //  The tokens.
    const PascalToken        & Peek               (size_t ahead = 0) const;
    const PascalListingLine  * GetLine            () const;
    bool                       IsAtEnd            () const { return m_at >= m_tokens.size(); }
    bool                       Accept             (std::string_view word);
    bool                       TryTakeIdentifiers (std::string_view end, std::vector<std::string> & outIdentifiers);
    static bool                IsSection          (const PascalToken & token);
    static bool                IsIdentifier       (const PascalToken & token) { return token.kind == PascalToken::Kind::Identifier && !IsSection (token); }
    void                       SkipPastSemicolon  ();
    void                       SkipBody           ();
    void                       AddProblem         (const std::string & text);

    //  The declarations.
    PascalScope  & GetScope         (int scope) { return m_declarations.scopes[(size_t) scope]; }
    int            AddScope         (const std::string & identifier, const PascalListingLine & line, int parent, bool isGlobal);
    void           ParseProgram     (int home);
    void           ParseBlock       (int scope, bool isInterface, int depth);
    void           ParseConstants   (int scope);
    void           ParseTypes       (int scope);
    void           ParseVariables   (int scope);
    void           ParseProcedure   (int scope, bool isInterface, int depth);
    void           ParseParameters  (int scope, bool isFunction);
    void           PlaceParameters  (int scope);
    void           TakeOffset       (int scope, int offset);
    void           ResolvePointers  (int scope);
    int            FindNextOffset   (const PascalListingLine & after) const;

    //  The types. One that can't be read is PascalTypes::kUnknown, with a
    //  problem added.
    int          ParseType        (int scope, int depth);
    int          ParseArray       (int scope, bool isPacked, int depth);
    int          ParseRecord      (int scope, bool isPacked, int depth);
    bool         TryParseFields   (int scope, const std::string & variant, int depth, PascalRecordLayout & ioLayout);
    bool         TryParseVariants (int scope, int depth, PascalRecordLayout & ioLayout);
    int          ParseSimpleType  (int scope);
    int          ParseEnumeration (int scope);
    int          ParseSubrange    (int scope);
    bool         TryParseConstant (int scope, PascalConstant & outConstant);
    bool         TryParseLength   (int scope, int & outLength);
    static bool  TryParseNumber   (const std::string & text, bool isNegative, PascalConstant & outConstant);

    PascalDeclarations   & m_declarations;
    Lines                  m_lines;
    std::vector<Token>     m_tokens;
    size_t                 m_at = 0;
    std::vector<Pointer>   m_pointers;     // to types not declared yet
    Unknown                m_unknown;
};
