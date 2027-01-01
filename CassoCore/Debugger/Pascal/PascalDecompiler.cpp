#include "Pch.h"

#include "Debugger/Pascal/PascalDecompiler.h"

#include "Debugger/Pascal/PascalLabeler.h"
#include "Debugger/Pascal/PascalLibrary.h"
#include "Debugger/Pascal/PascalStructurer.h"
#include "Debugger/Pascal/PascalTypeInference.h"
#include "Debugger/Pascal/PascalTypeLayout.h"
#include "Debugger/Pascal/PascalWriter.h"
#include "Debugger/Pascal/PCodeCalleeTable.h"
#include "Debugger/Pascal/PCodeExpressionBuilder.h"
#include "Debugger/Pascal/PCodeFlowGraph.h"
#include "Debugger/Pascal/PCodeUnknownCallees.h"





static constexpr const char  * s_kpszChanged  = "its p-code was changed after it was compiled";
static constexpr const char  * s_kpszDamaged  = "its p-code is damaged or encrypted";
static constexpr const char  * s_kpszCompiler = "it was built with another compiler";
static constexpr const char  * s_kpszPattern  = "it has an instruction pattern Casso doesn't recognize";





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDecompiler::AddProcedures
//
////////////////////////////////////////////////////////////////////////////////

void PascalDecompiler::AddProcedures (const PascalCodeImage & image, PascalTree & ioTree)
{
    std::vector<PCodeLine>  lines;



    for (const PascalCodeSegment & segment : image.GetSegments())
    {
        ioTree.segments[segment.number] = segment.name;

        for (const PascalCodeProcedure & code : segment.procedures)
        {
            PascalTreeProcedure    procedure;
            const PCodeLine      * last      = nullptr;

            if (!code.isPresent)
            {
                continue;
            }

            procedure.segment        = segment.number;
            procedure.number         = code.number;
            procedure.lexLevel       = code.lexLevel;
            procedure.address        = (int) code.enter;
            procedure.parameterWords = code.parameterBytes / 2;
            procedure.dataWords      = code.dataBytes / 2;
            procedure.isAssembly     = code.isAssembly;
            procedure.failure        = code.isDamaged ? s_kpszDamaged : "";
            procedure.frame          = (int) ioTree.procedures.size();

            segment.GetInstructions (code.number, lines);

            last                  = segment.FindReturn (code.number, lines);
            procedure.resultWords = (last != nullptr) ? last->first : 0;

            for (const PascalCodeSegment::Variable & variable : segment.variables)
            {
                if (code.number != 1)
                {
                    break;
                }

                procedure.identifiers[variable.offset] = variable.identifier;
                procedure.firstPrivate                 = (procedure.firstPrivate == 0 && variable.isPrivate) ? variable.offset : procedure.firstPrivate;
            }

            ioTree.procedures.push_back (std::move (procedure));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDecompiler::FindParents
//
//  The compiler writes a procedure's code after that of the procedures in it, so
//  a procedure is in the next one a level out. The outermost one of a segment is
//  in the program's outer block, or for one further in, in a caller's segment.
//
////////////////////////////////////////////////////////////////////////////////

void PascalDecompiler::FindParents (PascalTree & ioTree)
{
    int            & program = ioTree.program;
    std::set<int>    units;



    for (size_t i = 0; i < ioTree.procedures.size(); i++)
    {
        const PascalTreeProcedure  & procedure = ioTree.procedures[i];
        const PascalTreeProcedure  * other     = (program >= 0) ? &ioTree.procedures[(size_t) program] : nullptr;
        bool                         isOuter   = !procedure.isAssembly && procedure.number == 1 && procedure.lexLevel <= 0;

        //  The operating system is outside the program that is in its file.
        if (isOuter && (other == nullptr || procedure.lexLevel < other->lexLevel || (procedure.lexLevel == other->lexLevel && procedure.segment == kProgramSegment)))
        {
            program = (int) i;
        }
    }

    //  A segment procedure has the others of its segment inside it. A unit has
    //  procedures at its body's level.
    for (const PascalTreeProcedure & procedure : ioTree.procedures)
    {
        int  body = ioTree.Find (procedure.segment, 1);

        if (body >= 0 && body != program && procedure.number != 1 && !procedure.isAssembly && !ioTree.procedures[(size_t) body].isAssembly && procedure.lexLevel == ioTree.procedures[(size_t) body].lexLevel)
        {
            units.insert (procedure.segment);
        }
    }

    for (size_t i = 0; i < ioTree.procedures.size(); i++)
    {
        PascalTreeProcedure  & procedure = ioTree.procedures[i];
        int                    best      = -1;

        for (size_t k = 0; k < ioTree.procedures.size(); k++)
        {
            const PascalTreeProcedure  & other = ioTree.procedures[k];
            bool                         isIn  = other.segment == procedure.segment && !other.isAssembly && other.address > procedure.address && other.lexLevel == procedure.lexLevel - 1;

            if (isIn && !procedure.isAssembly && (best < 0 || other.address < ioTree.procedures[(size_t) best].address))
            {
                best = (int) k;
            }
        }

        if (procedure.isAssembly)
        {
            best = ioTree.Find (procedure.segment, 1);
        }

        if (best < 0 && program >= 0 && (int) i != program && procedure.lexLevel == ioTree.procedures[(size_t) program].lexLevel + 1)
        {
            best = program;
        }

        //  A unit's body is at the program's level, and its variables are in
        //  the program's frame.
        if (best < 0 && program >= 0 && (int) i != program && procedure.lexLevel == ioTree.procedures[(size_t) program].lexLevel)
        {
            procedure.frame = program;
            procedure.unit  = (int) i;
        }

        if (units.contains (procedure.segment))
        {
            int  body = ioTree.Find (procedure.segment, 1);

            procedure.unit = body;

            //  A unit with no program has its variables in its body's frame.
            if (procedure.isAssembly || best < 0)
            {
                best = (program >= 0 && procedure.frame != program) ? program : body;
            }
        }

        procedure.parent = (best != (int) i) ? best : -1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDecompiler::FindCallers
//
//  A segment procedure can be in another procedure than the outer block. Its
//  caller is that one, or is in it.
//
////////////////////////////////////////////////////////////////////////////////

void PascalDecompiler::FindCallers (const PascalCodeImage & image, PascalTree & ioTree)
{
    std::vector<PCodeLine>  lines;
    bool                    isFound = true;



    while (isFound)
    {
        isFound = false;

        for (const PascalCodeSegment & segment : image.GetSegments())
        {
            for (const PascalCodeProcedure & code : segment.procedures)
            {
                int  caller = ioTree.Find (segment.number, code.number);

                segment.GetInstructions (code.number, lines);

                for (const PCodeLine & line : lines)
                {
                    int  callee = ((PCodeOp) line.opcode == PCodeOp::Cxp && !line.isCase) ? ioTree.Find (line.first, line.second) : -1;
                    int  parent = caller;

                    if (callee < 0 || caller < 0 || ioTree.procedures[(size_t) callee].parent >= 0 || ioTree.GetDepth (callee) <= 1)
                    {
                        continue;
                    }

                    while (parent >= 0 && ioTree.procedures[(size_t) parent].lexLevel >= ioTree.procedures[(size_t) callee].lexLevel)
                    {
                        parent = ioTree.procedures[(size_t) parent].parent;
                    }

                    if (parent >= 0 && ioTree.procedures[(size_t) parent].lexLevel == ioTree.procedures[(size_t) callee].lexLevel - 1)
                    {
                        ioTree.procedures[(size_t) callee].parent = parent;
                        isFound                                   = true;
                    }
                }
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDecompiler::Decompile
//
////////////////////////////////////////////////////////////////////////////////

void PascalDecompiler::Decompile (const PascalCodeSegment & segment, const PCodeCalleeTable & callees, int procedure, PascalTree & ioTree)
{
    PascalTreeProcedure     & target = ioTree.procedures[(size_t) procedure];
    PCodeExpressionBuilder    builder (ioTree, callees, procedure);
    PascalStructurer          structurer (ioTree, procedure);
    PCodeFlowGraph            graph;
    std::vector<PCodeLine>    lines;



    segment.GetInstructions (target.number, lines);
    graph.Build (lines, segment.FindReturn (target.number, lines));
    target.length = graph.GetReturn();

    //  A jump into an instruction is made by a patch: the rest of the code is
    //  as it was.
    if (graph.GetProblem() != PCodeFlowGraph::Problem::None)
    {
        target.failure       = (graph.GetProblem() == PCodeFlowGraph::Problem::JumpInside) ? s_kpszChanged : s_kpszDamaged;
        target.failureOffset = graph.GetProblemOffset();
        return;
    }

    if (!builder.Build (lines, graph))
    {
        target.failure       = s_kpszPattern;
        target.failureOffset = builder.GetFailedOffset();
        return;
    }

    target.firstTemporary = builder.GetFirstTemporary();

    if (!structurer.Run (builder.TakeStatements()))
    {
        target.failure       = s_kpszPattern;
        target.failureOffset = structurer.GetFailedOffset();
        target.statements.clear();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDecompiler::AddLibrary
//
//  The library units the program uses that aren't in its code file.
//
////////////////////////////////////////////////////////////////////////////////

void PascalDecompiler::AddLibrary (const PascalCodeImage & image, PCodeCalleeTable & ioCallees)
{
    std::vector<PCodeLine>  lines;



    for (const PascalCodeSegment & segment : image.GetSegments())
    {
        for (const PascalCodeProcedure & procedure : segment.procedures)
        {
            segment.GetInstructions (procedure.number, lines);

            for (const PCodeLine & line : lines)
            {
                bool                          isCall  = !line.isCase && (PCodeOp) line.opcode == PCodeOp::Cxp && image.FindSegment (line.first) == nullptr;
                const PascalLibraryRoutine  * routine = isCall ? PascalLibraryRoutine::Find (line.first, line.second) : nullptr;

                if (routine != nullptr)
                {
                    ioCallees.AddCallee (line.first, line.second, routine->GetCallee());
                }
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDecompiler::IsOtherLanguage
//
////////////////////////////////////////////////////////////////////////////////

bool PascalDecompiler::IsOtherLanguage (const PascalCodeImage & image)
{
    return std::ranges::any_of (image.GetSegments(), [] (const PascalCodeSegment & segment) { return segment.name == "MAINSEGX" || segment.name == "RTUNIT"; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDecompiler::MakeTree
//
////////////////////////////////////////////////////////////////////////////////

void PascalDecompiler::MakeTree (const PascalCodeImage & image, PascalTree & outTree)
{
    PCodeCalleeTable  callees;
    bool              isOther = IsOtherLanguage (image);



    for (const PascalCodeSegment & segment : image.GetSegments())
    {
        callees.AddSegment (segment);
    }

    AddLibrary               (image, callees);
    PCodeUnknownCallees::Add (image, callees);

    AddProcedures (image, outTree);
    outTree.isApple3 = image.IsApple3();

    for (PascalTreeProcedure & procedure : outTree.procedures)
    {
        PCodeCallee  callee = callees.Find (procedure.segment, procedure.number).value_or (PCodeCallee());

        if (procedure.isAssembly)
        {
            procedure.parameterWords = callee.parameterWords;
            procedure.resultWords    = callee.resultWords;
        }
    }

    FindParents   (outTree);
    FindCallers   (image, outTree);

    for (size_t i = 0; i < outTree.procedures.size(); i++)
    {
        const PascalCodeSegment  * segment = image.FindSegment (outTree.procedures[i].segment);

        if (isOther && !outTree.procedures[i].isAssembly)
        {
            outTree.procedures[i].failure = s_kpszCompiler;
        }

        if (segment != nullptr && !outTree.procedures[i].isAssembly && outTree.procedures[i].failure.empty())
        {
            Decompile (*segment, callees, (int) i, outTree);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDecompiler::Decompile
//
////////////////////////////////////////////////////////////////////////////////

void PascalDecompiler::Decompile (const PascalCodeImage & image, const Microcode * instructionSet, PascalDecompiledText & outText, std::span<const UserLabel> labels)
{
    PascalTree            tree;
    PascalTypeInference   inference (tree);
    PascalTypeLayout      layout    (tree, inference);
    PascalWriter          writer    (image, tree, layout, instructionSet, outText);
    PascalDecompiledText  labeled;



    MakeTree (image, tree);
    inference.Run();
    layout.Run (outText.declarations);

    writer.Run();
    outText.generated = outText.declarations;

    if (labels.empty())
    {
        return;
    }

    labeled.declarations = outText.declarations;
    PascalLabeler::Apply (labels, labeled.declarations);
    PascalWriter (image, tree, layout, instructionSet, labeled, &writer).Run();

    if (labeled.lines.size() == outText.lines.size())
    {
        outText.lines = std::move (labeled.lines);
    }

    outText.declarations = std::move (labeled.declarations);
}
