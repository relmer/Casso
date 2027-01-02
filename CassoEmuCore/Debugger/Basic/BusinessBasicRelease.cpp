#include "Pch.h"

#include "Debugger/Basic/BusinessBasicRelease.h"





//  In the order of Version: each release's NEWSTT, ERROR, and the instruction in ERROR that saves the
//  error's code. ERROR clears a flag first from release 1.23 on.
static constexpr BusinessBasicRelease  s_kReleases[] =
{
    { BusinessBasicRelease::Version::Basic10,  0x7313, 0x6866, 0x6866 },
    { BusinessBasicRelease::Version::Basic11,  0x69BF, 0x5E99, 0x5E99 },
    { BusinessBasicRelease::Version::Basic12,  0x68BA, 0x5D9A, 0x5D9A },
    { BusinessBasicRelease::Version::Basic123, 0x67ED, 0x5E3C, 0x5E40 },
    { BusinessBasicRelease::Version::Basic13,  0x67A6, 0x5D55, 0x5D59 },
};

//  The statement words from $80 and the words after $FF from $80, as the
//  Reference Manual lists them, in the order of the reserved word lists in
//  Apple's listing (research R19); a null is an unused token.
static constexpr const char * s_kStatementWords[] =
{
    "END", "FOR", "NEXT", "INPUT", "OUTPUT", "DIM", "READ", "WRITE", "OPEN", "CLOSE", nullptr, "TEXT", nullptr, "BYE", nullptr, nullptr,
    nullptr, nullptr, nullptr, "WINDOW", "INVOKE", "PERFORM", nullptr, nullptr, "FRE", "HPOS", "VPOS", "ERRLIN", "ERR", "KBD", "EOF", "TIME$",
    "DATE$", "PREFIX$", "EXFN.", "EXFN%.", "OUTREC", "INDENT", "PROGPREFIX$", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, "POP", "HOME", nullptr,
    "SUB$(", "OFF", "TRACE", "NOTRACE", "NORMAL", "INVERSE", "SCALE(", "RESUME", nullptr, "LET", "GOTO", "IF", "RESTORE", "SWAP", "GOSUB", "RETURN",
    "REM", "STOP", "ON", nullptr, "LOAD", "SAVE", "DELETE", "RUN", "RENAME", "LOCK", "UNLOCK", "CREATE", "EXEC", "CHAIN", nullptr, nullptr,
    nullptr, "CATALOG", nullptr, nullptr, "DATA", "IMAGE", "CAT", "DEF", nullptr, "PRINT", "DEL", "ELSE", "CONT", "LIST", "CLEAR", "GET",
    "NEW",
};

static constexpr const char * s_kEscapeWords[] =
{
    "TAB(", "TO", "SPC(", "USING", "THEN", nullptr, "MOD", "STEP", "AND", "OR", "EXTENSION", "DIV", nullptr, "FN", "NOT", nullptr,
    nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, "AS", "SGN(", "INT(", "ABS(",
    nullptr, "TYP(", "REC(", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, "PDL(", "BUTTON(", "SQR(",
    "RND(", "LOG(", "EXP(", "COS(", "SIN(", "TAN(", "ATN(", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
    nullptr, nullptr, nullptr, "STR$(", "HEX$(", "CHR$(", "LEN(", "VAL(", "ASC(", "TEN(", nullptr, nullptr, "CONV(", "CONV&(", "CONV$(", "CONV%(",
    "LEFT$(", "RIGHT$(", "MID$(", "INSTR(",
};

//  The words above that came after release 1.0: the token, whether it is a
//  word after $FF, and the first release with the word.
static constexpr std::tuple<Byte, bool, BusinessBasicRelease::Version>  s_kLaterWords[] =
{
    { 0xA4, false, BusinessBasicRelease::Version::Basic11 },     // OUTREC
    { 0xA5, false, BusinessBasicRelease::Version::Basic11 },     // INDENT
    { 0xAE, true,  BusinessBasicRelease::Version::Basic11 },     // BUTTON(
    { 0x8D, false, BusinessBasicRelease::Version::Basic12 },     // BYE
    { 0xA6, false, BusinessBasicRelease::Version::Basic13 },     // PROGPREFIX$
};

//  NEWSTT from its TSX, and ERROR from where it saves the code.
static constexpr Byte  s_kLoopBytes[]  = { 0xBA, 0x86, 0x97, 0xA5, 0x0F, 0x85, 0x0E, 0x20, 0xBB, 0x00, 0xD0 };
static constexpr Byte  s_kErrorBytes[] = { 0xA5, 0x0F, 0x85, 0x0E, 0x86, 0x95, 0xA5, 0x27, 0xA4, 0x28 };





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicRelease::GetAll
//
////////////////////////////////////////////////////////////////////////////////

std::span<const BusinessBasicRelease> BusinessBasicRelease::GetAll()
{
    return s_kReleases;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicRelease::Get
//
////////////////////////////////////////////////////////////////////////////////

const BusinessBasicRelease & BusinessBasicRelease::Get (Version version)
{
    return s_kReleases[(size_t) version];
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicRelease::GetLoopSignature
//
////////////////////////////////////////////////////////////////////////////////

std::span<const Byte> BusinessBasicRelease::GetLoopSignature()
{
    return s_kLoopBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicRelease::GetErrorSignature
//
////////////////////////////////////////////////////////////////////////////////

std::span<const Byte> BusinessBasicRelease::GetErrorSignature()
{
    return s_kErrorBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicRelease::Find
//
////////////////////////////////////////////////////////////////////////////////

const BusinessBasicRelease * BusinessBasicRelease::Find (const PeekView & view)
{
    auto  found = std::ranges::find_if (s_kReleases, [&view] (const BusinessBasicRelease & release)
    {
        return IsAt (view, release.m_loop, s_kLoopBytes) && IsAt (view, release.m_errorSave, s_kErrorBytes);
    });



    return (found != std::end (s_kReleases)) ? &*found : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicRelease::IsAt
//
////////////////////////////////////////////////////////////////////////////////

bool BusinessBasicRelease::IsAt (const PeekView & view, Word address, std::span<const Byte> bytes)
{
    bool  isSame = true;



    for (size_t i = 0; i < bytes.size() && isSame; i++)
    {
        isSame = view ((Word) (address + i)) == bytes[i];
    }

    return isSame;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicRelease::GetKeyword
//
////////////////////////////////////////////////////////////////////////////////

const char * BusinessBasicRelease::GetKeyword (Byte token, bool isEscape) const
{
    static constexpr Byte          kFirstToken = 0x80;
    std::span<const char * const>  words       = isEscape ? std::span<const char * const> (s_kEscapeWords) : std::span<const char * const> (s_kStatementWords);
    size_t                         index       = (size_t) token - kFirstToken;
    bool                           isLater     = false;



    if (token < kFirstToken || index >= words.size())
    {
        return nullptr;
    }

    isLater = std::ranges::any_of (s_kLaterWords, [this, token, isEscape] (const auto & word)
    {
        return std::get<0> (word) == token && std::get<1> (word) == isEscape && m_version < std::get<2> (word);
    });

    return isLater ? nullptr : words[index];
}
