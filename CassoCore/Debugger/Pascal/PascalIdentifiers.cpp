#include "Pch.h"

#include "Debugger/Pascal/PascalIdentifiers.h"

#include "Debugger/Pascal/PascalTokenizer.h"





static constexpr const char  * s_kpszWords[] =
{
    "AND",        "ARRAY",     "BEGIN",     "CASE",      "CONST",      "DIV",       "DO",         "DOWNTO",      "ELSE",       "END",
    "EXTERNAL",   "FILE",      "FOR",       "FORWARD",   "FUNCTION",   "GOTO",      "IF",         "IMPLEMENTATION", "IN",      "INTERFACE",
    "LABEL",      "MOD",       "NOT",       "OF",        "OR",         "OTHERWISE", "PACKED",     "PROCEDURE",   "PROGRAM",    "RECORD",
    "REPEAT",     "SEGMENT",   "SET",       "THEN",      "TO",         "TYPE",      "UNIT",       "UNTIL",       "USES",       "VAR",
    "WHILE",      "WITH",

    "BOOLEAN",    "CHAR",      "FALSE",     "INPUT",     "INTEGER",    "INTERACTIVE", "KEYBOARD", "MAXINT",      "NIL",        "OUTPUT",
    "REAL",       "STRING",    "TEXT",      "TRUE",

    "ABS",        "ATAN",      "BLOCKREAD", "BLOCKWRITE", "CHR",       "CLOSE",     "CONCAT",     "COPY",        "COS",        "DELETE",
    "EOF",        "EOLN",      "EXIT",      "EXP",       "FILLCHAR",   "GET",       "GOTOXY",     "HALT",        "IDSEARCH",   "INSERT",
    "IORESULT",   "LENGTH",    "LN",        "LOG",       "MARK",       "MEMAVAIL",  "MOVELEFT",   "MOVERIGHT",   "NEW",        "ODD",
    "ORD",        "PAGE",      "POS",       "PRED",      "PUT",        "PWROFTEN",  "READ",       "READLN",      "RELEASE",    "RESET",
    "REWRITE",    "ROUND",     "SCAN",      "SEEK",      "SIN",        "SIZEOF",    "SQR",        "SQRT",        "STR",        "SUCC",
    "TIME",       "TREESEARCH", "TRUNC",    "UNITBUSY",  "UNITCLEAR",  "UNITREAD",  "UNITSTATUS", "UNITWAIT",    "UNITWRITE",  "WRITE",
    "WRITELN",
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalIdentifiers::IsValid
//
////////////////////////////////////////////////////////////////////////////////

bool PascalIdentifiers::IsValid (std::string_view text)
{
    auto  isLetter = [] (char ch) { return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z'); };
    auto  isPart   = [&isLetter] (char ch) { return isLetter (ch) || (ch >= '0' && ch <= '9') || ch == '_'; };



    return !text.empty() && isLetter (text.front()) && std::ranges::all_of (text, isPart);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalIdentifiers::IsPredeclared
//
////////////////////////////////////////////////////////////////////////////////

bool PascalIdentifiers::IsPredeclared (std::string_view identifier)
{
    std::string  significant = PascalTokenizer::GetSignificant (identifier);



    return std::ranges::any_of (s_kpszWords, [&significant] (const char * word) { return PascalTokenizer::GetSignificant (word) == significant; });
}
