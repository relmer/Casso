#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoLink/Diagnostics/ReadTestData.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFinding
//
//  What the reads of one side of a disk, in one drive or more, mean together.
//
////////////////////////////////////////////////////////////////////////////////

enum class DiskFinding : Byte
{
    None,            // no read that completed
    Clean,           // no errors in any drive
    Errors,          // errors in the one drive that read it
    Disk,            // errors in the same places in two drives
    Drive,           // errors in one drive only
    Protected,       // tracks with no standard data in two drives
    Undetermined
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRead
//
////////////////////////////////////////////////////////////////////////////////

struct DiskRead
{
    std::string   driveId;
    std::string   runId;
    std::string   timestamp;
    ReadTestData  data;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskWrite
//
//  A completed test that wrote on the disk.
//
////////////////////////////////////////////////////////////////////////////////

struct DiskWrite
{
    std::string   driveId;
    std::string   runId;
    std::string   timestamp;
    std::wstring  text;
    DriveHealth   health = DriveHealth::Untested;    // the disk's: a drive fault doesn't count
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskHistory
//
//  The tests of one side of a disk in every drive, or in some of them: each
//  drive's latest read, the tests that wrote on it, and what the reads mean
//  together. A read from before the latest write is left out, since the data it
//  read isn't on the disk any more.
//
////////////////////////////////////////////////////////////////////////////////

class DiskHistory
{
public:
    using DriveSet = std::set<std::string>;

    //  `drives` is null for every drive.
    static DiskHistory  Build (const DriveRunsByDrive & runs, const std::string & diskId, const DriveSet * drives = nullptr);

    //  One for each drive, newest first. A drive's latest read that completed
    //  comes before one that didn't.
    const std::vector<DiskRead>   & GetReads  () const { return m_reads; }

    //  Newest first.
    const std::vector<DiskWrite>  & GetWrites () const { return m_writes; }

    DiskFinding           GetFinding      () const { return m_finding; }
    const std::string   & GetSuspectDrive () const { return m_suspectDrive; }
    const std::string   & GetNewest       () const { return m_newest; }
    const std::wstring  & GetNewestText   () const { return m_newestText; }
    bool                  HasOlderReads   () const { return m_hasOlderReads; }
    DriveHealth           GetHealth       () const;

    //  The errors of a read that another drive's read has too, by sector, for
    //  the picture's outlines.
    std::vector<Byte>  GetCommonErrors (size_t read) const;

private:
    void  AddRun  (const DiagnosticRun & run, const std::string & driveId, bool isShown);
    void  AddRead (const DiskRead & read);
    void  Judge   ();

    static DriveHealth  GetWriteHealth (const DiagnosticRun & run);

    std::vector<DiskRead>   m_reads;
    std::vector<DiskWrite>  m_writes;
    std::string             m_lastWrite;
    std::string             m_newest;
    std::wstring            m_newestText;
    std::string             m_suspectDrive;
    DiskFinding             m_finding       = DiskFinding::None;
    bool                    m_hasOlderReads = false;
};
