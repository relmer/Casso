#pragma once

#include "Debugger/Pascal/PascalDeclarations.h"
#include "Debugger/Pascal/PascalListingCheck.h"
#include "Debugger/Pascal/PascalTokenizer.h"

struct PascalLineRange;
struct PCodeLine;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUse
//
//  Something a statement has in its text or in its p-code.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalUse
{
    enum class Kind
    {
        Variable,     // `a` is its scope, and `b` its word
        Write,        // a word stored in it, the same
        Call,         // `a` is the procedure's scope
        Number,       // `a`
        Char,         // `a`, which the code has as a number or a string
        Real,
        String,       // `text`
        Field,        // the text has a field, which can be of any record
        Count_,
    };

    Kind         kind = Kind::Variable;
    int          a    = 0;
    int          b    = 0;
    double       real = 0;
    std::string  text;

    auto  operator<=> (const PascalUse & other) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUseCheck
//
//  Whether the statements of a listing use the variables, the constants and the
//  procedures that their p-code does. An edit with the same length, as one
//  constant for another, is found only here.
//
//  It doesn't find a changed constant of a set or a long integer, or the label of a
//  GOTO, or a change to a number the compiler has in the statement's code too.
//
////////////////////////////////////////////////////////////////////////////////

class PascalUseCheck
{
public:
    PascalUseCheck (const PascalListing & listing, const PascalListingCheck::Segments & segments);

    //  False, with the first difference as the reason. A procedure whose code was
    //  altered isn't checked, since what it runs is not known.
    bool  Check (int segment, const PascalCodeSegment & code, std::string & outReason) const;

private:
    //  Each use, and how many times it is there.
    using Uses = std::map<PascalUse, int>;

    //  The lines of one statement or more.
    struct Group
    {
        int                       line      = 0;
        std::vector<PascalToken>  tokens;
        bool                      isOpen    = false;     // it has a declaration too, so its uses aren't known
        Uses                      text;                  // what the code has to have
        Uses                      optional;              // what the code can have
        Uses                      code;
    };

    //  A parenthesis or a bracket the text is inside.
    struct Nest
    {
        bool  isSet     = false;
        bool  isSkipped = false;     // EXIT's and SIZEOF's, which don't use what they have
    };

    static constexpr double  kRealTolerance = 1e-6;

    std::vector<Group>  GetGroups      (int segment, int procedure) const;
    static bool         IsFinished     (const PascalToken & token);
    void                ReadText       (int scope, Group & ioGroup, std::map<int, int> & ioLabels) const;
    void                ReadIdentifier (int scope, const Group & group, size_t at, bool isSoft, Uses & ioText, Uses & ioOptional) const;
    static PascalUse    GetUse         (const PascalConstant & constant);
    static bool         TryGetConstant (const PascalToken & token, PascalConstant & outConstant);
    void                ReadCode       (int scope, int segment, const PCodeLine & line, Uses & ioCode) const;
    void                AddVariable    (int scope, int word, bool isWrite, Uses & ioCode) const;
    bool                CheckLabels    (int procedure, const std::vector<PCodeLine> & lines, const std::map<int, int> & labels, std::string & outReason) const;
    bool                CheckGroups    (const std::vector<Group> & groups, std::string & outReason) const;

    int                 GetGlobalScope (int scope) const;
    int                 FindProcedure  (int scope, const std::string & identifier) const;
    bool                IsKnown        (int scope) const;
    bool                IsWord         (const PascalVariable & variable) const;
    bool                HasPart        (int type, PascalType::Kind kind) const;
    std::string         GetText        (const PascalUse & use) const;
    static int          Count          (const Uses & uses, const PascalUse & use);
    static bool         IsLimit        (const std::vector<PCodeLine> & lines, size_t at);

    const PascalListing                       & m_listing;
    std::map<int, int>                          m_numbers;   // the listing's number of a segment, by the code's
    std::map<int, PascalCodeSegment const *>    m_segments;
    PascalDeclarations                          m_declarations;
    std::vector<std::vector<PascalToken>>       m_tokens;   // of each line
    std::set<std::string>                       m_fields;
    std::set<int>                               m_gotoLabels;
};
