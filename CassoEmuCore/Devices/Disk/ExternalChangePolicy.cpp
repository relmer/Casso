#include "Pch.h"

#include "ExternalChangePolicy.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangePolicy::IsFileLost
//
//  Whether the file behind the disk can no longer be used, however it got that
//  way. The two cases say different things and then do the same thing.
//
////////////////////////////////////////////////////////////////////////////////

bool ExternalChangePolicy::IsFileLost (ChangeAction action)
{
    return action == ChangeAction::Unusable
        || action == ChangeAction::Deleted;
}
