#include "Pch.h"

#include "Debugger/Pascal/PCodeTouches.h"

#include "Debugger/Pascal/PascalView.h"
#include "Debugger/Pascal/PCodeCalleeTable.h"
#include "Debugger/Pascal/PCodeStackTracker.h"
#include "PCodeDisassembler.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeTouches::Result::IsBefore
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeTouches::Result::IsBefore (int offset, int stackWords) const
{
    return std::ranges::contains (next, offset) && (!depth.has_value() || *depth == stackWords);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeTouches::FindLine
//
////////////////////////////////////////////////////////////////////////////////

size_t PCodeTouches::FindLine (const std::vector<PCodeLine> & lines, int offset)
{
    return (size_t) (std::ranges::find_if (lines, [offset] (const PCodeLine & line) { return !line.isCase && (int) line.offset == offset; }) - lines.begin());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeTouches::Find
//
////////////////////////////////////////////////////////////////////////////////

std::optional<PCodeTouches::Result> PCodeTouches::Find (const PascalView & view, size_t frame, const ReadWord & readWord)
{
    const PascalSegmentView  * segment = (frame < view.frames.size()) ? view.FindSegment (view.frames[frame].position.segment) : nullptr;
    std::vector<PCodeLine>     lines;
    size_t                     at      = 0;
    size_t                     after   = 0;
    Result                     result;



    if (segment == nullptr || segment->code == nullptr || segment->code->hash != view.frames[frame].position.segmentHash)
    {
        return std::nullopt;
    }

    segment->code->GetInstructions (view.frames[frame].position.procedure, lines);
    at = FindLine (lines, view.frames[frame].position.offset);

    if (at == lines.size() || !lines[at].isDefined)
    {
        return std::nullopt;
    }

    AddVariable (view, frame, lines[at], readWord, result);

    if (frame == 0 && view.isAtFetch)
    {
        AddIndirect (view, lines[at], result);
        RunStack    (view, view.frames[frame].position, lines[at], result);
    }

    if (lines[at].target.has_value())
    {
        result.next.push_back ((int) *lines[at].target);
    }

    //  The cases of XJP are after the jump that follows it.
    for (size_t i = at + 2; (PCodeOp) lines[at].opcode == PCodeOp::Xjp && i < lines.size() && lines[i].isCase; i++)
    {
        result.next.push_back ((int) lines[i].target.value_or (0));
    }

    after = at + 1;

    while (after < lines.size() && lines[after].isCase)
    {
        after++;
    }

    if (after < lines.size())
    {
        result.next.push_back ((int) lines[after].offset);
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeTouches::AddVariable
//
//  A word of the frame, of the program, or of a procedure around this one. A word
//  of a unit's data segment has no address in the code, so it isn't listed.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeTouches::AddVariable (const PascalView & view, size_t frame, const PCodeLine & line, const ReadWord & readWord, Result & ioResult)
{
    PCodeOp  op       = (PCodeOp) line.opcode;
    bool     isShort  = line.opcode >= (Byte) PCodeOp::Sldl;
    bool     isLocal  = op == PCodeOp::Ldl || op == PCodeOp::Lla || op == PCodeOp::Stl || (isShort && op < PCodeOp::Sldo);
    bool     isGlobal = op == PCodeOp::Ldo || op == PCodeOp::Lao || op == PCodeOp::Sro || (op >= PCodeOp::Sldo && op < PCodeOp::Sind);
    bool     isOuter  = op == PCodeOp::Lod || op == PCodeOp::Lda || op == PCodeOp::Str;
    Word     mp       = isGlobal ? view.registers.base : view.frames[frame].frame.mp;
    Item     item     = { .kind = isLocal ? Item::Kind::Local : isGlobal ? Item::Kind::Global : Item::Kind::Memory, .number = isOuter ? line.second : line.first };



    if (!isLocal && !isGlobal && !isOuter)
    {
        return;
    }

    for (int level = isOuter ? line.first : 0; level > 0; level--)
    {
        if (!readWord ((Word) (mp + PascalMachine::kStaticLink), mp))
        {
            return;
        }
    }

    item.address = (Word) (mp + PascalMachine::kFirstWord + item.number * kWordBytes);
    item.isWrite = op == PCodeOp::Stl || op == PCodeOp::Sro || op == PCodeOp::Str;
    ioResult.items.push_back (item);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeTouches::AddIndirect
//
//  The memory whose address is on the stack. A packed field's is under its width
//  and its first bit, and a byte's is a base and an index.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeTouches::AddIndirect (const PascalView & view, const PCodeLine & line, Result & ioResult)
{
    auto  add = [&view, &ioResult] (int word, int offset, bool isWrite, bool isVariableOnly = false)
    {
        if (word >= 0 && word < (int) view.stack.size())
        {
            ioResult.items.push_back ({ .address = (Word) (view.stack[(size_t) word].value + offset), .isWrite = isWrite, .isVariableOnly = isVariableOnly });
        }
    };
    auto  addByte = [&view, &ioResult] (int word, bool isWrite)
    {
        if (word + 1 < (int) view.stack.size())
        {
            ioResult.items.push_back ({ .address = (Word) (view.stack[(size_t) word + 1].value + view.stack[(size_t) word].value), .isByte = true, .isWrite = isWrite });
        }
    };



    if (line.opcode >= (Byte) PCodeOp::Sind)
    {
        add (0, line.first * kWordBytes, false);
        return;
    }

    switch ((PCodeOp) line.opcode)
    {
        case PCodeOp::Ind:  add     (0, line.first * kWordBytes, false); break;
        case PCodeOp::Ldm:  add     (0, 0, false);                       break;
        case PCodeOp::Sto:  add     (1, 0, true);                        break;
        case PCodeOp::Stm:  add     (line.first, 0, true);               break;
        case PCodeOp::Ldp:  add     (2, 0, false);                       break;
        case PCodeOp::Stp:  add     (3, 0, true);                        break;
        case PCodeOp::Ldb:  addByte (0, false);                          break;
        case PCodeOp::Stb:  addByte (1, true);                           break;

        case PCodeOp::Mov:
        case PCodeOp::Sas:
            add (1, 0, true);
            add (0, 0, false, true);
            break;

        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeTouches::RunStack
//
//  The words the instruction takes, from the words that are there. The procedures'
//  parameters are looked up only for a call. The tracker starts a statement after
//  XJP, without the selector it takes.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeTouches::RunStack (const PascalView & view, const PascalPosition & position, const PCodeLine & line, Result & ioResult)
{
    PCodeOp            op     = (PCodeOp) line.opcode;
    bool               isCall = op == PCodeOp::Cip || op == PCodeOp::Clp || op == PCodeOp::Cgp || op == PCodeOp::Cxp || op == PCodeOp::Cbp;
    PCodeCalleeTable   callees;
    PCodeStackTracker  tracker (callees, position.segment);
    int                popped = 0;



    for (const PascalSegmentView & segment : view.segments)
    {
        if (isCall && segment.code != nullptr)
        {
            callees.AddSegment (*segment.code);
        }
    }

    for (size_t i = view.stack.size(); i > 0; i--)
    {
        tracker.PushValue (view.stack[i - 1].value);
    }

    tracker.Run (line);
    popped = (op == PCodeOp::Xjp) ? 1 : tracker.GetPopped();

    for (int i = 0; i < (std::min) (popped, (int) view.stack.size()); i++)
    {
        ioResult.items.push_back ({ .kind = Item::Kind::Stack, .number = i, .address = view.stack[(size_t) i].address });
    }

    if (tracker.IsExact() && tracker.GetPushed().has_value())
    {
        ioResult.pushed = *tracker.GetPushed();
        ioResult.depth  = (int) view.stack.size() - popped + ioResult.pushed;
    }
}
