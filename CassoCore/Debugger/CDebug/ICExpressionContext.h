#pragma once

struct CRegister;
struct CValue;





////////////////////////////////////////////////////////////////////////////////
//
//  ICExpressionContext
//
//  What a C expression reads at a stop. FindVariable looks a name up in the
//  frame's scopes, innermost first, then in the globals and file statics,
//  or in the file's alone when `file` is given; -1 when no variable in scope
//  has the name. TryGetRegister reads A, X, Y, P, S, and PC; TryReadRegister
//  reads an RC or RS register. IsInCCode is whether the frame's PC is in a
//  function with debug info.
//
////////////////////////////////////////////////////////////////////////////////

class ICExpressionContext
{
public:
    virtual ~ICExpressionContext() = default;

    virtual int   FindVariable     (const std::string & file, const std::string & name) const = 0;
    virtual bool  TryReadVariable  (int variable, CValue & value) = 0;
    virtual bool  TryReadMemory    (Word address, Byte & value) const = 0;
    virtual bool  TryGetRegister   (const std::string & name, Word & value) const = 0;
    virtual bool  TryReadRegister  (const CRegister & reg, uint32_t & value) const = 0;
    virtual bool  TryResolveSymbol (const std::string & name, Word & address) const = 0;
    virtual bool  IsInCCode        () const = 0;
};
