#pragma once

#include "Ca65Lexer.h"





class Ca65Diagnostics;





////////////////////////////////////////////////////////////////////////////////
//
//  ICa65TokenSource
//
//  A supply of tokens that is not a file: a macro expansion, a .repeat block,
//  or the result of a token function.
//
////////////////////////////////////////////////////////////////////////////////

class ICa65TokenSource
{
public:
    virtual ~ICa65TokenSource() = default;

    //  False when there are no more tokens.
    virtual bool  TryNext (Ca65Token & token) = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ICa65TokenHooks
//
//  The replacements the stream applies to a token before the parser reads it.
//
////////////////////////////////////////////////////////////////////////////////

class ICa65TokenHooks
{
public:
    virtual ~ICa65TokenHooks() = default;

    //  Starts the expansion when the current identifier is a .define macro.
    virtual bool  TryExpandDefine() = 0;

    //  Replaces the current token when it is a token function, such as .ident.
    virtual void  RunTokenFunction() = 0;

    //  Called at the end of each file. `depth` is 1 for the main source.
    virtual void  OnEndOfFile (size_t depth) = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenStream
//
//  One token at a time from the files being read and the expansions in
//  progress. Expansions come before files, so a file included by a macro is
//  read after the macro ends, as in ca65.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65TokenStream
{
public:
    explicit Ca65TokenStream (Ca65Diagnostics & diagnostics);

    void                 SetHooks       (ICa65TokenHooks * hooks) { m_hooks = hooks; }

    const Ca65Token  & Current                 () const { return m_current; }
    void               Replace                 (const Ca65Token & token) { m_current = token; }
    void               Advance                 ();
    void               AdvanceWithoutFunctions ();

    void         PushFile     (std::unique_ptr<Ca65Lexer> lexer);
    void         PushTokens   (std::unique_ptr<ICa65TokenSource> source);
    bool         IsExpanding  () const { return !m_expansions.empty(); }
    size_t       GetFileDepth () const { return m_files.size(); }
    std::string  GetDirectory () const;

    //  Stops at the end of the current line, whatever follows in the source.
    void                 EndSource() { m_isEnded = true; }

    //  While tokens are raw, token functions such as .ident stay as written.
    void  BeginRaw () { m_rawDepth++; }
    void  EndRaw   ()   { m_rawDepth--; }
    bool  IsRaw    () const { return m_rawDepth > 0; }

    void  SuspendDefines () { m_defineSuspensions++; }
    void  ResumeDefines  ()  { m_defineSuspensions--; }

    bool  IsEndOfLine () const;
    bool  Is          (Ca65TokenKind kind) const { return m_current.Is (kind); }
    bool  Is          (Ca65Keyword keyword) const { return m_current.Is (keyword); }

    //  Skips the token when it is of this kind.
    bool                 TryAccept      (Ca65TokenKind kind);

    //  Reports an error when the current token is of another kind.
    bool         TryExpect        (Ca65TokenKind kind, const char * description);
    bool         TryConsume       (Ca65TokenKind kind, const char * description);
    void         ConsumeEndOfLine ();
    void         SkipToEndOfLine  ();
    void         ReportHere       (const std::string & message);
    void         ReportExpected   (const char * description);
    std::string  DescribeCurrent  () const;

private:
    //  A limit on the tokens from all macros and .repeat blocks, so that one
    //  with no end is an error before the memory is full.
    static constexpr size_t  kMaxExpanded = 2'000'000;

    bool  TryNextExpanded ();
    void  AdvanceInFile   ();

    Ca65Diagnostics                                 & m_diagnostics;
    ICa65TokenHooks                                 * m_hooks             = nullptr;
    Ca65Token                                         m_current;
    std::vector<std::unique_ptr<Ca65Lexer>>           m_files;
    std::vector<std::unique_ptr<ICa65TokenSource>>    m_expansions;
    int                                               m_rawDepth          = 0;
    int                                               m_defineSuspensions = 0;
    bool                                              m_isEnded           = false;
    size_t                                            m_expandedCount     = 0;
};
