#pragma once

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
//  PascalPlace
//
//  Where a variable or a part of one is: the address of its first word, and for a
//  packed one its bits in that word. isShared is a value parameter that the
//  procedure has not copied yet, so it is where the caller has it.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalPlace
{
    int   type      = PascalTypes::kUnknown;
    Word  address   = 0;
    int   bitOffset = 0;
    int   bitWidth  = 0;
    bool  isShared  = false;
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

class PascalWatchContext
{
public:
    static void  GetWords (const PascalMachine & machine, const PascalFrame & frame, std::vector<PascalFrameWord> & outWords);

    PascalWatchContext (const PascalView & view, size_t frame, const PascalSourceList & sources, const IDebugTarget & target);

    //  Null for a procedure that no listing has.
    const std::shared_ptr<const PascalDeclarations>  & GetDeclarations () const { return m_declarations; }
    const PascalSource                               * GetSource       () const { return m_source; }

    //  The procedure's scope, -1 with no declarations.
    int   GetScope () const { return m_scope; }

    //  The memory space the variables are in, empty for the CPU's view.
    const char *  GetSpace() const;

    //  A variable by its identifier, as a statement of the procedure finds it.
    //  False with outError for one that isn't declared or can't be read.
    bool  TryFindVariable (const std::string & identifier, PascalPlace & outPlace, std::string & outError) const;
    bool  TryGetPlace     (const PascalDeclarations::Found & found, PascalPlace & outPlace, std::string & outError) const;

    //  An array's element or a record's field, and what a pointer is to.
    static PascalPlace  GetPart  (const PascalPlace & place, const PascalPart & part);
    bool                TryDeref (const PascalPlace & pointer, PascalPlace & outPlace, std::string & outError) const;

    //  The words of a value. That of a packed part is its word, whole.
    bool  TryRead     (const PascalPlace & place, std::vector<Word> & outWords) const;
    bool  TryReadWord (Word address, Word & outValue) const;

private:
    //  No variable is on the zero page, the 6502's stack, or the text screen.
    static constexpr Word  kHeapFirst = 0x0800;
    static constexpr int   kWordBytes = 2;

    bool  TryPeek      (Word address, Byte & outValue) const;
    bool  IsBeforeCopy (const PascalVariable & variable) const;

    const PascalView                         & m_view;
    const PascalFrameView                    * m_frame  = nullptr;
    const IDebugTarget                       & m_target;
    const PascalSource                       * m_source = nullptr;
    std::shared_ptr<const PascalDeclarations>  m_declarations;
    int                                        m_scope  = -1;
};
