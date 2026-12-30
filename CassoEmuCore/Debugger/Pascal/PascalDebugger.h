#pragma once

#include "Pch.h"

#include "Debugger/Pascal/PascalCodeFiles.h"
#include "Debugger/Pascal/PascalSources.h"
#include "Debugger/Pascal/PascalStopMonitor.h"
#include "Debugger/Pascal/PascalTargetMemory.h"
#include "Debugger/Pascal/PascalView.h"

class  BreakpointTable;
class  IDebugTarget;
struct PascalBreakSpec;
struct PascalStopReport;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger
//
//  A debug session's Pascal side: the p-machine in the target, its
//  breakpoints and steps, the code files on the mounted disks, the listings
//  that were loaded, and the view of a stop that the panes and commands read.
//
////////////////////////////////////////////////////////////////////////////////

class PascalDebugger
{
public:
    PascalDebugger (IDebugTarget & target, BreakpointTable & table);

    //  Finds the interpreter, and with one reads the disks again if they
    //  changed. False with none.
    bool                               Refresh         ();

    //  After a reset, or for another machine.
    void                               OnReset         ();

    PascalMachine                    & GetMachine      () { return m_monitor.GetMachine(); }
    PascalStopMonitor                & GetMonitor      () { return m_monitor; }
    const PascalCodeFiles            & GetCodeFiles    () const { return m_files; }

    //  Everything at a stop, or null with no interpreter.
    std::shared_ptr<const PascalView>  MakeView        ();

    //  The Pascal position of a stop. Absent with no interpreter.
    std::optional<PascalStopReport>    MakeReport      ();

    //  The segment's name from its code file, or `segment <n>`.
    std::string                        GetSegmentName  (int number, const std::string & hash) const;

    //  The procedure's identifier from its source, or `procedure <n>`.
    std::string                        GetProcedureName (const PascalPosition & position) const;

    //  Loads a listing and looks for its program on the mounted disks and in
    //  memory. Its path is UTF-8, or VOLUME:FILE.
    HRESULT                            LoadListing     (const std::string & path, const std::string & text, std::string & outError);
    void                               UnloadListing   (const std::string & path);
    const PascalSources              & GetSources      () const { return m_sources; }

    //  Puts a line breakpoint on the first line at or after it that has code.
    //  With its listing's program not found yet, it waits. False with outError
    //  when the file or the line does not exist.
    bool                               TryResolveLine  (PascalBreakSpec & ioSpec, std::string & outError) const;

    //  The number of a segment by its name, in memory first and then on the
    //  mounted disks, with its hash. False for a name nothing has.
    bool                               TryFindSegment  (const std::string & name, int & outNumber, std::string & outHash);

    //  The hash of a segment by its number, in memory first and then on the
    //  mounted disks when only one file has that number. Empty for neither.
    std::string                        FindHash        (int number);

    //  A segment's code by its number and hash: in memory, or on a mounted
    //  disk. An empty hash is any segment with the number. Null for neither.
    std::shared_ptr<const PascalCodeSegment>  FindCode (int number, const std::string & hash);

    //  True once after a boot, for an interpreter Casso can't read.
    bool                               TakeUnrecognized ();

    //  The step a replay of history ends at, set before a step back.
    struct BackStep
    {
        PascalStepKind  kind = PascalStepKind::Into;
        Word            mp   = 0;

        std::optional<PascalStepLine>  line;     // absent for a step by p-code instruction
    };

    void                               SetBackStep     (std::optional<BackStep> step) { m_backStep = step; }
    const std::optional<BackStep>    & GetBackStep     () const                       { return m_backStep; }

private:
    void  FillFrames   (PascalView & ioView);
    void  FillSegments (PascalView & ioView);
    void  FillData     (PascalView & ioView);
    void  MatchSources (bool isRunning);
    void  FillLine     (const PascalPosition & position, std::string & outFile, int & outLine) const;

    IDebugTarget             & m_target;
    BreakpointTable          & m_table;
    PascalTargetMemory         m_memory;
    PascalStopMonitor          m_monitor;
    PascalCodeFiles            m_files;
    PascalSources              m_sources;
    std::string                m_matchedKey;      // the files and segments the listings were last compared with
    std::optional<BackStep>    m_backStep;
    bool                       m_isUnrecognizedTaken = false;
};
