#pragma once

#include "Pch.h"

#include "IDiskImage.h"
#include "OnlyInMemoryText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MountFailure
//
//  Why a file did not become a mounted disk.
//
//  EVERY ENUMERATOR IS SOMETHING THE LOAD PATH CAN ACTUALLY TELL APART, which
//  is why the list is this short. The loaders answer a handful of separate
//  questions -- does any loader claim this name, can the bytes be read at all,
//  are there any, is the count the one the container demands, does a .woz begin
//  with a WOZ header, do the chunks behind that header hold together -- and
//  each of those is one enumerator. There is no enumerator for anything the
//  code cannot distinguish; guessing a reason is worse than the generic
//  sentence it would replace.
//
//  A WOZ WHOSE CHECKSUM FAILS IS NOT HERE, deliberately. That image loads: a
//  damaged preservation dump is exactly the file a user needs to open, so the
//  mismatch write-protects the image for the session and is reported with an
//  offer of salvage. It is not a mount failure and must not be listed as one.
//
//      None                the mount succeeded, or nothing has been diagnosed
//      UnknownExtension    no loader claims this file name
//      FileUnreadable      the bytes never arrived -- missing, locked, denied
//      EmptyFile           the file was read and holds nothing
//      WrongSizeForFormat  a sector image that is not exactly 143,360 bytes
//      NotAWozFile         named .woz, but the WOZ header is not there
//      MalformedWoz        a real WOZ header over chunks that do not hold up
//      Unrecognized        the loader refused for a reason nothing above names
//      WrongSizeForNibble  a nibble image that is neither 232,960 nor 223,440
//                          bytes. Separate from WrongSizeForFormat because a
//                          nibble image has TWO valid lengths and different
//                          arithmetic behind them; one clause cannot name both
//                          sets of numbers without going vague about each.
//      AlreadyMounted      the file is in another drive, and that drive's
//                          eject is waiting on an answer to a question. A
//                          file is otherwise ejected from the other drive
//                          first, since a second bay holding it would be a
//                          second independent copy of the disk
//      NotANibbleStream    a nibble image of an accepted length in which no
//                          nibble assembles anywhere. This is the only content
//                          check the format permits: it carries no signature,
//                          header or checksum, so a file that is the right size
//                          and holds high bits is indistinguishable from a real
//                          one until something tries to boot it.
//      UnsavedWrites       the disk already in the drive has writes that are in
//                          no file, so it stays in the drive and the mount does
//                          not happen
//      Not525              a WOZ image whose INFO marks a disk other than a
//                          5.25-inch one, or a 2IMG image of a 400K or 800K
//                          disk, which a 3.5-inch drive mounts and a Disk II
//                          doesn't
//      MalformedTwoImg     a 2IMG image with a missing or damaged header, or
//                          a payload that doesn't match it. `problem` has
//                          the sentence that specifies which
//      NoDrive             the machine has no drive there: a Disk II
//                          connector with nothing on it, or a //c's disk
//                          port with no Disk IIc
//
////////////////////////////////////////////////////////////////////////////////

enum class MountFailure
{
    None,
    UnknownExtension,
    FileUnreadable,
    EmptyFile,
    WrongSizeForFormat,
    NotAWozFile,
    MalformedWoz,
    Unrecognized,
    WrongSizeForNibble,
    NotANibbleStream,
    WrongSizeForTrackstar,
    MalformedTrackstar,
    AlreadyMounted,
    UnsavedWrites,
    BehindLive,
    Not525,
    MalformedTwoImg,
    NoDrive,
};





////////////////////////////////////////////////////////////////////////////////
//
//  MountDiagnosis
//
//  The reason a mount failed, plus the two facts a message needs to be
//  specific about it: how big the file actually was, and which container its
//  name promised. Carried alongside the HRESULT rather than encoded into it,
//  because an HRESULT is meant to say only whether something worked -- the
//  same reasoning that keeps S_FALSE out of this tree. It is plain data with
//  no pointers, so a copy survives the CPU-thread-to-UI-thread hop the mount
//  report already makes.
//
//  Describe() produces a PREDICATE CLAUSE -- "is 4,096 bytes, but ..." -- with
//  no leading subject and no trailing period. That is what lets one wording
//  serve both edges: the console writes "<image> <clause>" and the GUI writes
//  "This file <clause>." Two wordings for the same refusal is how they come to
//  disagree.
//
////////////////////////////////////////////////////////////////////////////////

class MountDiagnosis
{
public:
    MountFailure  failure      = MountFailure::None;
    DiskFormat    format       = DiskFormat::Dsk;
    size_t        fileByteSize = 0;

    //  Which drive already has the file, zero-based, for AlreadyMounted alone.
    //  Specifying which one is the whole use of the message: "already mounted"
    //  on its own sends the reader to look in both drives.
    int           occupiedDrive = -1;

    //  For a decline over an occupied drive: the path of the disk that stays
    //  in it, and for UnsavedWrites the save's error (S_OK when no save was
    //  attempted), whether the new path is that disk's file, and whether this
    //  mount had already reported a save failure.
    string        keptPath;
    HRESULT       saveError     = S_OK;
    bool          isSameFile    = false;
    bool          wasReported   = false;

    //  For UnsavedWrites, whether the decline is in an infobar with the
    //  answers to it.
    bool          isInInfobar   = false;

    //  For UnsavedWrites, whether the disk that stays in the drive is only in
    //  memory.
    MemoryOnly    keptMemory    = MemoryOnly::No;

    //  The drive with nothing attached, zero-based, for NoDrive alone.
    int           missingDrive  = -1;

    //  What is wrong with a 2IMG header, as a sentence, for MalformedTwoImg
    //  alone.
    string        problem;

    bool    HasFailure      () const { return failure != MountFailure::None; }

    //  Whether the decline is reported: false for a same-file decline whose
    //  save failure this mount has already reported, and for one in an infobar.
    bool    ShouldReport    () const;

    //  The reason as a clause about the file, ready to follow its name, or,
    //  for an image of a disk the drive can't take, a whole sentence:
    //  "Cannot mount a 3.5-inch image in a 5.25-inch drive".
    string  Describe        () const;
    bool    IsWholeSentence () const;

    //  "<subject> <clause>", or the whole sentence alone, with no period.
    std::wstring  FormatSentence (const std::wstring & subject) const;

    //  "143,360 bytes". Grouped by hand rather than through a locale, because
    //  a diagnostic that reads differently on a machine set to another region
    //  is a diagnostic two users cannot compare.
    static string        FormatByteCount (size_t byteCount);

    //  ".dsk" and friends, for naming the container in a sentence. A format
    //  outside the known set answers "disk", so the sentence still reads.
    //  PRIMARY because a format may answer to more than one extension --
    //  nibble images are both .nib and .nb2 -- and this returns the
    //  representative name rather than the file's own.
    static const char *  GetPrimaryExtension (DiskFormat fmt);

    //  The same answer for an interface: the extension as wide text, and the
    //  container's name for a chooser -- ".dsk" and "DSK". Both derive from
    //  the one list above, so a surface cannot name a container something the
    //  rest of Casso does not call it.
    static std::wstring  GetPrimaryExtensionText (DiskFormat fmt);
    static std::wstring  GetContainerCaption     (DiskFormat fmt);
};
