#pragma once

#include "Debugger/Pascal/PascalCodeImage.h"
#include "Debugger/Pascal/PascalDecompiledText.h"
#include "Debugger/Pascal/PascalTree.h"
#include "Debugger/Pascal/PascalUserLabels.h"

class Microcode;
class PCodeCalleeTable;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDecompiler
//
//  Makes Pascal from the p-code of a code file.
//
////////////////////////////////////////////////////////////////////////////////

class PascalDecompiler
{
public:
    static void  MakeTree (const PascalCodeImage & image, PascalTree & outTree);

    //  The instruction set is for assembly procedures. With none, their code
    //  isn't in the text. The user's labels don't change what line anything is on.
    static void  Decompile (const PascalCodeImage & image, const Microcode * instructionSet, PascalDecompiledText & outText, std::span<const UserLabel> labels = {});

    //  Whether another language's compiler made the code file. Apple FORTRAN's
    //  programs call its run-time unit.
    static bool  IsOtherLanguage (const PascalCodeImage & image);

private:
    static constexpr int  kProgramSegment = 1;

    static void  AddProcedures (const PascalCodeImage & image, PascalTree & ioTree);
    static void  AddLibrary    (const PascalCodeImage & image, PCodeCalleeTable & ioCallees);
    static void  FindParents   (PascalTree & ioTree);
    static void  FindCallers   (const PascalCodeImage & image, PascalTree & ioTree);
    static void  Decompile     (const PascalCodeSegment & segment, const PCodeCalleeTable & callees, int procedure, PascalTree & ioTree);
};
