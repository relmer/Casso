#pragma once

#include "Pch.h"

#include "Debugger/Pascal/PascalMachine.h"
#include "Ui/Debugger/DebuggerViewSnapshot.h"
#include "Ui/Debugger/PascalSampleMemory.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSample
//
//  The Pascal walkthrough's sample: a small program stopped in the middle of a line,
//  two calls down, with its listing. The panes' contents are read from the sample's
//  memory in the same way as from a machine's.
//
////////////////////////////////////////////////////////////////////////////////

class PascalSample
{
public:
    PascalSample();

    void  AddTo (DebuggerViewSnapshot & snapshot) const;

private:
    //  A procedure's frame, with the instruction it is at.
    struct Frame
    {
        int   procedure = 0;
        int   offset    = 0;
        Word  mp        = 0;
        Word  caller    = 0;
        Word  link      = 0;     // the frame of the procedure around it
    };

    void  LoadSegment   ();
    void  PutFrames     ();
    void  PutStack      ();
    void  SetVariables  ();
    void  SetVariable   (size_t frame, const char * variable, const char * value);
    void  LoadListing   ();
    void  Rebuild       ();
    void  PutWord       (Word address, Word value);
    Word  GetJtab       (int procedure) const;
    Word  GetEnter      (int procedure) const;
    int   FindReturn    (int caller, int callee) const;
    Word  GetFrameBytes (int procedure) const;
    bool  TryPeek       (Word address, Byte & outValue) const { return m_memory.TryPeekData (address, outValue); }

    PascalSampleMemory                       m_memory;
    PascalMachine                            m_machine;
    PascalCodeSegment                        m_segment;
    std::vector<Frame>                       m_frames;     // the running procedure first
    std::shared_ptr<const PascalView>        m_view;
    std::shared_ptr<const PascalSourceList>  m_sources;
    DebuggerViewSnapshot::SourceState        m_source;
    std::vector<CWatchRow>                   m_locals;
    std::shared_ptr<const PascalTips>        m_tips;
};
