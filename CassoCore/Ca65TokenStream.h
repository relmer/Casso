#pragma once

#include "Ca65Lexer.h"





class Ca65Diagnostics;
class Ca65LineInfos;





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

    //  True when the token that TryNext returned is the last one and the source
    //  has ended.
    virtual bool  IsDone  () const { return false; }

    //  The bytes of memory for the tokens that are only in this source. The
    //  body of a macro is shared, so it does not count.
    virtual size_t  GetSize () const = 0;

    static size_t  GetSize (const std::vector<Ca65Token> & tokens);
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
//  progress. A file that a macro includes is read before the rest of the macro.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65TokenStream
{
public:
    Ca65TokenStream (Ca65Diagnostics & diagnostics, Ca65LineInfos & lineInfos, size_t maxExpandedTokens, size_t maxExpansionSize);

    void                 SetHooks       (ICa65TokenHooks * hooks) { m_hooks = hooks; }

    const Ca65Token  & Current                 () const { return m_current; }
    void               Replace                 (const Ca65Token & token) { m_current = token; }
    void               Advance                 ();
    void               AdvanceWithoutFunctions ();

    void         PushFile          (std::unique_ptr<Ca65Lexer> lexer);
    void         PushTokens        (std::unique_ptr<ICa65TokenSource> source);
    size_t       GetFileDepth      () const { return m_files.size(); }

    //  The folders of the files being read. The current file's is first.
    std::vector<std::string>  GetDirectories () const;

    //  True when the next token is from an expansion that the current file
    //  started.
    bool         IsExpanding       () const { return !m_expansions.empty(); }

    //  The expansions in progress, with the ones that wait for the end of an
    //  included file.
    int          GetExpansionDepth () const { return m_expansionDepth; }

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
    //  A file, and the expansions that go on after it.
    struct OpenFile
    {
        std::unique_ptr<Ca65Lexer>                      lexer;
        std::vector<std::unique_ptr<ICa65TokenSource>>  suspended;
    };

    bool  TryNextExpanded ();
    bool  TryNextInFile   ();
    void  PopExpansion    ();
    void  EndWithError    (const std::string & message);

    Ca65Diagnostics                                 & m_diagnostics;
    Ca65LineInfos                                   & m_lineInfos;
    ICa65TokenHooks                                 * m_hooks             = nullptr;
    Ca65Token                                         m_current;
    std::vector<OpenFile>                             m_files;
    std::vector<std::unique_ptr<ICa65TokenSource>>    m_expansions;
    int                                               m_expansionDepth    = 0;
    int                                               m_rawDepth          = 0;
    int                                               m_defineSuspensions = 0;
    bool                                              m_isEnded           = false;
    size_t                                            m_expandedCount     = 0;
    size_t                                            m_maxExpanded       = 0;
    size_t                                            m_maxExpansionSize  = 0;
    size_t                                            m_expansionSize     = 0;    // the bytes of memory for the expansions in progress
};
