#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiagnosticCatalogModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteQueue
//
//  The drives of one computer that "Test all drives" runs the full suite on,
//  one after another. A drive is in the list when its kind has tests and the
//  computer detected it, and the computer is connected. A prompt before each drive
//  has the user put in a scratch disk, and the queue ends when the user declines
//  or stops a suite.
//
////////////////////////////////////////////////////////////////////////////////

class DriveSuiteQueue
{
public:
    //  The ids of the computer's drives to test, in catalog order; empty
    //  for a computer that is not connected.
    static std::vector<std::string>  ListDrives (const DiagnosticCatalogData & catalog, const std::string & computerId, bool isConnected);

    //  The text of the prompt before a drive: the drive's label and its place
    //  in the list.
    static std::wstring  GetPromptText (const std::wstring & label, size_t index, size_t count);

    void  Start (std::vector<std::string> driveIds);
    void  Clear ();

    bool  IsActive () const { return m_index < m_driveIds.size(); }

    //  The drive to test now, empty when the queue has ended.
    std::string  GetCurrentId () const;

    //  Moves to the next drive. Returns true when there is one.
    bool  Advance ();

    size_t  GetIndex () const { return m_index; }
    size_t  GetCount () const { return m_driveIds.size(); }

private:
    std::vector<std::string>  m_driveIds;
    size_t                    m_index = 0;
};
