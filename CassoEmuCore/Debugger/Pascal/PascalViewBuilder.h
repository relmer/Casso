#pragma once

#include "Pch.h"

#include "Debugger/Pascal/PascalSources.h"

class  PascalCodeFiles;
class  PascalMachine;
struct PascalView;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalViewBuilder
//
//  Reads a stopped p-machine into the view the Pascal panes and commands use, and adds
//  the identifiers and lines that the sources have for it.
//
////////////////////////////////////////////////////////////////////////////////

class PascalViewBuilder
{
public:
    //  The registers, the stack, the segments, and the frames with their positions
    //  and words. `isInAssembly` is a stop in an assembly procedure.
    static std::shared_ptr<PascalView>  Make             (PascalMachine & machine, const PascalCodeFiles & files, bool isInAssembly);
    static void                         SetNames         (const PascalCodeFiles & files, const PascalSourceList & sources, PascalView & ioView);

    //  The segment's name from its code file or a source, or `segment <n>`.
    static std::string                  GetSegmentName   (const PascalCodeFiles & files, const PascalSourceList & sources, int number, const std::string & hash);

    //  A procedure's identifier, or empty.
    static std::string                  FindProcedure    (const PascalSourceList & sources, const PascalPosition & position);

    //  The identifier, or `procedure <n>`.
    static std::string                  GetProcedureName (const PascalSourceList & sources, const PascalPosition & position);

    //  The line a position is in. Sets nothing with none.
    static void                         FillLine         (const PascalSourceList & sources, const PascalPosition & position, std::string & outFile, int & outLine);

    //  Whether a procedure of the call stack is in a code file other than the
    //  operating system's.
    static bool                         HasProgram       (const PascalView & view);

private:
    static void  FillSegments (PascalMachine & machine, const PascalCodeFiles & files, PascalView & ioView);
    static void  FillFrames   (PascalMachine & machine, bool isInAssembly, PascalView & ioView);
};
