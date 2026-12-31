#pragma once

#include "Pch.h"

#include "Ui/Debugger/DebuggerViewSnapshot.h"
#include "Ui/Debugger/DebuggerWalkthroughTopics.h"
#include "Ui/Debugger/PascalSample.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughSamples
//
//  Sample programs and a sample profile for a walkthrough's cards, used when
//  no such program is running. A sample is laid over a copy of the machine's
//  snapshot for the panes to draw; nothing is written to the machine. Each
//  sample is built the first time it is needed and reused for every snapshot
//  after that.
//
////////////////////////////////////////////////////////////////////////////////

class WalkthroughSamples
{
public:
    using Snapshot = std::shared_ptr<const DebuggerViewSnapshot>;

    //  The machine's snapshot with the sample over it, or the snapshot itself
    //  where the machine has a program of the user's for the cards to be
    //  about.
    Snapshot  Apply (const Snapshot & machine, DebuggerSample sample);

    //  Whether the sample takes the place of what the snapshot has: always
    //  for the profile, since its cards are about a busy program, and
    //  otherwise only with no program of the sample's kind stopped in the
    //  debugger.
    static bool  IsNeeded (const DebuggerViewSnapshot & machine, DebuggerSample sample);

    static ProfileData                       MakeProfile  ();
    static DebuggerViewSnapshot::BasicState  MakeBasic    ();

private:
    using SourceState = DebuggerViewSnapshot::SourceState;

    void  AddProfile  (DebuggerViewSnapshot & snapshot);
    void  AddBasic    (DebuggerViewSnapshot & snapshot);
    void  AddC        (DebuggerViewSnapshot & snapshot);
    void  AddPascal   (DebuggerViewSnapshot & snapshot);
    void  AddAssembly (DebuggerViewSnapshot & snapshot);

    static SourceState  MakeSource    (const char * name, const std::string & text, const char * stoppedAt, const char * breakpointAt);
    static int          FindLine      (const std::string & text, const std::string & part);
    static void         AddCode       (DebuggerViewSnapshot & snapshot, const SourceState & source);
    static void         AddHeat       (DebuggerViewSnapshot & snapshot);
    static CWatchRow    MakeRow       (const char * path, const char * name, const char * type, const char * value, int depth = 0, bool isExpandable = false);
    static CFrame       MakeFrame     (const char * name, uint32_t pc, int line);
    static uint64_t     GetNodeCycles (size_t node, int frame);
    static void         AddAddresses  (ProfileData & profile);
    static void         AddOpcodes    (ProfileData & profile);

    std::optional<ProfileData>                        m_profile;
    std::optional<ProfileData>                        m_profileByAddress;
    std::optional<DebuggerViewSnapshot::BasicState>   m_basic;
    std::optional<SourceState>                        m_cSource;
    std::optional<SourceState>                        m_assemblySource;
    std::shared_ptr<const CDebugInfo>                 m_cInfo;
    std::shared_ptr<const PascalSample>               m_pascal;
};
