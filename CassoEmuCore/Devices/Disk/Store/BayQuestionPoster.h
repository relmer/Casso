#pragma once

#include "Pch.h"
#include "Devices/Disk/BayQuestion.h"

class  DiskBayTable;
struct DiskBay;
struct DiskStoreHooks;





////////////////////////////////////////////////////////////////////////////////
//
//  BayQuestionPoster
//
//  Puts every question the store has for the user, one at a time for a bay.
//  Each call opens the bay's BayQuestion with a new id and passes the id to
//  AskSink in the prompt, and the answer comes back with it.
//
//  Each call returns whether the question is up. It isn't when nothing can put
//  a question, or the bay has one open already.
//
////////////////////////////////////////////////////////////////////////////////

class BayQuestionPoster
{
public:

    //  What to do about a question that isn't up: AskSink could not put it, or
    //  the bay has another one open.
    enum class Unput
    {
        Nothing,

        //  Its text goes in a notice.
        Notice,
    };

    BayQuestionPoster (DiskBayTable & bays, const DiskStoreHooks & hooks) :
        m_bays  (bays),
        m_hooks (hooks)
    {
    }

    //  Which version of the disk to use. The bay has the path of the copy by
    //  now, because it is in the text.
    bool  TryAskVersion       (DiskBay & bay) const;

    //  What to do with a disk whose file is gone (Deleted) or can't be read
    //  (Unusable). `isCopyStated` puts the bay's copy in the text.
    bool  TryAskLostFile      (DiskBay & bay, ChangeAction loss, bool isCopyStated, Unput unput = Unput::Nothing) const;

    //  The same question after the save for its answer failed. When it isn't
    //  up, its text goes in a notice.
    bool  TryAskLostFileAgain (DiskBay & bay, ChangeAction loss, const string & attemptedPath, HRESULT reason) const;

    //  Where to save a disk that can't be saved. `attemptedPath` is the file
    //  that could not be written.
    bool  TryAskWhereToSave   (DiskBay         &  bay,
                               const string    &  attemptedPath,
                               HRESULT            reason,
                               SaveFailureCause   cause,
                               bool               isEjecting,
                               Unput              unput = Unput::Nothing) const;

    //  The infobar about a disk that couldn't be saved and stays in the drive.
    //  `insertPath` is the file whose insert was declined for it, or empty. It
    //  is up already when the bay has one with the same answers.
    bool  TryOfferSave        (DiskBay         &  bay,
                               SaveFailureCause   cause,
                               HRESULT            reason,
                               const string    &  insertPath,
                               Unput              unput = Unput::Nothing) const;

    //  Closes the bay's infobar, if it has one, once its disk is saved or out
    //  of the drive.
    void  CloseOffer          (DiskBay & bay) const;

    bool  CanAsk              (const DiskBay & bay) const;

private:

    bool  TryPost             (DiskBay & bay, BayQuestion question, ChangePrompt & prompt, Unput unput) const;
    bool  TryPostSaveFailure  (DiskBay & bay, BayQuestion question, ChangePrompt & prompt, Unput unput) const;

    DiskBayTable          & m_bays;
    const DiskStoreHooks  & m_hooks;
};