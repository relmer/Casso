#include "Pch.h"

#include "Ui/Debugger/PascalSample.h"

#include "Debugger/Pascal/PascalCodeFiles.h"
#include "Debugger/Pascal/PascalInterpreterTable.h"
#include "Debugger/Pascal/PascalSessionWatches.h"
#include "Debugger/Pascal/PascalView.h"
#include "Debugger/Pascal/PascalViewBuilder.h"
#include "Debugger/Pascal/PascalWatchRows.h"
#include "Ui/Debugger/PascalSampleCode.h"
#include "Ui/Debugger/PascalSourcePlaces.h"





//  The program's procedures, by their numbers.
static constexpr int   s_kProgram       = 1;
static constexpr int   s_kAddScore      = 2;
static constexpr int   s_kPlayRound     = 3;

//  Where the sample is stopped: with WHO.SCORE and POINTS pushed, before they are
//  added.
static constexpr int   s_kStopOffset    = 11;

//  The segment is above the frames, as the interpreter loads it, and the heap is
//  after the text screen.
static constexpr Word  s_kSegmentFirst  = 0xA200;
static constexpr Word  s_kHeapEnd       = 0x0C00;
static constexpr Byte  s_kSavedSp       = 0xF0;
static constexpr Byte  s_kLoadIndirect  = 0xB1;

//  WHO is the third of the players, and its frame word is after that of POINTS.
static constexpr int   s_kWhoWord       = 2;
static constexpr int   s_kFirstVariable = 3;
static constexpr int   s_kPlayerWords   = 7;
static constexpr int   s_kScoreWord     = 6;
static constexpr int   s_kWho           = 2;

static constexpr const char  * s_kpszListing    = "tour.lst";
static constexpr const char  * s_kpszProgramKey = "walkthrough sample tour.lst";
static constexpr const char  * s_kpszBreakLine  = "ADDSCORE (PLAYERS[I]";





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSample::PascalSample
//
////////////////////////////////////////////////////////////////////////////////

PascalSample::PascalSample() :
    m_machine (m_memory)
{
    auto  row = std::ranges::find_if (PascalInterpreterTable::GetRows(), [] (const PascalInterpreterTable::Row & each)
    {
        return each.info.version == PascalVersion::Apple2_13 && !each.info.is128K && each.info.build == PascalBuild::Development;
    });



    m_machine.SetInterpreter (row->info);
    m_memory.SetPc           (row->info.fetch);

    LoadSegment();
    PutFrames();
    PutStack();
    LoadListing();
    Rebuild();
    SetVariables();
    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSample::PutWord
//
////////////////////////////////////////////////////////////////////////////////

void PascalSample::PutWord (Word address, Word value)
{
    m_memory.TryPokeSystemWord (address, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSample::LoadSegment
//
////////////////////////////////////////////////////////////////////////////////

void PascalSample::LoadSegment()
{
    std::span<const Byte>          bytes = PascalSampleCode::GetSegment();
    const PascalInterpreterInfo  & info  = m_machine.GetInterpreter();



    PascalCodeImage::TryReadSegment (std::vector<Byte> (bytes.begin(), bytes.end()), m_segment);

    for (size_t i = 0; i < bytes.size(); i++)
    {
        m_memory.TryPokeSystem ((Word) (s_kSegmentFirst + i), bytes[i]);
    }

    PutWord ((Word) (info.segmentTable  + m_segment.number * 2), (Word) (s_kSegmentFirst + bytes.size() - 2));
    PutWord ((Word) (info.segmentCounts + m_segment.number * 2), 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSample::GetJtab
//
////////////////////////////////////////////////////////////////////////////////

Word PascalSample::GetJtab (int procedure) const
{
    return (Word) (s_kSegmentFirst + m_segment.FindProcedure (procedure)->attributes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSample::GetEnter
//
////////////////////////////////////////////////////////////////////////////////

Word PascalSample::GetEnter (int procedure) const
{
    return (Word) (s_kSegmentFirst + m_segment.FindProcedure (procedure)->enter);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSample::GetFrameBytes
//
////////////////////////////////////////////////////////////////////////////////

Word PascalSample::GetFrameBytes (int procedure) const
{
    const PascalCodeProcedure  * code = m_segment.FindProcedure (procedure);



    return (Word) (PascalMachine::kFirstWord + 2 + code->parameterBytes + code->dataBytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSample::FindReturn
//
//  The offset of the instruction after the call.
//
////////////////////////////////////////////////////////////////////////////////

int PascalSample::FindReturn (int caller, int callee) const
{
    std::vector<PCodeLine>  lines;
    int                     after = 0;



    m_segment.GetInstructions (caller, lines);

    for (const PCodeLine & line : lines)
    {
        bool  isCall = (line.mnemonic == "CLP" || line.mnemonic == "CGP") && line.bytes.size() == 2 && line.bytes[1] == callee;

        after = (isCall && after == 0) ? (int) (line.offset + line.bytes.size()) : after;
    }

    return after;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSample::PutFrames
//
////////////////////////////////////////////////////////////////////////////////

void PascalSample::PutFrames()
{
    const PascalInterpreterInfo  & info    = m_machine.GetInterpreter();
    Word                           program = (Word) (s_kSegmentFirst - GetFrameBytes (s_kProgram));
    Word                           round   = (Word) (program - GetFrameBytes (s_kPlayRound));
    Word                           score   = (Word) (round   - GetFrameBytes (s_kAddScore));
    Word                           seg     = (Word) (s_kSegmentFirst + PascalSampleCode::GetSegment().size() - 2);



    //  The first frame's links are to itself.
    m_frames = { { s_kAddScore,  s_kStopOffset,                         score,   round,   program },
                 { s_kPlayRound, FindReturn (s_kPlayRound, s_kAddScore), round,   program, program },
                 { s_kProgram,   FindReturn (s_kProgram, s_kPlayRound),  program, program, program } };

    for (size_t i = 0; i < m_frames.size(); i++)
    {
        const Frame  & frame  = m_frames[i];
        const Frame  & caller = m_frames[(std::min) (i + 1, m_frames.size() - 1)];

        PutWord ((Word) (frame.mp + PascalMachine::kStaticLink),  frame.link);
        PutWord ((Word) (frame.mp + PascalMachine::kDynamicLink), frame.caller);
        PutWord ((Word) (frame.mp + PascalMachine::kSavedJtab),   GetJtab (caller.procedure));
        PutWord ((Word) (frame.mp + PascalMachine::kSavedSeg),    seg);
        PutWord ((Word) (frame.mp + PascalMachine::kSavedIpc),    (Word) (GetEnter (caller.procedure) + caller.offset));
        PutWord ((Word) (frame.mp + PascalMachine::kSavedSp),     s_kSavedSp);
    }

    //  The interpreter's fetch, the instruction the 6502 is at: LDA (IPC),Y.
    PutWord (info.fetch, (Word) (s_kLoadIndirect | (info.ipc << 8)));

    PutWord (info.seg,  seg);
    PutWord (info.jtab, GetJtab (s_kAddScore));
    PutWord (info.ipc,  (Word) (GetEnter (s_kAddScore) + s_kStopOffset));
    PutWord (info.mp,   score);
    PutWord (info.base, program);
    PutWord (info.np,   s_kHeapEnd);
    PutWord (info.kp,   score);

    PutWord ((Word) (score + PascalMachine::kFirstWord + s_kWhoWord * 2),
             (Word) (program + PascalMachine::kFirstWord + (s_kFirstVariable + s_kWho * s_kPlayerWords) * 2));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSample::PutStack
//
//  What the statement has pushed: the address of WHO.SCORE, its value, and POINTS.
//
////////////////////////////////////////////////////////////////////////////////

void PascalSample::PutStack()
{
    static constexpr Word  kStackPage = 0x0100;
    static constexpr Word  kScore     = 33;
    static constexpr Word  kPoints    = 60;
    Word                   who        = 0;
    Word                   top        = (Word) (kStackPage | s_kSavedSp);



    m_memory.TryPeekDataWord ((Word) (m_frames.front().mp + PascalMachine::kFirstWord + s_kWhoWord * 2), who);

    for (Word value : { (Word) (who + s_kScoreWord * 2), kScore, kPoints })
    {
        top = (Word) (top - 2);
        PutWord (top, value);
    }

    m_memory.SetStackPointer ((Byte) (top - 1));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSample::LoadListing
//
////////////////////////////////////////////////////////////////////////////////

void PascalSample::LoadListing()
{
    PascalSources              sources;
    const PascalCodeSegment  * segment = &m_segment;
    std::string                error;
    HRESULT                    hr      = sources.Load (s_kpszListing, PascalSampleCode::GetListing(), error);



    if (SUCCEEDED (hr))
    {
        sources.Match (PascalCodeFiles(), { &segment, 1 });
    }

    m_sources           = sources.GetAll();
    m_source.programKey = s_kpszProgramKey;
    m_source.contentKey = s_kpszProgramKey;
    PascalSourcePlaces::SetSources (m_sources, m_source);
    PascalSourcePlaces::AddFiles   (*m_sources, m_source);

    //  A document with a sample's text is opened for the walkthrough.
    m_source.sampleText = m_source.pascalText;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSample::SetVariable
//
//  A value is written as an edit in Locals writes it.
//
////////////////////////////////////////////////////////////////////////////////

void PascalSample::SetVariable (size_t frame, const char * variable, const char * value)
{
    PascalWatchContext                         context (*m_view, frame, *m_sources, [this] (Word address, Byte & outValue) { return TryPeek (address, outValue); });
    std::vector<CWatchRow>                     rows    = PascalWatchRows (context).GetExpressionRows (variable);
    std::vector<std::pair<CByteTarget, Byte>>  writes;
    std::string                                error;



    if (!rows.empty() && PascalWatchRows::TryMakeEdit (rows.front(), value, writes, error))
    {
        for (const auto & [target, byte] : writes)
        {
            m_memory.TryPokeSystem (target.address, byte);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSample::SetVariables
//
//  The second round, at its third player.
//
////////////////////////////////////////////////////////////////////////////////

void PascalSample::SetVariables()
{
    static constexpr size_t                                    kScoreFrame   = 0;
    static constexpr size_t                                    kRoundFrame   = 1;
    static constexpr size_t                                    kProgramFrame = 2;
    static constexpr std::tuple<size_t, const char *, const char *>  kValues[] =
    {
        { kProgramFrame, "PLAYERS[1].NAME",  "'ADA'"     },
        { kProgramFrame, "PLAYERS[1].SCORE", "33"        },
        { kProgramFrame, "PLAYERS[2].NAME",  "'BLAISE'"  },
        { kProgramFrame, "PLAYERS[2].SCORE", "66"        },
        { kProgramFrame, "PLAYERS[3].NAME",  "'NIKLAUS'" },
        { kProgramFrame, "PLAYERS[3].SCORE", "33"        },
        { kProgramFrame, "ROUND",            "2"         },
        { kRoundFrame,   "NUMBER",           "2"         },
        { kRoundFrame,   "I",                "3"         },
        { kScoreFrame,   "POINTS",           "60"        },
        { kScoreFrame,   "BONUS",            "6"         },
    };



    for (const auto & [frame, variable, value] : kValues)
    {
        SetVariable (frame, variable, value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSample::Rebuild
//
////////////////////////////////////////////////////////////////////////////////

void PascalSample::Rebuild()
{
    std::shared_ptr<PascalView>  view = PascalViewBuilder::Make (m_machine, PascalCodeFiles(), false);
    PascalWatchContext::Peek     peek = [this] (Word address, Byte & outValue) { return TryPeek (address, outValue); };



    PascalViewBuilder::SetNames (PascalCodeFiles(), *m_sources, *view);

    m_view   = view;
    m_locals = PascalWatchRows (PascalWatchContext (*m_view, 0, *m_sources, peek)).GetFrameRows();
    m_tips   = PascalSessionWatches::MakeTips (*m_view, *m_sources, 0, peek);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSample::AddTo
//
////////////////////////////////////////////////////////////////////////////////

void PascalSample::AddTo (DebuggerViewSnapshot & snapshot) const
{
    snapshot.hasPascal        = true;
    snapshot.pascalView       = m_view;
    snapshot.pascalFrame      = 0;
    snapshot.source           = m_source;
    snapshot.cLocals          = m_locals;
    snapshot.isPascalDeclared = true;
    snapshot.pascalTips       = m_tips;

    snapshot.cFrames.clear();
    snapshot.softStack.clear();

    if (!m_view->frames.empty())
    {
        snapshot.source->fileId     = snapshot.source->files.front().id;
        snapshot.source->line       = m_view->frames.front().line;
        snapshot.source->bodyFileId = snapshot.source->fileId;
        snapshot.source->bodyLine   = snapshot.source->line;
        snapshot.source->places     = { { snapshot.source->fileId, snapshot.source->line } };
    }

    if (!m_sources->empty())
    {
        const std::string  & text = m_sources->front()->text;
        size_t               at   = text.find (s_kpszBreakLine);
        int                  line = (at == std::string::npos) ? 0 : 1 + (int) std::count (text.begin(), text.begin() + (ptrdiff_t) at, '\n');



        snapshot.source->breakpointLines = { { snapshot.source->files.front().id, line, 1 } };
    }

    snapshot.source->stepBySource = true;
}
