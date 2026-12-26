#pragma once

#include "Pch.h"





//  How a flush failure can be put to the user, which differs by what is
//  still standing when it happens.
//
//  THE DISCRIMINATOR IS NOT WHICH FUNCTION FLUSHED. What matters is
//  whether there is a bay still holding the disk, a pump still running,
//  and a thread that can raise a file dialog -- and the moments below
//  have different answers to those.
enum class FlushMoment
{
    //  The machine is running, the bay stays, and a person asked for the
    //  save of one bay: an explicit flush, a write-protect change. The
    //  question goes to the shell and is answered later, and nothing is
    //  lost while it stands.
    Running,

    //  The machine is running, the bay stays, and nobody asked: every bay
    //  is saved at a spindown or a soft reset. The question goes the same way
    //  as at Running.
    Background,

    //  As Background, for every bay before reverse execution takes the machine
    //  behind live. There is no question, because an answer behind live would
    //  discard the newest writes. A failure is a notice, once per mount, and
    //  the disk's next save at live puts the question.
    GoingBehindLive,

    //  As Background, for every bay before a machine switch or a state load
    //  replaces the disks. A disk that is only in memory is saved here too.
    ReplacingAll,

    //  As ReplacingAll, with the disks in a state that is already saved. A
    //  disk that is only in memory has no copy written, no question and no
    //  notice. Any other disk's failure is a notice, since the machine that a
    //  question is about is replaced before the answer.
    ReplacingInState,

    //  The save before a mount over the bay. Only a first recovery copy is
    //  reported; a save after which writes are in no file declines the
    //  mount, and the mount's text reports it.
    Replacing,

    //  The disk is coming out. The question goes the same way, but the
    //  eject waits for it: emptying the bay is what would destroy a disk
    //  whose copy could not be written, so it does not happen until the
    //  user has said which way they want it.
    Ejecting,

    //  The process is on its way out. There is no pump left to deliver a
    //  posted question and no CPU thread to act on the answer -- but this
    //  runs on the UI thread with its apartment still up, so a blocking
    //  file dialog still works. That is the one route left, and asking
    //  through it is synchronous.
    ShuttingDown,

    //  Before an eject for a debugger client. There is no question, and the
    //  caller reports a failure, with the disk in its drive.
    EjectingForClient,

    //  Casso is closing for a debugger client, so there is no question and no
    //  notice: the caller has the results. The first saves a disk whose
    //  file can't be written to a new file. The second writes only to the
    //  disk's file.
    ClosingWithCopies,
    ClosingInPlace,
};
