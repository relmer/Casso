#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiskCheck.h"
#include "CassoLink/Diagnostics/IDiskCheckPrompt.h"





////////////////////////////////////////////////////////////////////////////////
//
//  KnownDisk
//
//  A disk of the catalog: its ID as 32 hex digits, empty for no disk, and
//  its label. isByName is true for a disk whose ID isn't on it yet.
//
////////////////////////////////////////////////////////////////////////////////

struct KnownDisk
{
    std::string  id;
    std::string  label;
    bool         isByName = false;
};



//  The last disk of the drive with a number on a link, for a page that starts
//  a test.
using LastDiskFn = std::function<KnownDisk (const std::string & link, int driveNumber)>;





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskId
//
//  The ID a run writes to the disk. The run's first disk check sets it
//  (Choose), and each later write of the run has the same ID:
//
//    - the ID on the disk, when the check read it, so formatting a disk that
//      has an ID writes it again;
//    - the last disk's ID, when the user picks "Same disk";
//    - a new ID for any other disk.
//
//  The prompt is only for a drive that has a last disk, and for a disk whose
//  ID sector can't be read and whose format isn't recognized. A disk with
//  another program's format doesn't have an ID. When the last disk is one the
//  user picked by its label, the prompt is for any disk with no ID.
//
////////////////////////////////////////////////////////////////////////////////

class TestDiskId
{
public:
    explicit TestDiskId (const KnownDisk & lastDisk = {});

    //  Sets the ID from the disk check's result, and writes it to
    //  `ioRequest`, a request of `command`, when that is a format and
    //  verify's. Returns false when the user cancels the prompt.
    bool  Choose (const DiskCheckResult & result, Byte command, std::vector<Byte> & ioRequest, IDiskCheckPrompt & prompt, const IDiskCheckPrompt::KeepWaitingFn & keepWaiting);

    const DiskId & Get      () const { return m_id; }
    bool           IsChosen () const { return m_isChosen; }

    //  The ID as 32 hex digits, or empty before a check sets it.
    std::string  GetText () const;

    static DiskId       Make      ();
    static std::string  ToText    (const DiskId & id);
    static bool         TryParse  (const std::string & text, DiskId & outId);

    //  The text of the prompt, with the last disk's label.
    static std::string  GetPromptText (const std::string & label);

private:
    bool  IsPromptNeeded (const DiskCheckResult & result) const;

    KnownDisk  m_lastDisk;
    DiskId     m_id       = {};
    bool       m_isChosen = false;
};
