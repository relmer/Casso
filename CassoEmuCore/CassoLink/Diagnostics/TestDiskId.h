#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiskCheck.h"
#include "CassoLink/Diagnostics/IDiskCheckPrompt.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskId
//
//  The ID a run writes to the disk. The run's first disk check sets it
//  (Choose), and each later write of the run has the same ID:
//
//    - the ID on the disk, when the check read it, so formatting a disk that
//      has an ID writes it again;
//    - the ID of the disk the user picks, for a disk with no ID that reads;
//    - a new ID for a new disk.
//
////////////////////////////////////////////////////////////////////////////////

class TestDiskId
{
public:
    TestDiskId ();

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

private:
    DiskId  m_id       = {};
    bool    m_isChosen = false;
};
