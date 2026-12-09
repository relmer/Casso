#pragma once

#include "Pch.h"

struct BasicLine;
struct BasicVariable;
struct BasicArray;
struct BasicFrame;
struct BasicReference;
enum class BasicType;





////////////////////////////////////////////////////////////////////////////////
//
//  IBasicProgram
//
//  A BASIC program and its state in memory, as the BASIC panes, the BASIC
//  commands and BasicStopMonitor read it, for whichever interpreter the
//  machine runs: Applesoft or Business BASIC. Every read is a peek.
//
////////////////////////////////////////////////////////////////////////////////

class IBasicProgram
{
public:
    virtual ~IBasicProgram() = default;

    //  The interpreter's name, as the BASIC view shows it.
    virtual const char         * GetDialectName    () const = 0;

    //  False when the program in memory cannot be followed to its end: no
    //  program, or one being edited.
    virtual bool                 TryGetListing     (std::vector<BasicLine> & lines) const = 0;
    virtual std::optional<Word>  GetCurrentLine    () const = 0;
    virtual bool                 IsAtPrompt        (Byte stackPointer) const = 0;
    virtual void                 GetVariables      (std::vector<BasicVariable> & variables) const = 0;
    virtual void                 GetArrays         (std::vector<BasicArray> & arrays) const = 0;
    virtual void                 GetFrames         (std::vector<BasicFrame> & frames) const = 0;

    //  The text pointer, as BasicLine::address counts it, moved onto the
    //  statement's first token when the interpreter is not yet on it.
    virtual Word                 GetTextPointer    (bool isAtStatement) const = 0;

    //  A variable or array element written as the dialect writes it; false
    //  for text that is not one.
    virtual bool                 ParseReference    (const std::string & text, BasicReference & reference) const = 0;

    //  The value's bytes, none for a variable that does not exist yet, so two
    //  reads compare equal exactly when the value is the same.
    virtual std::vector<Byte>    GetValueBytes     (const BasicReference & reference) const = 0;
    virtual std::string          GetValueText      (const BasicReference & reference) const = 0;

    //  Bytes GetValueBytes returned, as PRINT prints the value.
    virtual std::string          FormatValueBytes  (BasicType type, const std::vector<Byte> & bytes) const = 0;
};
