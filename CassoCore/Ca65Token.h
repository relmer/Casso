#pragma once

#include "Ca65SourceLines.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenKind
//
////////////////////////////////////////////////////////////////////////////////

enum class Ca65TokenKind
{
    EndOfFile,
    EndOfLine,

    Identifier,
    CheapLocal,         // @name
    Integer,
    Character,          // 'x'
    String,
    UnnamedReference,   // :+ :- and @+ @-, with the signed count in the value
    RegisterA,
    RegisterX,
    RegisterY,

    OverrideZeroPage,   // z:
    OverrideAbsolute,   // a:
    OverrideFar,        // f:

    Assign,             // :=
    Scope,              // ::
    Colon,
    Comma,
    Hash,
    Dot,
    ProgramCounter,     // $, with the dollar_is_pc feature
    LeftParen,
    RightParen,
    LeftBracket,
    RightBracket,
    LeftBrace,
    RightBrace,

    Plus,
    Minus,
    Star,
    Slash,
    Modulo,
    Or,
    Xor,
    And,
    ShiftLeft,
    ShiftRight,
    Not,
    Equal,
    NotEqual,
    Less,
    Greater,
    LessEqual,
    GreaterEqual,
    BoolAnd,
    BoolOr,
    BoolXor,
    BoolNot,

    MacroParameter,     // in a macro body, with the parameter's index in the value
    Keyword,
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Keyword
//
//  The dot-keywords that are not operators: the directives, then the functions.
//
////////////////////////////////////////////////////////////////////////////////

enum class Ca65Keyword
{
    None,

    Addr,
    Align,
    Asciiz,
    Assert,
    AutoImport,
    BankBytes,
    Bss,
    Byte,
    Case,
    CharMap,
    Code,
    Condes,
    Constructor,
    Data,
    Dbg,
    DebugInfo,
    Dbyt,
    Define,
    DelMacro,
    Destructor,
    Dword,
    Else,
    ElseIf,
    End,
    EndEnum,
    EndIf,
    EndMacro,
    EndProc,
    EndRepeat,
    EndScope,
    EndStruct,
    EndUnion,
    Enum,
    Error,
    ExitMacro,
    Export,
    ExportZp,
    FarAddr,
    Fatal,
    Feature,
    FileOpt,
    ForceImport,
    Global,
    GlobalZp,
    HiBytes,
    If,
    IfBlank,
    IfConst,
    IfDef,
    IfNotBlank,
    IfNotConst,
    IfNotDef,
    IfNotRef,
    IfOtherCpu,
    IfP02,
    IfP02X,
    IfPc02,
    IfPsc02,
    IfRef,
    Import,
    ImportZp,
    IncBin,
    Include,
    Interruptor,
    LineCont,
    List,
    ListBytes,
    Literal,
    LoBytes,
    Local,
    LocalChar,
    MacPack,
    Macro,
    Org,
    OtherCpu,
    Out,
    P02,
    P02X,
    PageLength,
    Pc02,
    PopCharMap,
    PopCpu,
    PopSeg,
    Proc,
    Psc02,
    PushCharMap,
    PushCpu,
    PushSeg,
    ReferTo,
    RegisterWidth,
    Reloc,
    Repeat,
    Res,
    RoData,
    ScopeStart,
    Segment,
    Set,
    SetCpu,
    Smart,
    Struct,
    Tag,
    Undefine,
    Union,
    Warning,
    Word,
    ZeroPage,

    AddrSize,
    AccumulatorSize,
    Bank,
    BankByte,
    Blank,
    Cap,
    Concat,
    Const,
    Cpu,
    Defined,
    DefinedMacro,
    HiByte,
    HiWord,
    Ident,
    IndexSize,
    IsMnemonic,
    Left,
    LoByte,
    LoWord,
    Match,
    Max,
    Mid,
    Min,
    ParamCount,
    Referenced,
    Right,
    SizeOf,
    Sprintf,
    StrAt,
    StringOf,
    StrLen,
    TokenCount,
    Time,
    Version,
    ExactMatch,
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Token
//
////////////////////////////////////////////////////////////////////////////////

struct Ca65Token
{
    Ca65TokenKind  kind           = Ca65TokenKind::EndOfLine;
    Ca65Keyword    keyword        = Ca65Keyword::None;
    int32_t        value          = 0;
    std::string    text;                      // as written, without quotes
    Ca65Position   position;
    bool           hasSpaceBefore = false;

    bool  Is (Ca65TokenKind wanted) const { return kind == wanted; }
    bool  Is (Ca65Keyword wanted)   const { return kind == Ca65TokenKind::Keyword && keyword == wanted; }
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65KeywordTable
//
//  Every dot-keyword, including the ones that are another way to write an
//  operator, such as .and.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65KeywordTable
{
public:
    struct Entry
    {
        const char     * name;
        Ca65TokenKind    kind;
        Ca65Keyword      keyword;
    };

    static const Entry             * Find       (const std::string & upperName);
    static std::span<const Entry>    GetEntries ();
    static bool                      IsFunction (Ca65Keyword keyword);
};
