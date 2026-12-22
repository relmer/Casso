#pragma once

#include "Ca65Expr.h"





struct Ca65Context;
struct Ca65Position;
struct Ca65Scope;
struct Ca65Token;
class  Ca65ExprParser;
class  Ca65Files;
class  Ca65Macros;
enum class Ca65Construct;
enum class Ca65Keyword;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives
//
//  The directives that emit nothing: scopes, segments, symbols, the processor,
//  features, and messages.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65Directives
{
public:
    Ca65Directives (Ca65Context & context, Ca65ExprParser & exprs, Ca65Macros & macros, Ca65Files & files);

    //  Starts at the directive.
    void  Run             (const Ca65Token & directive);

    //  Starts at the address.
    void  SetOrigin();

private:
    enum class Linkage
    {
        Export,
        Import,
        Global,
    };

    bool  TryRunMacro     (Ca65Keyword directive);
    bool  TryRunSegment   (Ca65Keyword directive);
    bool  TryRunSymbol    (Ca65Keyword directive);
    bool  TryRunProcessor (const Ca65Token & directive);
    bool  TryRunMessage   (Ca65Keyword directive);
    bool  TryRunFile      (Ca65Keyword directive);
    bool  TryRunOption    (Ca65Keyword directive);

    void  OpenProc          ();
    void  OpenScope         ();
    void  CloseScope        (bool isProc);
    void  AddScopeSpans     (Ca65Scope & scope);
    void  UseSegment        ();
    void  LinkSymbols       (Linkage linkage, bool isZeroPage);
    void  ExportSymbol      (Ca65Symbol & symbol, const Ca65Position & position);
    void  ForceImport       ();
    void  AddFileOption     ();
    void  AddCondes         (Ca65Keyword directive);
    bool  TryReadCondesType (int & type);
    void  Refuse            (Ca65Construct construct, const std::string & subject);
    void  SetProcessor      ();
    void  AddAssertion      ();
    void  AddMessage        (Ca65Keyword directive);
    void  SetFeatures       ();
    void  SetLocalPrefix    ();
    bool  ReadSwitch        ();

    Ca65Context     & m_context;
    Ca65ExprParser  & m_exprs;
    Ca65Macros      & m_macros;
    Ca65Files       & m_files;
    int               m_unnamedScopes = 0;
};
