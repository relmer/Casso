#include "Pch.h"

#include "Parser.h"
#include "Directive.h"
#include "OpcodeTable.h"
#include "DialectProfile.h"
#include "DialectRegistry.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SplitLines
//
//  Source text into lines, then continuations joined -- two passes, because
//  finding a trailing backslash requires the lines to exist first.
//
//  All three line endings are accepted: LF, CRLF, and bare CR. The last
//  matters more than it looks -- period Apple II sources really are CR-only,
//  so treating CR as mere whitespace would read a whole file as one line.
//
//  A trailing backslash continues onto the next line, EXCEPT when itself
//  escaped: `\\` at end of line is a literal backslash, not a continuation.
//  Without that test a string ending in a path separator would silently
//  swallow the line after it.
//
//  A final line with no terminator is still pushed, so a file not ending in a
//  newline does not lose its last instruction.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> Parser::SplitLines (const std::string & source)
{
    std::vector<std::string> lines;
    std::string              line;
    std::vector<std::string> joined;
    std::string              current;



    for (size_t i = 0; i < source.size(); i++)
    {
        char c = source[i];

        if (c == '\n')
        {
            // LF or the LF of a CRLF — end of line
            lines.push_back (line);
            line.clear();
        }
        else if (c == '\r')
        {
            // CR — end of line (peek ahead for CRLF)
            lines.push_back (line);
            line.clear();

            if (i + 1 < source.size() && source[i + 1] == '\n')
            {
                i++;  // consume the LF of CRLF
            }
        }
        else
        {
            line += c;
        }
    }

    // Push remaining content (last line without trailing newline)
    lines.push_back (line);

    if (lines.empty())
    {
        lines.push_back ("");
    }

    // Join continuation lines (trailing backslash before EOL)

    for (const auto & raw : lines)
    {
        size_t last = raw.find_last_not_of (" \t\r");

        if (last != std::string::npos && raw[last] == '\\')
        {
            // Check for escaped backslash (\\) — not a continuation
            if (last > 0 && raw[last - 1] == '\\')
            {
                current += raw;
                joined.push_back (current);
                current.clear();
            }
            else
            {
                current += raw.substr (0, last);
            }
        }
        else
        {
            current += raw;
            joined.push_back (current);
            current.clear();
        }
    }

    if (!current.empty())
    {
        joined.push_back (current);
    }

    return joined;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StripComments
//
//  A ';' inside a quoted string or a character literal is data, so the
//  comment starts at the first one outside them.
//
////////////////////////////////////////////////////////////////////////////////

std::string Parser::StripComments (const std::string & line)
{
    size_t  pos = FindUnquoted (line, ';');



    return (pos == std::string::npos) ? line : line.substr (0, pos);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindUnquoted
//
//  The first `target` outside a double-quoted string or a 'c' character
//  literal, or npos. A backslash inside a string escapes the next character,
//  so `\"` does not end the string.
//
////////////////////////////////////////////////////////////////////////////////

size_t Parser::FindUnquoted (const std::string & text, char target)
{
    size_t  found    = std::string::npos;
    size_t  i        = 0;
    bool    inString = false;



    for (i = 0; i < text.size() && found == std::string::npos; i++)
    {
        char  c = text[i];

        if (inString && c == '\\')
        {
            i++;
        }
        else if (c == '"')
        {
            inString = !inString;
        }
        else if (inString)
        {
            continue;
        }
        else if (c == '\'' && i + 2 < text.size() && text[i + 2] == '\'')
        {
            i += 2;
        }
        else if (c == target)
        {
            found = i;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindClosingQuote
//
//  The position of the quote that closes the string opened at `openPos`, or
//  npos when nothing closes it. The opening character is the quote to match.
//  A backslash inside a double-quoted string escapes the next character, as
//  in FindUnquoted.
//
////////////////////////////////////////////////////////////////////////////////

size_t Parser::FindClosingQuote (const std::string & text, size_t openPos)
{
    char    quote   = text[openPos];
    size_t  closing = std::string::npos;
    size_t  i       = 0;



    for (i = openPos + 1; i < text.size() && closing == std::string::npos; i++)
    {
        if (quote == '"' && text[i] == '\\')
        {
            i++;
        }
        else if (text[i] == quote)
        {
            closing = i;
        }
    }

    return closing;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Trim
//
////////////////////////////////////////////////////////////////////////////////

std::string Parser::Trim (const std::string & s)
{
    std::string  out;
    size_t       end   = 0;
    size_t       start = s.find_first_not_of (" \t");



    // All-whitespace (or empty) leaves `out` empty.
    if (start != std::string::npos)
    {
        end = s.find_last_not_of (" \t");
        out = s.substr (start, end - start + 1);
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToUpper
//
////////////////////////////////////////////////////////////////////////////////

std::string Parser::ToUpper (const std::string & s)
{
    std::string result = s;



    for (char & c : result)
    {
        c = (char) toupper ((unsigned char) c);
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParseLine
//
//  One source line into its parts, using the active dialect's grammar.
//
//  The grammar itself lives in the profile, because the shape of a line is the
//  one thing the dialects genuinely disagree about. Everything downstream
//  consumes the ParsedLine this returns without knowing which profile made it,
//  which is what lets the two-pass engine, the expression evaluator, and the
//  opcode tables stay shared.
//
//  Instruction aliases are applied HERE, once, on the way out. A dialect that
//  spells an existing instruction its own way -- Merlin's BLT and BGE for BCC
//  and BCS -- supplies a table, and the mnemonic is rewritten before anything
//  looks it up. Doing it any later means the opcode lookup, the size estimate,
//  the branch-range check and the encoder each need to know about the second
//  name, and a per-dialect special case lands in four places in the shared
//  engine to serve two spellings.
//
//  A directive line is left alone. Its mnemonic field carries the directive's
//  own spelling, and an alias table has nothing to say about that.
//
////////////////////////////////////////////////////////////////////////////////

ParsedLine Parser::ParseLine (const std::string & line, int lineNumber, const DialectProfile & dialect)
{
    ParsedLine   result = dialect.ParseLine (line, lineNumber);
    std::string  spelled;



    if (result.isDirective || result.mnemonic.empty())
    {
        return result;
    }

    spelled = ToUpper (result.mnemonic);

    for (const MnemonicAlias & alias : dialect.GetMnemonicAliases())
    {
        if (spelled == alias.spelling)
        {
            result.mnemonic = alias.instruction;
            break;
        }
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParseLine
//
//  AS65 overload. Kept so every caller that predates dialect selection reads
//  and behaves exactly as it did -- the dialect is a new axis, not a new
//  obligation on existing code.
//
////////////////////////////////////////////////////////////////////////////////

ParsedLine Parser::ParseLine (const std::string & line, int lineNumber)
{
    return ParseLine (line, lineNumber, DialectRegistry::Get (DialectId::As65));
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrimOperand
//
//  Was a byte-for-byte copy of Trim. Kept as a name because the operand
//  parsing below reads better saying what it is trimming, but there is one
//  implementation now.
//
////////////////////////////////////////////////////////////////////////////////

static std::string TrimOperand (const std::string & s)
{
    return Parser::Trim (s);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToUpperStr
//
////////////////////////////////////////////////////////////////////////////////

static std::string ToUpperStr (const std::string & s)
{
    std::string result = s;



    for (char & c : result)
    {
        c = (char) toupper ((unsigned char) c);
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindMatchingClose — find matching ')' or ']' respecting nesting
//
//  Depth-counted, so `((a+b)*c)` finds the OUTER close rather than the first
//  one. That is what lets an indirect operand hold a parenthesized expression:
//  `LDA ((base+2),X)` cannot be read by scanning for the next ')'.
//
//  A character literal is skipped whole, because `')'` contains a close
//  paren that is data. The `i + 2 < size` test is what identifies one: a
//  quote, any character, then a matching quote.
//
////////////////////////////////////////////////////////////////////////////////

static size_t FindMatchingClose (const std::string & s, size_t openPos)
{
    char    openChar  = s[openPos];
    char    closeChar = (openChar == '(') ? ')' : ']';
    int     depth     = 1;
    size_t  i         = 0;
    size_t  found     = std::string::npos;



    for (i = openPos + 1; i < s.size() && found == std::string::npos; i++)
    {
        char c = s[i];

        if (c == '\'' && i + 2 < s.size() && s[i + 2] == '\'')
        {
            i += 2;  // skip char literal
        }
        else if (c == openChar)
        {
            depth++;
        }
        else if (c == closeChar)
        {
            depth--;

            if (depth == 0)
            {
                found = i;
            }
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindTopLevelComma — find ',' not inside() [] or quotes
//
//  The comma that separates operands, as opposed to one inside a bracketed
//  subexpression, a character literal or a quoted string, so `db "A,B",0` has
//  two operands, as in as65. `LDA (addr,X)` has no top-level comma
//  at all, while `BBS0 $12,target` has one -- and the addressing mode turns on
//  telling those apart.
//
//  Brackets and parens share one depth counter rather than being tracked
//  separately, which means `([)]` would be accepted. Assembly syntax never
//  interleaves them, and one counter cannot misread a correctly-formed
//  operand.
//
////////////////////////////////////////////////////////////////////////////////

static size_t FindTopLevelComma (const std::string & s, size_t start = 0)
{
    int     depth   = 0;
    size_t  i       = 0;
    size_t  found   = std::string::npos;
    size_t  closing = std::string::npos;



    for (i = start; i < s.size() && found == std::string::npos; i++)
    {
        char c = s[i];

        if (c == '\'' && i + 2 < s.size() && s[i + 2] == '\'')
        {
            i += 2;  // skip char literal
        }
        else if (c == '"')
        {
            // A quoted string is one argument, commas and all. A quote with
            // no partner is an ordinary character, as in Merlin's `CMP #",`.
            closing = Parser::FindClosingQuote (s, i);

            if (closing != std::string::npos)
            {
                i = closing;
            }
        }
        else if (c == '(' || c == '[')
        {
            depth++;
        }
        else if (c == ')' || c == ']')
        {
            depth--;
        }
        else if (c == ',' && depth == 0)
        {
            found = i;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClassifyOperand — syntax detection only, no value parsing
//
//  Reads an operand's SHAPE and nothing else: `#expr` is Immediate, `(e,X)` is
//  IndirectX, `(e),Y` is IndirectY. The expression inside is handed back
//  untouched for the evaluator.
//
//  Shape alone cannot finish the job -- `LDA $12` and `LDA $1234` are the same
//  shape and different modes -- so the VALUE decides zero-page against
//  absolute, later, once symbols exist. Splitting it here is what lets a
//  forward reference be classified before its value is known.
//
//  The `(e,X)` / `(e),Y` distinction is entirely about which side of the close
//  paren the comma falls on, which is why the inner text and the text after
//  are examined separately.
//
//  An unmatched paren degrades to a bare expression rather than erroring: it
//  may be a parenthesized arithmetic expression the evaluator will handle, and
//  if it really is malformed the evaluator produces the better message.
//
////////////////////////////////////////////////////////////////////////////////

ClassifiedOperand Parser::ClassifyOperand (const std::string & operand)
{
    ClassifiedOperand  result   = {};
    std::string        op       = TrimOperand (operand);
    std::string        inner;
    std::string        after;
    std::string        exprPart;
    std::string        reg;
    size_t             closePos = std::string::npos;
    size_t             commaPos = std::string::npos;



    // An empty operand keeps this.
    result.syntax = OperandSyntax::None;

    if (op.empty())
    {
        // Nothing to classify.
    }

    // Immediate: #expr
    else if (op[0] == '#')
    {
        result.syntax     = OperandSyntax::Immediate;
        result.expression = TrimOperand (op.substr (1));
    }

    // Accumulator: "A" (exact match, case-insensitive)
    else if (ToUpperStr (op) == "A")
    {
        result.syntax = OperandSyntax::Accumulator;
    }

    // Indirect modes: starts with '('
    else if (op[0] == '(')
    {
        closePos = FindMatchingClose (op, 0);

        if (closePos == std::string::npos)
        {
            // Unmatched paren — treat as bare expression
            result.syntax     = OperandSyntax::Bare;
            result.expression = op;
        }
        else
        {
            inner    = TrimOperand (op.substr (1, closePos - 1));
            after    = TrimOperand (op.substr (closePos + 1));
            commaPos = FindTopLevelComma (inner);
            reg      = (commaPos != std::string::npos)
                           ? ToUpperStr (TrimOperand (inner.substr (commaPos + 1)))
                           : std::string();

            // (expr,X) — IndirectX
            if (reg == "X")
            {
                result.syntax     = OperandSyntax::IndirectX;
                result.expression = TrimOperand (inner.substr (0, commaPos));
            }

            // (expr),Y — IndirectY
            else if (!after.empty() && after[0] == ',' &&
                     ToUpperStr (TrimOperand (after.substr (1))) == "Y")
            {
                result.syntax     = OperandSyntax::IndirectY;
                result.expression = inner;
            }

            // Plain (expr) — Indirect (for JMP)
            else
            {
                result.syntax     = OperandSyntax::Indirect;
                result.expression = inner;
            }
        }
    }
    else
    {
        // Top-level ,X or ,Y suffix, else a bare expression.
        commaPos = FindTopLevelComma (op);

        if (commaPos == std::string::npos)
        {
            result.syntax     = OperandSyntax::Bare;
            result.expression = op;
        }
        else
        {
            exprPart = TrimOperand (op.substr (0, commaPos));
            reg      = ToUpperStr (TrimOperand (op.substr (commaPos + 1)));

            if (reg == "X")
            {
                result.syntax     = OperandSyntax::IndexedX;
                result.expression = exprPart;
            }
            else if (reg == "Y")
            {
                result.syntax     = OperandSyntax::IndexedY;
                result.expression = exprPart;
            }
            else
            {
                // Comma but neither ,X nor ,Y — the two-operand zero-page,relative
                // form used by the 65C02 BBRn/BBSn bit-branch instructions
                // (zp,target). Not a valid 6502 form; ResolveAddressingMode maps it
                // to ZeroPageRelative and a mnemonic without that mode (i.e. any
                // 6502 mnemonic) fails the lookup.
                result.syntax           = OperandSyntax::ZeroPageRelative;
                result.expression       = exprPart;
                result.secondExpression = TrimOperand (op.substr (commaPos + 1));
            }
        }
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParseValue
//
//  A numeric literal in any of the assembler's three radices. Deliberately
//  strict: strtol must consume the WHOLE string, so `$FFg` is rejected rather
//  than quietly read as $FF -- a typo in a table of constants should fail
//  loudly, not assemble to the wrong byte.
//
//  This handles literals only, not expressions. Anything with an operator in
//  it belongs to ExpressionEvaluator; this is the fast path for the common
//  case and the one place a bare number is interpreted.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Parser::ParseValue (const std::string & text, int & value)
{
    // The three radices differ only in their prefix character and base:
    // '$' hex, '%' binary, and bare decimal with nothing to strip. All three
    // then require strtol to consume the whole string, so "$FFg" is rejected
    // rather than silently read as $FF.
    HRESULT       hr        = S_OK;
    std::string   digits;
    char        * endPtr    = nullptr;
    long          parsed    = 0;
    int           base      = 10;
    bool          hasText   = false;
    bool          hasDigits = false;
    bool          consumed  = false;



    hasText = !text.empty();
    CBREx (hasText, E_INVALIDARG);

    if      (text[0] == '$') { base = 16; digits = text.substr (1); }
    else if (text[0] == '%') { base =  2; digits = text.substr (1); }
    else                     { base = 10; digits = text;            }

    hasDigits = !digits.empty();
    CBREx (hasDigits, E_INVALIDARG);

    parsed   = strtol (digits.c_str(), &endPtr, base);
    consumed = (*endPtr == '\0');
    CBREx (consumed, E_INVALIDARG);

    value = (int) parsed;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToUpperValidate
//
////////////////////////////////////////////////////////////////////////////////

static std::string ToUpperValidate (const std::string & s)
{
    std::string result = s;



    for (char & c : result)
    {
        c = (char) toupper ((unsigned char) c);
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ValidateLabel
//
//  Whether a name may be used as a label -- S_OK when it may, E_INVALIDARG
//  plus the reason in errorMessage when it may not.
//
//  All five conditions are evaluated before any is reported, so the message
//  names the FIRST rule broken rather than whichever test happened to run --
//  a label that is both malformed and a mnemonic reports the malformation,
//  which is what the author most likely meant to fix.
//
//  Mnemonic rejection is EXACT-CASE: `LDA` is refused outright while `lda` is
//  allowed and merely warned about at the definition site. That split is
//  deliberate -- a lowercase label matching a mnemonic is legal in period
//  sources and occasionally intentional, so it must not be a hard error here.
//
//  errorMessage is left untouched on success, so a caller may reuse one string
//  across many labels without clearing it.
//
//  `extraCharacters` widens the legal character set by exactly what the active
//  dialect names and nothing else -- Merlin allows `?`, and `CMD?` is a label in
//  the vendor sources. It is a parameter rather than a relaxation of the rule
//  because admitting one dialect's spellings into another is precisely what the
//  strictness requirement forbids: as65 must go on rejecting `CMD?`.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Parser::ValidateLabel (const std::string & label, const OpcodeTable & opcodeTable, std::string & errorMessage,
                               const char * extraCharacters)
{
    HRESULT      hr         = S_OK;
    std::string  extra      = (extraCharacters != nullptr) ? extraCharacters : "";
    std::string  upper;
    char         first      = label.empty() ? '\0' : label[0];
    bool         isEmpty    = label.empty();
    bool         badFirst   = false;
    bool         badChar    = false;
    bool         isRegister = false;
    bool         isMnemonic = false;
    bool         valid      = false;



    if (!isEmpty)
    {
        // Must start with letter or underscore. A dialect's extra characters do
        // NOT widen this: they are legal inside a name, not at the front of one,
        // or a label could open with punctuation another field model has already
        // claimed.
        badFirst = !isalpha ((unsigned char) first) && first != '_';

        // Must contain only alphanumeric + underscore, plus whatever the
        // dialect adds.
        for (char c : label)
        {
            badChar = badChar || (!isalnum ((unsigned char) c) && c != '_' &&
                                  extra.find (c) == std::string::npos);
        }

        // Must not be a register name (case-insensitive), nor an exact
        // mnemonic ("LDA" is rejected; "lda" is only a warning elsewhere).
        upper      = ToUpperValidate (label);
        isRegister = upper == "A" || upper == "X" || upper == "Y" || upper == "S";
        isMnemonic = opcodeTable.IsMnemonic (label);
    }

    // Reported in the same precedence order the guard chain used, so a label
    // failing several rules still names the first one. `errorMessage` is left
    // untouched when the label is good.
    if      (isEmpty)    { errorMessage = "Empty label name"; }
    else if (badFirst)   { errorMessage = "Label must start with a letter or underscore: " + label; }
    else if (badChar)    { errorMessage = "Label contains invalid character: " + label; }
    else if (isRegister) { errorMessage = "Label name conflicts with register name: " + label; }
    else if (isMnemonic) { errorMessage = "Label name conflicts with mnemonic: " + label; }
    else                 { valid = true; }

    hr = valid ? S_OK : E_INVALIDARG;

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SplitArgList — split comma-separated list respecting() [] '' nesting
//
//  Splits on TOP-LEVEL commas only, so a bracketed subexpression or a
//  character literal containing a comma stays one argument -- `.byte (1,2)`
//  and `.byte ','` are each a single item.
//
//  Empty items are dropped rather than preserved, so `1,,2` yields two
//  arguments and a trailing comma is harmless. Every caller counts items to
//  size or emit data, and none has a use for a positional blank.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> Parser::SplitArgList (const std::string & text)
{
    std::vector<std::string> args;
    size_t                   start = 0;



    while (start <= text.size())
    {
        size_t       commaPos = FindTopLevelComma (text, start);
        std::string  arg;

        if (commaPos == std::string::npos)
        {
            std::string arg = TrimOperand (text.substr (start));

            if (!arg.empty())
            {
                args.push_back (arg);
            }

            break;
        }

        arg = TrimOperand (text.substr (start, commaPos - start));

        if (!arg.empty())
        {
            args.push_back (arg);
        }

        start = commaPos + 1;
    }

    return args;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Parser::SplitOnSeparator
//
//  An argument list split on a separator the caller names, for macro calls,
//  where the separator belongs to the dialect rather than to the assembler.
//  Merlin's is a semicolon -- `ADD SUMSTR;DEFLEN;PL` passes three arguments --
//  and the character is data precisely so no dialect branch is needed here.
//
//  Parenthesis depth and character literals are respected exactly as the comma
//  splitter does. The bracket depth is CLAMPED at zero, which the comma splitter
//  does not do, because Merlin spells a variable symbol with a leading `]`: an
//  unmatched one would otherwise drive the depth negative and hide every
//  separator after it, collapsing an argument list to its first item.
//
//  That is a guard rather than a fix for an observed failure, and the difference
//  is worth recording. Variable references are rewritten while the line is
//  parsed, so by the time an argument list reaches here the sigil is gone and no
//  test can tell the clamp from its absence. It costs one comparison and it is
//  what keeps a later change to that ordering from silently truncating argument
//  lists.
//
//  Empty items are dropped, matching SplitArgList: every caller counts items,
//  and none has a use for a positional blank.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> Parser::SplitOnSeparator (const std::string & text, char separator)
{
    std::vector<std::string>  args;
    size_t                    start = 0;
    size_t                    i     = 0;
    int                       depth = 0;



    for (i = 0; i < text.size(); i++)
    {
        char  c = text[i];

        if (c == '\'' && i + 2 < text.size() && text[i + 2] == '\'')
        {
            i += 2;
            continue;
        }

        if (c == '(' || c == '[')
        {
            depth++;
            continue;
        }

        if (c == ')' || c == ']')
        {
            depth = (depth > 0) ? (depth - 1) : 0;
            continue;
        }

        if (c == separator && depth == 0)
        {
            std::string  arg = Trim (text.substr (start, i - start));

            if (!arg.empty())
            {
                args.push_back (arg);
            }

            start = i + 1;
        }
    }

    {
        std::string  last = Trim (text.substr (start));

        if (!last.empty())
        {
            args.push_back (last);
        }
    }

    return args;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParseQuotedString
//
////////////////////////////////////////////////////////////////////////////////

std::string Parser::ParseQuotedString (const std::string & text)
{
    std::string  trimmed = TrimOperand (text);
    std::string  inner;
    bool         isQuoted = trimmed.size() >= 2 &&
                            trimmed.front() == '"' && trimmed.back() == '"';



    // Anything not wrapped in a matched pair of double quotes yields empty.
    if (isQuoted)
    {
        inner = trimmed.substr (1, trimmed.size() - 2);
    }

    return inner;
}
