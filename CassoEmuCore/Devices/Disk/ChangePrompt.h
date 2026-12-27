#pragma once

#include "Pch.h"
#include "ExternalChangePolicy.h"
#include "OnlyInMemoryText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PromptAnswer
//
//  One thing the user may choose when asked about a change.
//
//  THE LABEL AND THE OUTCOME TRAVEL TOGETHER, so a shell cannot draw a button
//  that means something other than what the core will do when it is pressed.
//
////////////////////////////////////////////////////////////////////////////////

struct PromptAnswer
{
    std::wstring  label;
    ChangeAction  action = ChangeAction::Ignore;
};





////////////////////////////////////////////////////////////////////////////////
//
//  SaveFailureCause
//
//  Why a copy was being written when the write failed.
//
//  THE TWO READ NOTHING ALIKE and used to share one message. A file that was
//  deleted was reported with "another program modified it", which is not what
//  happened and sends the reader looking for a program that does not exist.
//
////////////////////////////////////////////////////////////////////////////////

enum class SaveFailureCause
{
    //  Something else rewrote the file while it was in a drive.
    ExternalChange,

    //  The file is gone, or is no longer readable as a disk.
    FileLost,

    //  The same as ExternalChange, found as the disk was coming out of the
    //  drive.
    //
    //  IT NEEDS ITS OWN ANSWERS. Everywhere else the disk stays in the drive
    //  and dismissing costs nothing, because a later flush can try again.
    //  Here the bay is about to be emptied, so declining is the end of that
    //  disk -- and the offer has to say so rather than reading as "not now".
    Ejecting,

    //  The disk's file could not be written, found as the disk was coming out
    //  of the drive.
    Unwritable,

    //  The disk's format cannot store its writes, and the WOZ copy of them
    //  could not be written either, found as the disk was coming out of the
    //  drive.
    Unserializable,

    //  The disk is only in memory and couldn't be saved to a new file, before
    //  an insert, a machine switch or a state load, or as the disk was coming
    //  out of the drive.
    OnlyInMemory,
    OnlyInMemoryEjecting,
};





////////////////////////////////////////////////////////////////////////////////
//
//  ChangeAuthor
//
//  Who rewrote a mounted file, as far as this emulator can tell.
//
//  ONLY THE INTENT CHANNEL CAN SAY, and only CassoCli sends on it. A directory
//  watch reports that a file changed and cannot report who changed it, so a
//  change that arrived without a stated intent came from a program this store
//  has no way to identify.
//
//  AN ENUM RATHER THAN A BOOL because it sits beside two other flags on the
//  same call. Naming the author at the call site is what stops a reader, and a
//  caller, from taking one of the three for another.
//
////////////////////////////////////////////////////////////////////////////////

enum class ChangeAuthor
{
    //  The write stated what it was for, over the channel nothing else sends
    //  on: from the command line, or from Casso Explorer.
    CassoCli,
    CassoExplorer,

    //  Anything else. The watcher saw the file change and that is all it saw.
    AnotherProgram,
};





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt
//
//  What the user is told about a changed image, and the answers it accepts.
//
//  COMPOSED IN CORE, DRAWN IN THE SHELL. Which question is put, what it says,
//  which answers exist and what each one means are all decisions, and a
//  decision that lives in an executable is a decision no test can reach. The
//  shell receives a title, a message and a list of labeled answers, and its
//  entire job is to put them on the screen and report which was chosen.
//
//  IT IS A SEPARATE JOB FROM DECIDING. ExternalChangePolicy settles what should
//  happen; this settles what to tell the user about it. Folding the wording
//  into the policy would give the pure decision table a dependency on
//  presentation, and there is more than one thing to tell them here.
//
//  EVERY MESSAGE CARRIES THE FILE AND THE DRIVE. A user with two disks mounted
//  cannot act on a message that gives neither, and making both parameters of
//  composition is what stops a caller from producing one that omits them.
//
//  A TITLE IS A CONDITION, NOT AN INSTANCE. "Disk modified outside Casso", not
//  "work.dsk modified outside Casso". The specifics belong in the body, where
//  there is room for them, and a title that repeats the first line of the body
//  word for word is a wasted line.
//
////////////////////////////////////////////////////////////////////////////////

struct ChangePrompt
{
    std::wstring               title;
    std::wstring               message;
    std::vector<PromptAnswer>  answers;

    //  Whether this one closes itself after a while.
    //
    //  ONLY THE RELOAD NOTICE DOES, because it is the only one confirming
    //  something the user asked for -- with a switch on the write, or by
    //  answering the question -- and making them dismiss it charges them twice
    //  for the same decision. The notices about a copy being written, or
    //  failing to be, report something they did NOT ask for and stand until
    //  read.
    bool                       selfDismisses = false;

    //  Which answer the default button and the close box both take.
    //
    //  DISMISSING A QUESTION MUST NOT COST THE USER ANYTHING, and which answer
    //  that is depends on the question. It was the last one everywhere, on the
    //  reasoning that the last one changes nothing -- true for a question
    //  about a file that is still there, and exactly wrong for a question
    //  about one that is gone: the last answer there is Discard, and the disk
    //  it discards exists in memory and nowhere else. Enter, or the close box,
    //  threw it away.
    //
    //  EVERY COMPOSER SETS IT, so a new prompt has to decide which of its
    //  answers is safe rather than inherit a rule written for a different one.
    size_t                     safeAnswer = 0;

    // The image file the prompt was composed from. The answer to a question,
    // after its modal, uses this, not the bay's path, which may have moved by
    // then.
    std::string                imagePath;

    //  The file a Save as answer's picker opens on, or empty for the image's
    //  file. A disk whose format cannot store its writes is saved as WOZ, so
    //  its question offers a .woz name.
    std::string                suggestedSavePath;

    //  For a question about a changed or lost file: when the change was found.
    ChangeFound                found = ChangeFound::WhileRunning;

    //  For a question: its BayQuestion's id, which its answer is returned with.
    uint64_t                   questionId = 0;

    //  Whether the question goes in an infobar, with its Ignore answer as the
    //  close box, and not in a dialog.
    bool                       isInfobar  = false;

    //  For a report about a disk's new file: the text once the drive is on
    //  another file. With no text, the report closes then.
    std::wstring               movedNotice;

    //  Whether there is anything to show at all. An action that needs no answer
    //  composes an empty prompt rather than a blank dialog.
    bool  IsAsked () const { return !answers.empty(); }



    //  The question put when something else changed a mounted file and nothing
    //  stated what the change was for.
    //
    //  `drive` IS THE STORE'S ZERO-BASED INDEX and is written out as the
    //  one-based number on the machine, because that is the number printed on
    //  the drive and shown on the widget.
    //
    //  `copyPath` IS WHERE THE VERSION IN THE DRIVE GOES IF IT IS KEPT, and
    //  `copyAlreadyWritten` says whether it is there yet. A conflict writes it
    //  before asking anything, so the two cases differ by one tense: "it will
    //  be saved as" against "your disk was saved as".
    //
    //  IT IS PUT AS A SAVE, never as a rename: the store writes a new file, and
    //  the changed file stays where it is under the name it has. Telling them their writes "hadn't been saved yet" describes a write
    //  cache they have no view of and reads as though work had been at risk.
    static ChangePrompt  Compose (const std::string & imagePath, int drive,
                                  ChangeAction action,
                                  const std::string & copyPath   = std::string(),
                                  bool copyAlreadyWritten        = false,
                                  ChangeFound found              = ChangeFound::WhileRunning);

    //  The question itself, which Compose uses for a 5.25-inch disk and the
    //  shell for a hard disk or 3.5-inch disk. `copyFile` is the new file the
    //  disk has been saved to, or will be, and is empty when that file isn't
    //  known yet. `file` and `copyFile` have no folder, and `drive` is the
    //  drive's title. Using a hard disk's changed file restarts the machine.
    static ChangePrompt  ComposeQuestion (const std::wstring & file, const std::wstring & drive,
                                          bool isHardDisk,
                                          const std::wstring & copyFile, bool isCopyWritten,
                                          ChangeFound found);

    //  The error for a disk that stays in its drive since it has changes that
    //  can be saved nowhere.
    static std::wstring  FormatNotChanged (const std::string & path);

    //  The notices about a disk whose changes couldn't be saved: after a
    //  flush, and after an eject that left it in its drive.
    static std::wstring  FormatUnsaved    (const std::string & path);
    static std::wstring  FormatNotEjected (const std::string & path);

    //  The notice about a file picked at exit that couldn't be written.
    static std::wstring  FormatNotSaved   (const std::filesystem::path & path);

    //  Adds the risk to the question about a disk that couldn't be read whole
    //  before the change: the current version can have some of the changed
    //  file's blocks.
    void  AddMixedWarning ();

    //  The notice shown once contents were reloaded, whether the write said
    //  what it was for or the user answered the question above.
    //
    //  IT ATTRIBUTES THE WRITE ONLY WHEN `author` SAYS SO. It used to name
    //  CassoCli unconditionally, on the belief that no other route reached it;
    //  answering the question does reach it, so a change by any program at all
    //  was reported as CassoCli's, and the insertion the user had just asked
    //  for was reported as something the writer did.
    //
    //  `machineName` IS THE MACHINE AS THE USER KNOWS IT -- "Apple //e" --
    //  because "the Apple" is not what is in front of them.
    //
    //  `copyAlreadyWritten` CARRIES THE SAME MEANING IT DOES ABOVE, and is here
    //  for the same reason: a path is where a copy would go, never evidence
    //  that one is there. A bay reserves the name when the question is put and
    //  keeps holding it when a write fails, so reading a non-empty `copyPath`
    //  as a save reported files that were never created.
    static ChangePrompt  ComposeReloadReport (const std::string & imagePath, int drive,
                                              bool machineRebooted,
                                              const std::string & machineName,
                                              ChangeAuthor author,
                                              const std::string & copyPath   = std::string(),
                                              bool copyAlreadyWritten        = false);

    //  The notice shown when a flush found the file changed underneath it and
    //  moved the guest's version to a separate file. `isRemounted` is whether
    //  the drive has the copy afterward, rather than no disk. The text for a
    //  disk whose file is gone, by `memory`, has no other program in it.
    static ChangePrompt  ComposeConflictReport (const std::string & imagePath, int drive,
                                                const std::string & copyPath,
                                                bool isRemounted  = true,
                                                MemoryOnly memory = MemoryOnly::No);

    //  The notice when the save before an insert of another file finds the
    //  disk's file changed by another program: the guest's version is written
    //  to a new file, and then the new disk is inserted.
    static ChangePrompt  ComposeReplacedReport (const std::string & imagePath, int drive,
                                                const std::string & copyPath,
                                                const std::string & insertedPath,
                                                MemoryOnly memory = MemoryOnly::No);

    //  The notice for a disk whose writes its file can't take, since the file
    //  is read-only, after the disk moved to a new file.
    static ChangePrompt  ComposeReadOnlyReport (const std::string & imagePath, int drive,
                                                const std::string & copyPath);

    //  The notice for a disk that moved to a new file, since its file has
    //  writes from later in the machine's history, and its text without the
    //  drive.
    static ChangePrompt  ComposeNewerFileReport (const std::string & imagePath, int drive,
                                                 const std::string & copyPath, bool isHistoryCut = true);
    static std::wstring  FormatNewerFile        (const std::string & path, const std::string & copyPath, bool isHistoryCut = true);
    static std::wstring  FormatNewerInMemory    (const std::string & path, bool isHistoryCut);

    //  The failure shown when a copy could not be written.
    //
    //  IT CARRIES THE PATH IT TRIED AND WHAT THE SYSTEM SAID, and offers
    //  somewhere else to put the file. A message that only advises freeing
    //  space leaves the user to find the folder and guess the reason.
    static ChangePrompt  ComposeSaveFailure (const std::string & imagePath, int drive,
                                             const std::string & attemptedPath,
                                             HRESULT             reason,
                                             SaveFailureCause    cause);

    //  ComposeSaveFailure for an eject whose save to the disk's file failed.
    //  The message for `Unwritable` contains the file whose write failed, and
    //  for `Unserializable` the WOZ copy whose write failed. The eject waits
    //  for the answer.
    static ChangePrompt  ComposeEjectSaveFailure (const std::string & imagePath, int drive,
                                                  const std::string & attemptedPath,
                                                  HRESULT             reason,
                                                  SaveFailureCause    cause);

    //  The infobar for a disk that is in the drive with changes that couldn't
    //  be saved. `insertPath` is the file whose insert was declined for it, or
    //  empty.
    static ChangePrompt  ComposeUnsaved          (const std::string & imagePath, HRESULT reason,
                                                  const std::string & insertPath);

    //  What is shown when the file behind a mounted disk has gone or can no
    //  longer be read, with the offer to write out what is still in memory.
    //
    //  THE OFFER DOES NOT DEPEND ON THE GUEST HAVING WRITTEN. With the file
    //  gone, what the emulator holds may be the only copy of that disk either
    //  way.
    static ChangePrompt  ComposeLostFile (const std::string & imagePath, int drive,
                                          ChangeAction action,
                                          const std::string & copyPath   = std::string(),
                                          bool copyAlreadyWritten        = false);

    //  "work.dsk". The file alone, not the path: a message about a disk in a
    //  drive is about the disk, and a folder in the middle of a sentence buries
    //  the one word the reader is looking for. Two notices print the whole
    //  path deliberately -- the save failure and the lost file -- and both put
    //  it on a line of its own, where it is the thing to act on.
    static std::wstring  GetFileName (const std::string & imagePath);

    //  Where a disk's new file is: `in the same folder` as its first file, or
    //  `in "C:\Folder"`.
    static std::wstring  FormatPlace (const std::string & imagePath, const std::string & copyPath);

    //  ` in "C:\Folder"` for a new file in another folder, and empty for one
    //  in the same folder.
    static std::wstring  FormatOtherFolder (const std::string & imagePath, const std::string & copyPath);

    //  "Drive 1", from the store's zero-based index.
    static std::wstring  DriveLabel (int drive);

    //  "0x80070070 There is not enough space on the disk." The code always, the
    //  system's own text when there is one, because a bare code sends the
    //  reader to a search engine and text alone cannot be looked up at all.
    static std::wstring  DescribeError (HRESULT reason);

    //  DescribeError, ending with a period, for a sentence that ends with the
    //  reason.
    static std::wstring  DescribeErrorAsSentence (HRESULT reason);
};
