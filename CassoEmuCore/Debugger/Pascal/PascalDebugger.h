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
//  breakpoints and steps, the code files and listings on the mounted disks, the
//  listings that were loaded, and the view of a stop that the panes and commands read.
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

    //  A procedure in the Profiler: its identifier, or its segment and number.
    std::string                        GetProfileName  (const PascalPosition & position) const;

    //  Whether the Profiler's routines are the Pascal procedures of a Pascal
    //  program, and not the 6502's.
    bool                               IsProfileByProcedure  () const        { return m_isProfileByProcedure; }
    void                               SetProfileByProcedure (bool isByProcedure) { m_isProfileByProcedure = isByProcedure; }

    //  Loads a listing and looks for its program on the mounted disks and in
    //  memory. Its path is UTF-8, or VOLUME:FILE.
    HRESULT                            LoadListing     (const std::string & path, const std::string & text, std::string & outError);
    void                               UnloadListing   (const std::string & path);

    //  The Pascal made from the code file with the segment, or null when no
    //  mounted disk has it. The first call for a file makes the Pascal.
    std::shared_ptr<const PascalSource>  Decompile     (int segment, const std::string & hash);

    //  The same for a file by its path, VOLUME:FILE, or its last part.
    std::shared_ptr<const PascalSource>    Decompile  (const std::string & path);
    const PascalSources                  & GetSources () const { return m_sources; }

    //  The infobar's text about the listing of the program that is running.
    std::string                            GetNotice  () const { return m_sources.GetNotice (m_running); }

    //  The user's labels. A label is for the code file of the segment, and a
    //  target is found in the procedure of the frame, or, with a code file's path and
    //  a slash before it, in that file. outLabel has the label it has now, if any.
    //  False with outError when there is no such thing.
    const PascalUserLabels           & GetLabels       () const { return m_labels; }
    void                               SetLabels       (PascalUserLabels::Map labels);
    bool                               TryFindLabel    (std::string_view target, size_t frame, std::string & outCodeHash, UserLabel & outLabel, std::string & outError);
    bool                               TryAddLabel     (const std::string & codeHash, const UserLabel & label, std::string & outError);
    bool                               RemoveLabel     (const std::string & codeHash, const UserLabel & label);

    //  Puts a line breakpoint on the first line at or after it that has code.
    //  With its listing's program not found yet, it waits. False with outError
    //  when the file or the line does not exist.
    bool                               TryResolveLine  (PascalBreakSpec & ioSpec, std::string & outError) const;

    //  Finds the procedure that declares the variable of a change breakpoint:
    //  by the scope rules from a frame of the call stack, or with no program
    //  stopped, the program whose listing declares it. False with outError for
    //  an expression that has no variable there.
    bool                               TryResolveChange (PascalBreakSpec & ioSpec, size_t frame, std::string & outError);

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
    std::string                          FindIdentifier  (const PascalPosition & position) const;
    void                                 FillFrames      (PascalView & ioView);
    void                                 FillSegments    (PascalView & ioView);
    void                                 FillData        (PascalView & ioView);
    void                                 UpdateDisks     ();
    void                                 OnSegmentLoaded ();
    void                                 MatchSources    (bool isRunning);
    std::shared_ptr<const PascalSource>  Decompile       (const PascalCodeImage & file);
    void                                 AddSource       (const PascalPosition & position, bool isRunning);
    void                                 UpdateLabels    (const std::string & codeHash);
    static bool                          TryPlaceChange  (const PascalSource & source, int scope, std::span<const std::string> identifiers, PascalBreakSpec & ioSpec);
    bool                                 TryPlaceWaiting (PascalBreakSpec & ioSpec) const;
    void                                 FillLine        (const PascalPosition & position, std::string & outFile, int & outLine) const;

    IDebugTarget             & m_target;
    BreakpointTable          & m_table;
    PascalTargetMemory         m_memory;
    PascalStopMonitor          m_monitor;
    PascalCodeFiles            m_files;
    PascalSources              m_sources;
    PascalUserLabels           m_labels;
    std::string                m_matchedKey;      // the files and segments the listings were last compared with
    std::optional<uint64_t>    m_disksStamp;
    std::set<std::string>      m_running;         // the hashes of the segments on the call stack at the last view
    std::optional<BackStep>    m_backStep;
    bool                       m_isUnrecognizedTaken  = false;
    bool                       m_isProfileByProcedure = true;
};
