#pragma once

#include "Debugger/DebugProcessor.h"





////////////////////////////////////////////////////////////////////////////////
//
//  NumberSyntax
//
//  How a number is written. A bare number is hex in every mode; $ and 0x
//  mark hex and 0n marks decimal. AppleWin's syntax, which Casso and the
//  Monitor's / lines also use, takes # for hex as well.
//
////////////////////////////////////////////////////////////////////////////////

enum class NumberSyntax
{
    AppleWin,
    WinDbg,
    GSSquared,
};





////////////////////////////////////////////////////////////////////////////////
//
//  IDebugExpressionContext
//
//  What an expression can read while it is evaluated: the registers, memory
//  through a side-effect-free peek, and the enabled symbol tables. Symbol
//  lookup ignores case. The number syntax is the one the line was typed in.
//
////////////////////////////////////////////////////////////////////////////////

class IDebugExpressionContext
{
public:
    virtual ~IDebugExpressionContext() = default;

    virtual bool          TryGetRegister   (const std::string & name, Word & value) const    = 0;
    virtual bool          TryPeek          (Word address, Byte & value) const                = 0;

    //  The byte a read of a $C000-$C0FF switch would return, worked out by its
    //  device without operating it; false where reading is the operation. The
    //  default returns false, since it has no devices.
    virtual bool          TryPeekIo        (Word address, Byte & value) const                { (void) address; value = 0; return false; }

    //  A byte of a physical memory bank, or of the system bank for kSystemBank,
    //  for a machine with banks beyond its 64K view (the Apple ///); false for
    //  an absent bank and on every other machine. The address counts from the
    //  bank's first byte, and for the system bank it is the address in the
    //  64K view.
    static constexpr Byte  kSystemBank = 0xFF;
    virtual bool          TryPeekBank      (Byte bank, Word address, Byte & value) const     { (void) bank; (void) address; value = 0; return false; }

    //  True while a machine with banks is locked into Apple II emulation, as
    //  an Apple /// is by its Apple II Emulation disk: its software is an
    //  Apple II's.
    virtual bool          IsApple2Emulation () const                                          { return false; }
    virtual bool          TryResolveSymbol  (const std::string & name, Word & address) const  = 0;
    virtual NumberSyntax  GetNumberSyntax   () const                                          { return NumberSyntax::AppleWin; }

    //  Whether TryGetRegister has the Z80's registers (Z80RegisterNames) in
    //  place of the 6502's.
    virtual bool          IsZ80            () const                                          { return false; }

    //  The same session's context for a processor. The default has only one.
    virtual const IDebugExpressionContext  & GetContext (DebugProcessor processor) const     { (void) processor; return *this; }

    //  A number that changes whenever the symbols the name could resolve to
    //  change, so an expression can skip looking up a name already found not
    //  to be a symbol. Zero, the default, is for a name whose value is worked
    //  out at each lookup.
    virtual uint64_t      GetSymbolRevision (const std::string & name) const                 { (void) name; return 0; }

    //  Whether a name in the text is a C variable of the loaded program, and
    //  the text's value as a C expression at the stop. EvaluateC returns
    //  kNotInScope for a variable that isn't in scope there. The defaults
    //  have no C program.
    virtual bool     IsCExpression (const std::string & text) const                               { (void) text; return false; }
    virtual HRESULT  EvaluateC     (const std::string & text, int32_t & value, std::string & error) const { (void) text; value = 0; error = kpszNoCProgram; return E_NOTIMPL; }

    //  The same for an expression of a Pascal program's variables, whose value is
    //  whether the condition is true.
    virtual bool     IsPascalExpression (const std::string & text) const                                      { (void) text; return false; }
    virtual HRESULT  TestPascal         (const std::string & text, bool & isTrue, std::string & error) const  { (void) text; isTrue = false; error = kpszNoPascalProgram; return E_NOTIMPL; }

    static constexpr const char  * kpszNoPascalProgram = "It is a Pascal expression, and no Pascal program with its variables is running.";
    static constexpr const char  * kpszNoCProgram = "No C program is loaded.";
    static constexpr HRESULT       kNotInScope    = __HRESULT_FROM_WIN32 (ERROR_NOT_FOUND);
};
