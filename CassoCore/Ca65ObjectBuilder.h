#pragma once

#include "Ca65Checks.h"
#include "Ca65Segments.h"
#include "Ca65Listing.h"
#include "Cc65/Cc65Object.h"





struct AssemblyResult;
struct Ca65Context;
struct Ca65Scope;
struct Ca65Symbol;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder
//
//  Makes the object file of a finished assembly. A value that is constant is
//  checked and written as bytes. Any other value is written as an expression
//  for the linker.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65ObjectBuilder
{
public:
    explicit Ca65ObjectBuilder (Ca65Context & context);

    void  Build (AssemblyResult & result);

private:
    //  Fragments that follow each other in a segment and come from one source
    //  line.
    struct LineRun
    {
        static constexpr int  kNoLine = -2;

        int           line      = kNoLine;
        int           statement = kNoLine;      // the line of the statement the bytes are from
        uint32_t      offset    = 0;
        uint32_t      size      = 0;
        Ca65DataKind  kind      = Ca65DataKind::None;
    };

    //  The name of the segment that is in every object file and never has
    //  bytes. ca65 writes it after the five standard segments.
    static constexpr const char  * kNullSegment = "NULL";

    //  A macro package inside Casso is in the file table under the file name
    //  ca65 has for it.
    static constexpr std::string_view  kPackagePrefix    = ".macpack ";
    static constexpr const char      * kPackageExtension = ".mac";

    void      AddOptions     ();
    void      AddFiles       ();
    void      AddSections    (AssemblyResult & result);
    void      AddFragment    (Cc65Section & section, const Ca65Fragment & fragment);
    void      AddLiteral     (Cc65Section & section, std::span<const Byte> bytes, const std::vector<uint32_t> & lineInfos);
    void      AddImports     ();
    void      AddExports     ();
    void      AddAssertions  ();
    void      FillSymbol     (const Ca65Symbol & symbol, Cc65Symbol & added);

    //  The tables that -g adds.
    void      AddLineSpans      (int segment, bool isExpansion);
    void      AddLineSpan       (const LineRun & run, uint32_t lineType, uint32_t section);
    void      IndexDebugSymbols ();
    void      AddDebugSymbols   ();
    void      AddScopes         ();
    void      AddScopeSpans     (const Ca65Scope & scope, Cc65Scope & added);
    bool      IsDebugSymbol     (const Ca65Symbol & symbol) const;
    uint32_t  GetSpan           (uint32_t section, uint32_t offset, uint32_t size, uint32_t type);
    uint32_t  GetSpanType       (Ca65DataKind kind, uint32_t size);
    void      ReportFaults      (const Ca65Position & position, const Ca65ExprSummary & summary);

    int32_t   AddExpr        (const Ca65Expr & expr, int depth);
    int32_t   AddLinearExpr  (const Ca65ExprSummary & summary);
    int32_t   AddLiteralExpr (int32_t value);
    int32_t   AddNode        (Byte op, int32_t left, int32_t right);
    uint32_t  GetLineInfo    (const Ca65Position & position);
    uint32_t  GetLineInfo    (int line, uint32_t type);

    std::vector<uint32_t>  GetLines   (int line, int statement);
    void                   AddLines   (std::vector<uint32_t> & lines, const Ca65Position & position);
    uint32_t               GetFile    (const std::string & name);
    uint32_t               GetSection (int segment) const;

    static Byte  GetExprOp      (Ca65ExprOp op);
    static Byte  GetAddressSize (Ca65AddressSize size);

    Ca65Context                                       & m_context;
    Ca65Checks                                          m_checks;
    Ca65Listing                                         m_listing;
    Cc65Object                                          m_object;
    std::map<const Ca65Symbol *, uint32_t>              m_imports;       // the index of each import
    std::map<const Ca65Symbol *, uint32_t>              m_exports;
    std::map<const Ca65Symbol *, uint32_t>              m_debugSymbols;
    std::map<const Ca65Symbol *, const Ca65Symbol *>    m_cheapOwners;   // the symbol each cheap local follows
    std::map<const Ca65Scope *, uint32_t>               m_scopes;
    std::map<std::pair<int, uint32_t>, uint32_t>        m_lineInfos;     // by source line and type
    std::map<std::array<uint32_t, 3>, uint32_t>         m_spans;         // by section, offset and size
    std::map<std::string, uint32_t>                     m_files;
};
