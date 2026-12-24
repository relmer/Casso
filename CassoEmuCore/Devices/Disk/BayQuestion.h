#pragma once

#include "Pch.h"
#include "ChangePrompt.h"





//  What a question to the user is about.
enum class QuestionKind
{
    None,

    //  Another program changed the disk's file. The choice is between its
    //  version and the disk in the drive.
    Version,

    //  The disk's file is gone or can't be read as a disk.
    LostFile,

    //  The disk can't be saved.
    SaveFailure,
};





////////////////////////////////////////////////////////////////////////////////
//
//  BayQuestion
//
//  The one question a bay can have open. BayQuestionPoster opens it, and it is
//  closed by its answer, a mount and an eject.
//
//  An answer applies only to the question with its id. The dialog runs on
//  another thread, so an answer can arrive after its question has ended and
//  another one is open for the same drive.
//
////////////////////////////////////////////////////////////////////////////////

struct BayQuestion
{
    //  Zero with no question open. A store uses each id once.
    uint64_t          id         = 0;

    QuestionKind      kind       = QuestionKind::None;

    //  For LostFile, whether the file is gone (Deleted) or can't be read
    //  (Unusable).
    ChangeAction      loss       = ChangeAction::Ignore;

    //  For SaveFailure, why the save failed.
    SaveFailureCause  cause      = SaveFailureCause::ExternalChange;

    //  The answer finishes an eject. True until the eject is over, so an eject
    //  requested while the answer is applied waits for it too.
    bool              isEjecting = false;

    //  The question is in an infobar, which blocks nothing: the disk's saves
    //  and its file's changes are handled as with no question open, and a
    //  dialog about the same disk replaces it.
    bool              isInfobar  = false;

    //  For an infobar, the file whose insert was declined. "Discard changes"
    //  inserts it.
    string            insertPath;

    bool  IsOpen     () const { return id != 0; }
    bool  IsBlocking () const { return IsOpen() && !isInfobar; }
    void  Close      ()       { id = 0; kind = QuestionKind::None; }
};