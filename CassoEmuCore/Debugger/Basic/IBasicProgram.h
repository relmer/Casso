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

    //  The interpreter's name, for the BASIC view.
    virtual const char         * GetDialectName    () const = 0;

    //  Whether every character of a name counts, as in Business BASIC, and
    //  not the first two alone, as in Applesoft.
    virtual bool                 HasLongNames      () const = 0;

    //  False when the program in memory cannot be followed to its end: no
    //  program, or one being edited.
    virtual bool                 TryGetListing     (std::vector<BasicLine> & lines) const = 0;
    virtual std::optional<Word>  GetCurrentLine    () const = 0;
    virtual bool                 IsAtPrompt        (Byte stackPointer) const = 0;

    //  Whether the variables and arrays can be read: false when another
    //  program in memory has moved the table pointers.
    virtual bool                 HasTables         () const = 0;
    virtual void                 GetVariables      (std::vector<BasicVariable> & variables) const = 0;
    virtual void                 GetArrays         (std::vector<BasicArray> & arrays) const = 0;
    virtual void                 GetFrames         (std::vector<BasicFrame> & frames) const = 0;

    //  The text pointer, as BasicLine::address counts it, moved onto the
    //  statement's first token when the interpreter is not yet on it.
    virtual Word                 GetTextPointer    (bool isAtStatement) const = 0;

    //  A variable or array element written as the dialect writes it; false
    //  for text that is not one.
    virtual bool                 ParseReference    (const std::string & text, BasicReference & reference) const = 0;

    //  Whether the variable or element exists. Its bytes, none for one that
    //  does not exist yet, so two reads compare equal exactly when the value is the same.
    virtual bool                 HasValue          (const BasicReference & reference) const = 0;
    virtual std::vector<Byte>    GetValueBytes     (const BasicReference & reference) const = 0;
    virtual std::string          GetValueText      (const BasicReference & reference) const = 0;

    //  Bytes GetValueBytes returned, as PRINT prints the value.
    virtual std::string          FormatValueBytes  (BasicType type, const std::vector<Byte> & bytes) const = 0;

    //  Where the interpreter's code passes, for the stop monitor: the JSR to
    //  the statement dispatcher with the text pointer on the statement's
    //  first token, NEWSTT at the program's end, and ERROR with the error's
    //  code in X.
    virtual Word                 GetStatementAddress  () const = 0;
    virtual Word                 GetProgramEndAddress () const = 0;
    virtual Word                 GetErrorAddress      () const = 0;

    //  At the statement dispatch: whether the statement is the first of the
    //  line.
    virtual bool                 IsAtLineStart     (Word line) const = 0;

    //  The stack address of the newest frame's first byte, from the stack
    //  pointer the statement began with.
    virtual Word                 GetStatementStack () const = 0;

    //  At ERROR: whether ON ERR handles the error, and the error's message.
    virtual bool                 IsErrorHandled    () const = 0;
    virtual std::string          GetErrorMessage   (Byte code) const = 0;
};
