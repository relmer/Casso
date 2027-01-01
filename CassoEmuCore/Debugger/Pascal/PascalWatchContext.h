#pragma once

#include "Debugger/CDebug/CValue.h"
#include "Debugger/Pascal/IPascalExpressionContext.h"
#include "Debugger/Pascal/PascalSources.h"

class  IDebugTarget;
class  PascalMachine;
struct PascalFrame;
struct PascalFrameView;
struct PascalView;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalFrameWord
//
//  A parameter or local word of a procedure, by its number in the frame.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalFrameWord
{
    int   number      = 0;
    bool  isParameter = false;     // a function's result is counted with its parameters
    Word  address     = 0;
    Word  value       = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchContext
//
//  The variables of an active procedure, as declared: the procedure's,
//  those of each procedure it is declared in, and the program's. Without a listing
//  they are the words of its frame, the parameters first and then the locals.
//
////////////////////////////////////////////////////////////////////////////////

class PascalWatchContext : public IPascalExpressionContext
{
public:
    //  Reads a byte of the memory the variables are in.
    using Peek = std::function<bool (Word address, Byte & outValue)>;

    static void  GetWords (const PascalMachine & machine, const PascalFrame & frame, std::vector<PascalFrameWord> & outWords);

    PascalWatchContext (const PascalView & view, size_t frame, const PascalSourceList & sources, const IDebugTarget & target);
    PascalWatchContext (const PascalView & view, size_t frame, const PascalSourceList & sources, Peek peek);

    //  Null for a procedure that no listing has.
    const std::shared_ptr<const PascalDeclarations>  & GetDeclarations () const override { return m_declarations; }
    const PascalSource                               * GetSource       () const { return m_source; }

    //  The procedure's scope, -1 with no declarations.
    int   GetScope () const override { return m_scope; }

    //  Where an edit writes a byte of a variable.
    CByteTarget  GetTarget (Word address) const;

    //  A variable by its identifier, as a statement of the procedure finds it.
    //  False with outError for one that isn't declared or can't be read.
    bool  TryFindVariable (const std::string & identifier, PascalPlace & outPlace, std::string & outError) const override;
    bool  TryGetPlace     (const PascalDeclarations::Found & found, PascalPlace & outPlace, std::string & outError) const;

    //  The identifier of the variable with an address in it, or of the VAR
    //  parameter whose word has the address. Empty for an address in none that a
    //  statement of the procedure can use.
    std::string  FindIdentifierAt (Word address) const;

    //  What a pointer is to.
    bool  TryDeref    (const PascalPlace & pointer, PascalPlace & outPlace, std::string & outError) const override;

    //  The words of a value. That of a packed part is its word, whole.
    bool  TryRead     (const PascalPlace & place, std::vector<Word> & outWords) const override;
    bool  TryReadWord (Word address, Word & outValue) const;

private:
    static constexpr int  kWordBytes = 2;

    bool  TryPeek      (Word address, Byte & outValue) const;
    bool  TryGetFrame  (const PascalScope & scope, Word & outMp, std::string & outError) const;
    bool  IsIn         (const PascalScope & scope, const PascalVariable & variable, Word address) const;
    bool  IsBeforeCopy (const PascalVariable & variable) const;

    const PascalView                         & m_view;
    const PascalFrameView                    * m_frame  = nullptr;
    Peek                                       m_peek;
    const PascalSource                       * m_source = nullptr;
    std::shared_ptr<const PascalDeclarations>  m_declarations;
    int                                        m_scope  = -1;
};
