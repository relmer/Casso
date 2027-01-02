#include "Pch.h"

#include "Devices/Disk/Store/BayQuestionPoster.h"
#include "Devices/Disk/Store/BayFileAccess.h"
#include "Devices/Disk/Store/DiskBayTable.h"
#include "Devices/Disk/Store/DiskStoreHooks.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BayQuestionPoster::CanAsk
//
////////////////////////////////////////////////////////////////////////////////

bool BayQuestionPoster::CanAsk (const DiskBay & bay) const
{
    return m_hooks.askSink && !bay.sharedState.GetQuestion().IsBlocking();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayQuestionPoster::TryPost
//
//  A question that AskSink did not put is not open. No answer to it can come.
//
////////////////////////////////////////////////////////////////////////////////

bool BayQuestionPoster::TryPost (DiskBay & bay, BayQuestion question, ChangePrompt & prompt, Unput unput) const
{
    bool  isUp = false;



    question.id       = m_bays.TakeNextQuestionId();
    prompt.questionId = question.id;

    bay.sharedState.GetQuestion() = question;

    isUp = m_hooks.askSink (bay.slot, bay.drive, prompt);

    if (!isUp)
    {
        bay.sharedState.GetQuestion() = BayQuestion();
    }

    if (!isUp && unput == Unput::Notice)
    {
        EhmNotifyUser (prompt.message.c_str());
    }

    return isUp;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayQuestionPoster::TryPostSaveFailure
//
//  A question about a failed save, which another open question can block. The
//  failure isn't found again later, so a notice has its text then.
//
////////////////////////////////////////////////////////////////////////////////

bool BayQuestionPoster::TryPostSaveFailure (DiskBay & bay, BayQuestion question, ChangePrompt & prompt, Unput unput) const
{
    bool  canAsk = CanAsk (bay);
    bool  isUp   = canAsk && TryPost (bay, question, prompt, unput);



    if (!canAsk && unput == Unput::Notice)
    {
        EhmNotifyUser (prompt.message.c_str());
    }

    return isUp;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayQuestionPoster::TryOfferSave
//
//  A disk whose format can't store its writes is saved as WOZ, so the file
//  picker opens on a .woz name.
//
////////////////////////////////////////////////////////////////////////////////

bool BayQuestionPoster::TryOfferSave (DiskBay & bay, SaveFailureCause cause, HRESULT reason, const string & insertPath, Unput unput) const
{
    const BayQuestion  & open     = bay.sharedState.GetQuestion();
    bool                 isUp     = open.IsOpen() && open.isInfobar && (insertPath.empty() || insertPath == open.insertPath);
    BayQuestion          question;
    ChangePrompt         prompt;



    if (!isUp)
    {
        question.kind       = QuestionKind::SaveFailure;
        question.cause      = cause;
        question.isInfobar  = true;
        question.insertPath = insertPath;
        prompt              = ChangePrompt::ComposeUnsaved (bay.path, reason, insertPath);

        if (cause == SaveFailureCause::Unserializable)
        {
            prompt.suggestedSavePath = BayFileAccess::MakeRecoveryPath (bay.path, 0);
        }

        isUp = TryPostSaveFailure (bay, question, prompt, unput);
    }

    return isUp;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayQuestionPoster::CloseOffer
//
////////////////////////////////////////////////////////////////////////////////

void BayQuestionPoster::CloseOffer (DiskBay & bay) const
{
    BayQuestion  & question = bay.sharedState.GetQuestion();



    if (question.IsOpen() && question.isInfobar)
    {
        question = BayQuestion();

        if (m_hooks.questionOverSink)
        {
            m_hooks.questionOverSink (bay.slot, bay.drive);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayQuestionPoster::TryAskVersion
//
//  A save while the question is open writes to the file in the text.
//
////////////////////////////////////////////////////////////////////////////////

bool BayQuestionPoster::TryAskVersion (DiskBay & bay) const
{
    MountedImageState  & state    = bay.sharedState;
    BayQuestion          question;
    ChangePrompt         prompt;
    bool                 isUp     = false;



    if (CanAsk (bay))
    {
        question.kind = QuestionKind::Version;
        prompt        = ChangePrompt::Compose (bay.path, bay.drive, ChangeAction::Ask, state.GetPreservedPath(), state.IsPreservedWritten(), state.GetChangeFound());
        isUp          = TryPost (bay, question, prompt, Unput::Nothing);
    }

    return isUp;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayQuestionPoster::TryAskLostFile
//
////////////////////////////////////////////////////////////////////////////////

bool BayQuestionPoster::TryAskLostFile (DiskBay & bay, ChangeAction loss, bool isCopyStated, Unput unput) const
{
    MountedImageState  & state    = bay.sharedState;
    BayQuestion          question;
    ChangePrompt         prompt;
    bool                 isUp     = false;



    if (CanAsk (bay))
    {
        question.kind = QuestionKind::LostFile;
        question.loss = loss;
        prompt        = ChangePrompt::Compose (bay.path, bay.drive, loss, state.GetPreservedPath(), isCopyStated, state.GetChangeFound());
        isUp          = TryPost (bay, question, prompt, unput);
    }

    return isUp;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayQuestionPoster::TryAskLostFileAgain
//
//  A file that can't be read as a disk isn't gone, and a disk with no guest
//  writes has no changes, so neither gets the text about a lost file.
//
////////////////////////////////////////////////////////////////////////////////

bool BayQuestionPoster::TryAskLostFileAgain (DiskBay & bay, ChangeAction loss, const string & attemptedPath, HRESULT reason) const
{
    bool               isGone   = loss == ChangeAction::Deleted && bay.image != nullptr && bay.image->IsDirty();
    SaveFailureCause   cause    = isGone ? SaveFailureCause::FileLost : SaveFailureCause::OnlyInMemory;
    BayQuestion        question;
    ChangePrompt       prompt   = ChangePrompt::ComposeSaveFailure (bay.path, bay.drive, attemptedPath, reason, cause);



    question.kind = QuestionKind::LostFile;
    question.loss = loss;

    return TryPostSaveFailure (bay, question, prompt, Unput::Notice);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayQuestionPoster::TryAskWhereToSave
//
//  The cause goes in the record, so the question after a second failed save
//  has the same words. A disk whose format cannot store its writes is offered
//  a WOZ copy, so the file picker opens on a .woz name.
//
////////////////////////////////////////////////////////////////////////////////

bool BayQuestionPoster::TryAskWhereToSave (
    DiskBay         &  bay,
    const string    &  attemptedPath,
    HRESULT            reason,
    SaveFailureCause   cause,
    bool               isEjecting,
    Unput              unput) const
{
    BayQuestion   question;
    ChangePrompt  prompt   = ChangePrompt::ComposeSaveFailure (bay.path, bay.drive, attemptedPath, reason, cause);



    question.kind       = QuestionKind::SaveFailure;
    question.cause      = cause;
    question.isEjecting = isEjecting;

    if (cause == SaveFailureCause::Unserializable)
    {
        prompt.suggestedSavePath = BayFileAccess::MakeRecoveryPath (bay.path, 0);
    }

    return TryPostSaveFailure (bay, question, prompt, unput);
}