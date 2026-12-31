#pragma once

#include "Debugger/DebugAddress.h"
#include "Debugger/Pascal/PascalPosition.h"
#include "Ui/Debugger/DebuggerViewSnapshot.h"

struct PascalSource;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSourcePlaces
//
//  A line of a Pascal document and its p-code, each found from the other. The
//  source view's and the P-code pane's commands that go to the other use it.
//
////////////////////////////////////////////////////////////////////////////////

class PascalSourcePlaces
{
public:
    struct Line
    {
        int   file         = -1;      // the document's id
        int   line         = 0;
        bool  isDecompiled = false;
    };

    //  The first p-code of a line, or of the next line that has some.
    static std::optional<PascalPosition>  FindCode      (const DebuggerViewSnapshot & snapshot, int file, int line);

    //  The line of an instruction, in the listing when there is one.
    static std::optional<Line>            FindLine      (const DebuggerViewSnapshot & snapshot, const PascalPosition & position);

    //  The line with the same p-code in the program's other text: the decompiled
    //  Pascal from a listing, and a listing from the decompiled Pascal.
    static std::optional<Line>            FindOtherView (const DebuggerViewSnapshot & snapshot, int file, int line);

    //  Where the first p-code of a line, or an instruction, is in memory. None for
    //  a segment that isn't loaded.
    static std::optional<DebugAddress>    FindAddress   (const DebuggerViewSnapshot & snapshot, int file, int line);
    static std::optional<DebugAddress>    FindAddress   (const DebuggerViewSnapshot & snapshot, const PascalPosition & position);

    //  The lines with the p-code at an address, that of a listing first.
    static std::vector<Line>              FindLinesAt   (const DebuggerViewSnapshot & snapshot, const DebugAddress & address);

    //  The identifier a document has for the procedure of an instruction.
    static std::optional<std::string>     FindProcedure (const DebuggerViewSnapshot & snapshot, const PascalPosition & position);

    //  A source state's texts and lines of the documents, and its list of files.
    static void  SetSources (const std::shared_ptr<const std::vector<std::shared_ptr<const PascalSource>>> & sources, DebuggerViewSnapshot::SourceState & ioState);
    static void  AddFiles   (const std::vector<std::shared_ptr<const PascalSource>> & sources, DebuggerViewSnapshot::SourceState & ioState);

private:
    static const PascalSource  * FindSource (const DebuggerViewSnapshot & snapshot, int file);
};
