#include "Pch.h"

#include "Debugger/Pascal/PCodeFlowGraph.h"

#include "PCodeDisassembler.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeFlowGraph::SetProblem
//
//  The first one found is the one reported.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeFlowGraph::SetProblem (Problem problem, int offset)
{
    if (m_problem == Problem::None)
    {
        m_problem       = problem;
        m_problemOffset = offset;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeFlowGraph::FindTargets
//
//  What is after the return is the jump table, and not code.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeFlowGraph::FindTargets (const std::vector<PCodeLine> & lines)
{
    std::set<int>  starts;



    for (const PCodeLine & line : lines)
    {
        if ((int) line.offset > m_return)
        {
            break;
        }

        if (!line.isDefined)
        {
            SetProblem (Problem::Undefined, (int) line.offset);
        }

        if (!line.isCase)
        {
            starts.insert ((int) line.offset);
        }
    }

    for (const PCodeLine & line : lines)
    {
        int  target = line.target.has_value() ? (int) *line.target : 0;

        if ((int) line.offset > m_return || !line.target.has_value())
        {
            continue;
        }

        if (target < 0 || target > m_return)
        {
            SetProblem (Problem::JumpOutside, (int) line.offset);
        }
        else if (!starts.contains (target))
        {
            SetProblem (Problem::JumpInside, (int) line.offset);
        }

        m_targets.insert (target);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeFlowGraph::MakeBlocks
//
////////////////////////////////////////////////////////////////////////////////

void PCodeFlowGraph::MakeBlocks (const std::vector<PCodeLine> & lines)
{
    bool  isNew = true;



    for (const PCodeLine & line : lines)
    {
        PCodeOp  op     = (PCodeOp) line.opcode;
        int      offset = (int) line.offset;
        bool     isJump = op == PCodeOp::Ujp || op == PCodeOp::Fjp || op == PCodeOp::Efj || op == PCodeOp::Nfj;

        if (offset > m_return)
        {
            break;
        }

        //  The words of a case table are the rest of its XJP.
        if (line.isCase)
        {
            m_blocks.back().next.push_back ((int) line.target.value_or (0));
            m_blocks.back().end = offset + (int) line.bytes.size();
            isNew               = true;
            continue;
        }

        if (isNew || m_targets.contains (offset))
        {
            if (!m_blocks.empty() && !isNew)
            {
                m_blocks.back().next.push_back (offset);
            }

            m_blocks.push_back ({ offset, offset, {} });
        }

        m_blocks.back().end = offset + (int) line.bytes.size();
        isNew               = isJump;

        if (isJump)
        {
            m_blocks.back().next.push_back ((int) line.target.value_or (0));
        }

        if (isJump && op != PCodeOp::Ujp)
        {
            m_blocks.back().next.push_back (m_blocks.back().end);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeFlowGraph::Build
//
////////////////////////////////////////////////////////////////////////////////

void PCodeFlowGraph::Build (const std::vector<PCodeLine> & lines, const PCodeLine * last)
{
    *this = PCodeFlowGraph();

    if (last == nullptr)
    {
        SetProblem (Problem::NoReturn, 0);
        return;
    }

    m_return = (int) last->offset;
    FindTargets (lines);

    if (m_problem == Problem::None)
    {
        MakeBlocks (lines);
    }
}
