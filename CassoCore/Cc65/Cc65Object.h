#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65Format
//
//  Constants of cc65's object and library files.
//
////////////////////////////////////////////////////////////////////////////////

struct Cc65Format
{
    static constexpr uint32_t  kObjectMagic    = 0x616E7A55;
    static constexpr uint16_t  kObjectVersion  = 0x0011;
    static constexpr uint32_t  kObjectHeader   = 96;
    static constexpr uint16_t  kFlagDebugInfo  = 0x0001;

    static constexpr uint32_t  kLibraryMagic   = 0x7A55616E;
    static constexpr uint16_t  kLibraryVersion = 0x000D;
    static constexpr uint32_t  kLibraryHeader  = 12;

    //  Fragment type byte: a type and, for an expression, its byte count.
    static constexpr Byte  kFragmentTypeMask   = 0x38;
    static constexpr Byte  kFragmentSizeMask   = 0x07;
    static constexpr Byte  kFragmentLiteral    = 0x00;
    static constexpr Byte  kFragmentExpr       = 0x08;
    static constexpr Byte  kFragmentSignedExpr = 0x10;
    static constexpr Byte  kFragmentFill       = 0x20;

    //  Expression node tags.
    static constexpr Byte  kExprTypeMask = 0xC0;
    static constexpr Byte  kExprBinary   = 0x00;
    static constexpr Byte  kExprUnary    = 0x40;
    static constexpr Byte  kExprLeaf     = 0x80;
    static constexpr Byte  kExprNull     = 0x00;
    static constexpr Byte  kExprLiteral  = 0x81;
    static constexpr Byte  kExprSymbol   = 0x82;
    static constexpr Byte  kExprSection  = 0x83;
    static constexpr Byte  kExprSegment  = 0x84;
    static constexpr Byte  kExprMemArea  = 0x85;

    //  Symbol flags of an export or a debug symbol.
    static constexpr uint32_t  kSymbolCondesMask = 0x0007;
    static constexpr uint32_t  kSymbolHasSize    = 0x0008;
    static constexpr uint32_t  kSymbolIsExpr     = 0x0010;
    static constexpr uint32_t  kSymbolIsLabel    = 0x0020;
    static constexpr uint32_t  kSymbolCheapLocal = 0x0040;
    static constexpr uint32_t  kSymbolIsExport   = 0x0080;
    static constexpr uint32_t  kSymbolIsImport   = 0x0100;

    static constexpr uint32_t  kScopeHasSize  = 0x01;
    static constexpr uint32_t  kScopeHasLabel = 0x02;

    static constexpr uint32_t  kScopeGlobal = 0;
    static constexpr uint32_t  kScopeFile   = 1;
    static constexpr uint32_t  kScopeScope  = 2;    // .scope and .proc
    static constexpr uint32_t  kScopeStruct = 3;
    static constexpr uint32_t  kScopeEnum   = 4;

    //  A line info's type. The bits above the type are the depth of a macro
    //  expansion.
    static constexpr uint32_t  kLineAssembler     = 0;
    static constexpr uint32_t  kLineMacro         = 2;
    static constexpr uint32_t  kLineMacroArgument = 3;
    static constexpr uint32_t  kLineDepthShift    = 2;

    static constexpr uint32_t  kHllStorageMask = 0x0078;
    static constexpr uint32_t  kHllAuto        = 0x0000;
    static constexpr uint32_t  kHllRegister    = 0x0008;
    static constexpr uint32_t  kHllStatic      = 0x0010;
    static constexpr uint32_t  kHllHasSymbol   = 0x0080;

    static constexpr Byte  kOptionArgumentMask = 0xC0;
    static constexpr Byte  kOptionString       = 0x00;
    static constexpr Byte  kOptionNumber       = 0x40;
    static constexpr Byte  kOptionDateTime     = 0x40;    // the one number option

    static constexpr Byte  kAddressDefault  = 0x00;
    static constexpr Byte  kAddressZeroPage = 0x01;
    static constexpr Byte  kAddressAbsolute = 0x02;
    static constexpr Byte  kAddressFar      = 0x03;
    static constexpr Byte  kAddressLong     = 0x04;

    static constexpr size_t  kCondesTypes  = 7;
    static constexpr int     kMaxExprDepth = 200;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ExprNode
//
//  One node of an expression. The nodes of a module are in one list, and a
//  node refers to its operands by index. kNone is a null operand.
//
////////////////////////////////////////////////////////////////////////////////

struct Cc65ExprNode
{
    static constexpr int32_t  kNone = -1;

    Byte      op     = Cc65Format::kExprNull;
    int32_t   value  = 0;        // a literal
    uint32_t  number = 0;        // an import, section, segment or memory area
    int32_t   left   = kNone;
    int32_t   right  = kNone;
};





struct Cc65Fragment
{
    Byte                   type      = Cc65Format::kFragmentLiteral;
    Byte                   exprBytes = 0;                    // for an expression
    std::vector<Byte>      bytes;                            // for a literal
    uint32_t               fillCount = 0;                    // for a fill
    int32_t                expr      = Cc65ExprNode::kNone;
    std::vector<uint32_t>  lineInfos;
};





struct Cc65Section
{
    uint32_t                   name        = 0;      // string index
    uint32_t                   flags       = 0;
    uint32_t                   size        = 0;
    uint32_t                   alignment   = 1;
    Byte                       addressSize = Cc65Format::kAddressAbsolute;
    std::vector<Cc65Fragment>  fragments;
    std::optional<uint32_t>    originAddress;            // of the first byte under .org; not in an object file
};





struct Cc65Import
{
    Byte                   addressSize = Cc65Format::kAddressAbsolute;
    uint32_t               name        = 0;
    std::vector<uint32_t>  definitionLines;
    std::vector<uint32_t>  referenceLines;
};





//  An export, or a debug symbol, which has the same fields and a few more.
struct Cc65Symbol
{
    uint32_t               flags       = 0;
    Byte                   addressSize = Cc65Format::kAddressAbsolute;
    std::vector<Byte>      condes;                                // exports: one byte for each table
    uint32_t               owner       = 0;                       // debug symbols
    uint32_t               name        = 0;
    int32_t                expr        = Cc65ExprNode::kNone;     // when kSymbolIsExpr
    uint32_t               value       = 0;                       // otherwise
    uint32_t               size        = 0;                       // when kSymbolHasSize
    uint32_t               importId    = 0;                       // debug symbols, when kSymbolIsImport
    uint32_t               exportId    = 0;                       // debug symbols, when kSymbolIsExport
    std::vector<uint32_t>  definitionLines;
    std::vector<uint32_t>  referenceLines;
};





//  A C symbol's debug data. Casso reads these and writes them back.
struct Cc65HllSymbol
{
    uint32_t  flags  = 0;
    uint32_t  name   = 0;
    uint32_t  symbol = 0;     // when kHllHasSymbol
    uint32_t  offset = 0;     // for automatic and register storage
    uint32_t  type   = 0;     // string index
    uint32_t  scope  = 0;
};





struct Cc65LineInfo
{
    uint32_t               line   = 0;
    uint32_t               column = 0;
    uint32_t               file   = 0;
    uint32_t               type   = 0;
    std::vector<uint32_t>  spans;
};





struct Cc65Assertion
{
    int32_t                expr    = Cc65ExprNode::kNone;
    uint32_t               action  = 0;
    uint32_t               message = 0;
    std::vector<uint32_t>  lineInfos;
};





struct Cc65Scope
{
    uint32_t               parent       = 0;
    uint32_t               lexicalLevel = 0;
    uint32_t               flags        = 0;
    uint32_t               type         = 0;
    uint32_t               name         = 0;
    uint32_t               size         = 0;     // when kScopeHasSize
    uint32_t               label        = 0;     // when kScopeHasLabel
    std::vector<uint32_t>  spans;
};





struct Cc65Span
{
    uint32_t  section = 0;
    uint32_t  offset  = 0;
    uint32_t  size    = 0;
    uint32_t  type    = 0;     // string index, 0 for none
};





struct Cc65SourceFile
{
    uint32_t  name     = 0;
    uint32_t  modified = 0;
    uint32_t  size     = 0;
};





struct Cc65Option
{
    Byte      type  = 0;
    uint32_t  value = 0;     // a string index or a number, by the type
};





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65Object
//
//  One assembled module, as cc65's object file has it. Text is in `strings`, and
//  the other tables have indices into it.
//
////////////////////////////////////////////////////////////////////////////////

struct Cc65Object
{
    std::string                  title;
    uint16_t                     flags = 0;
    std::vector<Cc65Option>      options;
    std::vector<Cc65SourceFile>  files;
    std::vector<Cc65Section>     sections;
    std::vector<Cc65Import>      imports;
    std::vector<Cc65Symbol>      exports;
    std::vector<Cc65Symbol>      debugSymbols;
    std::vector<Cc65HllSymbol>   hllSymbols;
    std::vector<Cc65LineInfo>    lineInfos;
    std::vector<Cc65Assertion>   assertions;
    std::vector<Cc65Scope>       scopes;
    std::vector<Cc65Span>        spans;
    std::vector<std::string>     strings;
    std::vector<Cc65ExprNode>    exprs;

    bool                 HasDebugInfo () const { return (flags & Cc65Format::kFlagDebugInfo) != 0; }
    const std::string &  GetString    (uint32_t index) const;
    uint32_t             AddString    (const std::string & text);
    int32_t              AddExpr      (const Cc65ExprNode & node);
};
