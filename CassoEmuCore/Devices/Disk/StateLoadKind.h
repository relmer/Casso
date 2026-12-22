#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  StateLoadKind
//
//  What loads a machine state. It selects what happens to a disk whose image
//  file was changed after the save, when the state has no writes the file
//  lacks: a state file loaded by the user puts up the question any outside
//  change gets, and the resume of an automatic state mounts the changed file.
//
////////////////////////////////////////////////////////////////////////////////

enum class StateLoadKind
{
    LoadedByUser,
    AutomaticResume,
};
