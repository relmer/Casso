#include "Pch.h"

#include "Ca65Token.h"



static constexpr Ca65KeywordTable::Entry  s_kKeywords[] =
{
    { "ADDR",         Ca65TokenKind::Keyword,    Ca65Keyword::Addr },
    { "ALIGN",        Ca65TokenKind::Keyword,    Ca65Keyword::Align },
    { "ASCIIZ",       Ca65TokenKind::Keyword,    Ca65Keyword::Asciiz },
    { "ASSERT",       Ca65TokenKind::Keyword,    Ca65Keyword::Assert },
    { "AUTOIMPORT",   Ca65TokenKind::Keyword,    Ca65Keyword::AutoImport },
    { "BANKBYTES",    Ca65TokenKind::Keyword,    Ca65Keyword::BankBytes },
    { "BSS",          Ca65TokenKind::Keyword,    Ca65Keyword::Bss },
    { "BYT",          Ca65TokenKind::Keyword,    Ca65Keyword::Byte },
    { "BYTE",         Ca65TokenKind::Keyword,    Ca65Keyword::Byte },
    { "CASE",         Ca65TokenKind::Keyword,    Ca65Keyword::Case },
    { "CHARMAP",      Ca65TokenKind::Keyword,    Ca65Keyword::CharMap },
    { "CODE",         Ca65TokenKind::Keyword,    Ca65Keyword::Code },
    { "CONDES",       Ca65TokenKind::Keyword,    Ca65Keyword::Condes },
    { "CONSTRUCTOR",  Ca65TokenKind::Keyword,    Ca65Keyword::Constructor },
    { "DATA",         Ca65TokenKind::Keyword,    Ca65Keyword::Data },
    { "DBG",          Ca65TokenKind::Keyword,    Ca65Keyword::Dbg },
    { "DEBUGINFO",    Ca65TokenKind::Keyword,    Ca65Keyword::DebugInfo },
    { "DBYT",         Ca65TokenKind::Keyword,    Ca65Keyword::Dbyt },
    { "DEFINE",       Ca65TokenKind::Keyword,    Ca65Keyword::Define },
    { "DELMAC",       Ca65TokenKind::Keyword,    Ca65Keyword::DelMacro },
    { "DELMACRO",     Ca65TokenKind::Keyword,    Ca65Keyword::DelMacro },
    { "DESTRUCTOR",   Ca65TokenKind::Keyword,    Ca65Keyword::Destructor },
    { "DWORD",        Ca65TokenKind::Keyword,    Ca65Keyword::Dword },
    { "ELSE",         Ca65TokenKind::Keyword,    Ca65Keyword::Else },
    { "ELSEIF",       Ca65TokenKind::Keyword,    Ca65Keyword::ElseIf },
    { "END",          Ca65TokenKind::Keyword,    Ca65Keyword::End },
    { "ENDENUM",      Ca65TokenKind::Keyword,    Ca65Keyword::EndEnum },
    { "ENDIF",        Ca65TokenKind::Keyword,    Ca65Keyword::EndIf },
    { "ENDMAC",       Ca65TokenKind::Keyword,    Ca65Keyword::EndMacro },
    { "ENDMACRO",     Ca65TokenKind::Keyword,    Ca65Keyword::EndMacro },
    { "ENDPROC",      Ca65TokenKind::Keyword,    Ca65Keyword::EndProc },
    { "ENDREP",       Ca65TokenKind::Keyword,    Ca65Keyword::EndRepeat },
    { "ENDREPEAT",    Ca65TokenKind::Keyword,    Ca65Keyword::EndRepeat },
    { "ENDSCOPE",     Ca65TokenKind::Keyword,    Ca65Keyword::EndScope },
    { "ENDSTRUCT",    Ca65TokenKind::Keyword,    Ca65Keyword::EndStruct },
    { "ENDUNION",     Ca65TokenKind::Keyword,    Ca65Keyword::EndUnion },
    { "ENUM",         Ca65TokenKind::Keyword,    Ca65Keyword::Enum },
    { "ERROR",        Ca65TokenKind::Keyword,    Ca65Keyword::Error },
    { "EXITMAC",      Ca65TokenKind::Keyword,    Ca65Keyword::ExitMacro },
    { "EXITMACRO",    Ca65TokenKind::Keyword,    Ca65Keyword::ExitMacro },
    { "EXPORT",       Ca65TokenKind::Keyword,    Ca65Keyword::Export },
    { "EXPORTZP",     Ca65TokenKind::Keyword,    Ca65Keyword::ExportZp },
    { "FARADDR",      Ca65TokenKind::Keyword,    Ca65Keyword::FarAddr },
    { "FATAL",        Ca65TokenKind::Keyword,    Ca65Keyword::Fatal },
    { "FEATURE",      Ca65TokenKind::Keyword,    Ca65Keyword::Feature },
    { "FILEOPT",      Ca65TokenKind::Keyword,    Ca65Keyword::FileOpt },
    { "FOPT",         Ca65TokenKind::Keyword,    Ca65Keyword::FileOpt },
    { "FORCEIMPORT",  Ca65TokenKind::Keyword,    Ca65Keyword::ForceImport },
    { "GLOBAL",       Ca65TokenKind::Keyword,    Ca65Keyword::Global },
    { "GLOBALZP",     Ca65TokenKind::Keyword,    Ca65Keyword::GlobalZp },
    { "HIBYTES",      Ca65TokenKind::Keyword,    Ca65Keyword::HiBytes },
    { "IF",           Ca65TokenKind::Keyword,    Ca65Keyword::If },
    { "IFBLANK",      Ca65TokenKind::Keyword,    Ca65Keyword::IfBlank },
    { "IFCONST",      Ca65TokenKind::Keyword,    Ca65Keyword::IfConst },
    { "IFDEF",        Ca65TokenKind::Keyword,    Ca65Keyword::IfDef },
    { "IFNBLANK",     Ca65TokenKind::Keyword,    Ca65Keyword::IfNotBlank },
    { "IFNCONST",     Ca65TokenKind::Keyword,    Ca65Keyword::IfNotConst },
    { "IFNDEF",       Ca65TokenKind::Keyword,    Ca65Keyword::IfNotDef },
    { "IFNREF",       Ca65TokenKind::Keyword,    Ca65Keyword::IfNotRef },
    { "IFP02",        Ca65TokenKind::Keyword,    Ca65Keyword::IfP02 },
    { "IFP02X",       Ca65TokenKind::Keyword,    Ca65Keyword::IfOtherCpu },
    { "IFP4510",      Ca65TokenKind::Keyword,    Ca65Keyword::IfOtherCpu },
    { "IFP45GS02",    Ca65TokenKind::Keyword,    Ca65Keyword::IfOtherCpu },
    { "IFP6280",      Ca65TokenKind::Keyword,    Ca65Keyword::IfOtherCpu },
    { "IFP816",       Ca65TokenKind::Keyword,    Ca65Keyword::IfOtherCpu },
    { "IFPC02",       Ca65TokenKind::Keyword,    Ca65Keyword::IfPc02 },
    { "IFPCE02",      Ca65TokenKind::Keyword,    Ca65Keyword::IfOtherCpu },
    { "IFPDTV",       Ca65TokenKind::Keyword,    Ca65Keyword::IfOtherCpu },
    { "IFPM740",      Ca65TokenKind::Keyword,    Ca65Keyword::IfOtherCpu },
    { "IFPSC02",      Ca65TokenKind::Keyword,    Ca65Keyword::IfPsc02 },
    { "IFPSWEET16",   Ca65TokenKind::Keyword,    Ca65Keyword::IfOtherCpu },
    { "IFPWC02",      Ca65TokenKind::Keyword,    Ca65Keyword::IfOtherCpu },
    { "IFREF",        Ca65TokenKind::Keyword,    Ca65Keyword::IfRef },
    { "IMPORT",       Ca65TokenKind::Keyword,    Ca65Keyword::Import },
    { "IMPORTZP",     Ca65TokenKind::Keyword,    Ca65Keyword::ImportZp },
    { "INCBIN",       Ca65TokenKind::Keyword,    Ca65Keyword::IncBin },
    { "INCLUDE",      Ca65TokenKind::Keyword,    Ca65Keyword::Include },
    { "INTERRUPTOR",  Ca65TokenKind::Keyword,    Ca65Keyword::Interruptor },
    { "LINECONT",     Ca65TokenKind::Keyword,    Ca65Keyword::LineCont },
    { "LIST",         Ca65TokenKind::Keyword,    Ca65Keyword::List },
    { "LISTBYTES",    Ca65TokenKind::Keyword,    Ca65Keyword::ListBytes },
    { "LITERAL",      Ca65TokenKind::Keyword,    Ca65Keyword::Literal },
    { "LOBYTES",      Ca65TokenKind::Keyword,    Ca65Keyword::LoBytes },
    { "LOCAL",        Ca65TokenKind::Keyword,    Ca65Keyword::Local },
    { "LOCALCHAR",    Ca65TokenKind::Keyword,    Ca65Keyword::LocalChar },
    { "MAC",          Ca65TokenKind::Keyword,    Ca65Keyword::Macro },
    { "MACPACK",      Ca65TokenKind::Keyword,    Ca65Keyword::MacPack },
    { "MACRO",        Ca65TokenKind::Keyword,    Ca65Keyword::Macro },
    { "ORG",          Ca65TokenKind::Keyword,    Ca65Keyword::Org },
    { "OUT",          Ca65TokenKind::Keyword,    Ca65Keyword::Out },
    { "P02",          Ca65TokenKind::Keyword,    Ca65Keyword::P02 },
    { "P02X",         Ca65TokenKind::Keyword,    Ca65Keyword::OtherCpu },
    { "P4510",        Ca65TokenKind::Keyword,    Ca65Keyword::OtherCpu },
    { "P45GS02",      Ca65TokenKind::Keyword,    Ca65Keyword::OtherCpu },
    { "P6280",        Ca65TokenKind::Keyword,    Ca65Keyword::OtherCpu },
    { "P816",         Ca65TokenKind::Keyword,    Ca65Keyword::OtherCpu },
    { "PAGELEN",      Ca65TokenKind::Keyword,    Ca65Keyword::PageLength },
    { "PAGELENGTH",   Ca65TokenKind::Keyword,    Ca65Keyword::PageLength },
    { "PC02",         Ca65TokenKind::Keyword,    Ca65Keyword::Pc02 },
    { "PCE02",        Ca65TokenKind::Keyword,    Ca65Keyword::OtherCpu },
    { "PDTV",         Ca65TokenKind::Keyword,    Ca65Keyword::OtherCpu },
    { "PM740",        Ca65TokenKind::Keyword,    Ca65Keyword::OtherCpu },
    { "POPCHARMAP",   Ca65TokenKind::Keyword,    Ca65Keyword::PopCharMap },
    { "POPCPU",       Ca65TokenKind::Keyword,    Ca65Keyword::PopCpu },
    { "POPSEG",       Ca65TokenKind::Keyword,    Ca65Keyword::PopSeg },
    { "PROC",         Ca65TokenKind::Keyword,    Ca65Keyword::Proc },
    { "PSC02",        Ca65TokenKind::Keyword,    Ca65Keyword::Psc02 },
    { "PSWEET16",     Ca65TokenKind::Keyword,    Ca65Keyword::OtherCpu },
    { "PUSHCHARMAP",  Ca65TokenKind::Keyword,    Ca65Keyword::PushCharMap },
    { "PUSHCPU",      Ca65TokenKind::Keyword,    Ca65Keyword::PushCpu },
    { "PUSHSEG",      Ca65TokenKind::Keyword,    Ca65Keyword::PushSeg },
    { "PWC02",        Ca65TokenKind::Keyword,    Ca65Keyword::OtherCpu },
    { "REFERTO",      Ca65TokenKind::Keyword,    Ca65Keyword::ReferTo },
    { "REFTO",        Ca65TokenKind::Keyword,    Ca65Keyword::ReferTo },
    { "A16",          Ca65TokenKind::Keyword,    Ca65Keyword::RegisterWidth },
    { "A8",           Ca65TokenKind::Keyword,    Ca65Keyword::RegisterWidth },
    { "I16",          Ca65TokenKind::Keyword,    Ca65Keyword::RegisterWidth },
    { "I8",           Ca65TokenKind::Keyword,    Ca65Keyword::RegisterWidth },
    { "RELOC",        Ca65TokenKind::Keyword,    Ca65Keyword::Reloc },
    { "REPEAT",       Ca65TokenKind::Keyword,    Ca65Keyword::Repeat },
    { "RES",          Ca65TokenKind::Keyword,    Ca65Keyword::Res },
    { "RODATA",       Ca65TokenKind::Keyword,    Ca65Keyword::RoData },
    { "SCOPE",        Ca65TokenKind::Keyword,    Ca65Keyword::ScopeStart },
    { "SEGMENT",      Ca65TokenKind::Keyword,    Ca65Keyword::Segment },
    { "SET",          Ca65TokenKind::Keyword,    Ca65Keyword::Set },
    { "SETCPU",       Ca65TokenKind::Keyword,    Ca65Keyword::SetCpu },
    { "SMART",        Ca65TokenKind::Keyword,    Ca65Keyword::Smart },
    { "STRUCT",       Ca65TokenKind::Keyword,    Ca65Keyword::Struct },
    { "TAG",          Ca65TokenKind::Keyword,    Ca65Keyword::Tag },
    { "UNDEF",        Ca65TokenKind::Keyword,    Ca65Keyword::Undefine },
    { "UNDEFINE",     Ca65TokenKind::Keyword,    Ca65Keyword::Undefine },
    { "UNION",        Ca65TokenKind::Keyword,    Ca65Keyword::Union },
    { "WARNING",      Ca65TokenKind::Keyword,    Ca65Keyword::Warning },
    { "WORD",         Ca65TokenKind::Keyword,    Ca65Keyword::Word },
    { "ZEROPAGE",     Ca65TokenKind::Keyword,    Ca65Keyword::ZeroPage },
    { "ADDRSIZE",     Ca65TokenKind::Keyword,    Ca65Keyword::AddrSize },
    { "ASIZE",        Ca65TokenKind::Keyword,    Ca65Keyword::AccumulatorSize },
    { "BANK",         Ca65TokenKind::Keyword,    Ca65Keyword::Bank },
    { "BANKBYTE",     Ca65TokenKind::Keyword,    Ca65Keyword::BankByte },
    { "BLANK",        Ca65TokenKind::Keyword,    Ca65Keyword::Blank },
    { "CAP",          Ca65TokenKind::Keyword,    Ca65Keyword::Cap },
    { "CAPABILITY",   Ca65TokenKind::Keyword,    Ca65Keyword::Cap },
    { "CONCAT",       Ca65TokenKind::Keyword,    Ca65Keyword::Concat },
    { "CONST",        Ca65TokenKind::Keyword,    Ca65Keyword::Const },
    { "CPU",          Ca65TokenKind::Keyword,    Ca65Keyword::Cpu },
    { "DEF",          Ca65TokenKind::Keyword,    Ca65Keyword::Defined },
    { "DEFINED",      Ca65TokenKind::Keyword,    Ca65Keyword::Defined },
    { "DEFINEDMACRO", Ca65TokenKind::Keyword,    Ca65Keyword::DefinedMacro },
    { "HIBYTE",       Ca65TokenKind::Keyword,    Ca65Keyword::HiByte },
    { "HIWORD",       Ca65TokenKind::Keyword,    Ca65Keyword::HiWord },
    { "IDENT",        Ca65TokenKind::Keyword,    Ca65Keyword::Ident },
    { "ISIZE",        Ca65TokenKind::Keyword,    Ca65Keyword::IndexSize },
    { "ISMNEM",       Ca65TokenKind::Keyword,    Ca65Keyword::IsMnemonic },
    { "ISMNEMONIC",   Ca65TokenKind::Keyword,    Ca65Keyword::IsMnemonic },
    { "LEFT",         Ca65TokenKind::Keyword,    Ca65Keyword::Left },
    { "LOBYTE",       Ca65TokenKind::Keyword,    Ca65Keyword::LoByte },
    { "LOWORD",       Ca65TokenKind::Keyword,    Ca65Keyword::LoWord },
    { "MATCH",        Ca65TokenKind::Keyword,    Ca65Keyword::Match },
    { "MAX",          Ca65TokenKind::Keyword,    Ca65Keyword::Max },
    { "MID",          Ca65TokenKind::Keyword,    Ca65Keyword::Mid },
    { "MIN",          Ca65TokenKind::Keyword,    Ca65Keyword::Min },
    { "PARAMCOUNT",   Ca65TokenKind::Keyword,    Ca65Keyword::ParamCount },
    { "REF",          Ca65TokenKind::Keyword,    Ca65Keyword::Referenced },
    { "REFERENCED",   Ca65TokenKind::Keyword,    Ca65Keyword::Referenced },
    { "RIGHT",        Ca65TokenKind::Keyword,    Ca65Keyword::Right },
    { "SIZEOF",       Ca65TokenKind::Keyword,    Ca65Keyword::SizeOf },
    { "SPRINTF",      Ca65TokenKind::Keyword,    Ca65Keyword::Sprintf },
    { "STRAT",        Ca65TokenKind::Keyword,    Ca65Keyword::StrAt },
    { "STRING",       Ca65TokenKind::Keyword,    Ca65Keyword::StringOf },
    { "STRLEN",       Ca65TokenKind::Keyword,    Ca65Keyword::StrLen },
    { "TCOUNT",       Ca65TokenKind::Keyword,    Ca65Keyword::TokenCount },
    { "TIME",         Ca65TokenKind::Keyword,    Ca65Keyword::Time },
    { "VERSION",      Ca65TokenKind::Keyword,    Ca65Keyword::Version },
    { "XMATCH",       Ca65TokenKind::Keyword,    Ca65Keyword::ExactMatch },
    { "AND",          Ca65TokenKind::BoolAnd,    Ca65Keyword::None },
    { "BITAND",       Ca65TokenKind::And,        Ca65Keyword::None },
    { "BITNOT",       Ca65TokenKind::Not,        Ca65Keyword::None },
    { "BITOR",        Ca65TokenKind::Or,         Ca65Keyword::None },
    { "BITXOR",       Ca65TokenKind::Xor,        Ca65Keyword::None },
    { "MOD",          Ca65TokenKind::Modulo,     Ca65Keyword::None },
    { "NOT",          Ca65TokenKind::BoolNot,    Ca65Keyword::None },
    { "OR",           Ca65TokenKind::BoolOr,     Ca65Keyword::None },
    { "SHL",          Ca65TokenKind::ShiftLeft,  Ca65Keyword::None },
    { "SHR",          Ca65TokenKind::ShiftRight, Ca65Keyword::None },
    { "XOR",          Ca65TokenKind::BoolXor,    Ca65Keyword::None },
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65KeywordTable::Find
//
////////////////////////////////////////////////////////////////////////////////

const Ca65KeywordTable::Entry * Ca65KeywordTable::Find (const std::string & upperName)
{
    const Entry * found = nullptr;



    for (const Entry & entry : s_kKeywords)
    {
        if (upperName == entry.name)
        {
            found = &entry;
            break;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65KeywordTable::GetEntries
//
////////////////////////////////////////////////////////////////////////////////

std::span<const Ca65KeywordTable::Entry> Ca65KeywordTable::GetEntries()
{
    return s_kKeywords;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65KeywordTable::IsFunction
//
//  The enum lists the directives first, so one comparison separates the two.
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65KeywordTable::IsFunction (Ca65Keyword keyword)
{
    return keyword >= Ca65Keyword::AddrSize;
}
