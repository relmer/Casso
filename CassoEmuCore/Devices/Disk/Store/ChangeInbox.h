#pragma once

#include "Pch.h"

#include "../CassoCore/ExternalChangeIntent.h"

class DiskBayTable;





////////////////////////////////////////////////////////////////////////////////
//
//  ChangeInbox
//
//  The changes to image files noted from any thread, until the thread with the
//  store's token moves them into the bays. The change monitor does that before
//  each pass, and a save does it when the disk's file has changed, so the
//  intent stated with the change applies whichever of the two is first.
//
////////////////////////////////////////////////////////////////////////////////

class ChangeInbox
{
public:

    //  Called from any thread.
    void  Note  (const string & path, int64_t atMs, ExternalChangeIntent intent, bool isFromCassoExplorer);

    //  Called on the thread with the store's token.
    void  Drain (DiskBayTable & bays);

private:

    struct NotedChange
    {
        int64_t               atMs                = 0;
        ExternalChangeIntent  intent              = ExternalChangeIntent::Unstated;
        bool                  isFromCassoExplorer = false;
    };

    //  Keyed by path, with only the latest change to each, so the inbox is
    //  bounded by the distinct paths noted. The mutex guards m_noted alone.
    std::mutex                     m_mutex;
    std::map<string, NotedChange>  m_noted;

    //  m_noted is swapped into this for a drain and cleared after it, so an
    //  idle drain allocates nothing.
    std::map<string, NotedChange>  m_drained;
};
