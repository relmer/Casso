#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AppMessage
//
//  Every private window message the app posts, in one enum so that no two
//  have the same value. A message posted between threads is handled by the
//  window it is posted to.
//
////////////////////////////////////////////////////////////////////////////////

enum class AppMessage : UINT
{
    ShellUpdateTitle         = WM_APP + 0x21,   // a window-title refresh, from the CPU thread to the UI thread
    ShellNotifyUser          = WM_APP + 0x22,
    ShellMountCompleted      = WM_APP + 0x25,
    ShellChangeReport        = WM_APP + 0x26,
    ShellChangeAsk           = WM_APP + 0x27,
    ShellShowNotice          = WM_APP + 0x28,
    ShellGameportFlush       = WM_APP + 0x29,
    ShellControllerPick      = WM_APP + 0x2A,
    ShellUpdateResult        = WM_APP + 0x2B,
    ShellIntentReply         = WM_APP + 0x2C,
    ShellForkForInput        = WM_APP + 0x2D,

    ShellHeldInputRead       = WM_APP + 0x2F,
    ShellConfirmProjectMerge = WM_APP + 0x30,
    ShellPasteText           = WM_APP + 0x40,
    ShellHardDiskImage       = WM_APP + 0x55,   // a hard disk's new image, from the CPU thread to the UI thread to be saved
    ShellSalvageOffer        = WM_APP + 0x56,   // a damaged disk's salvage assessment, from the CPU thread to the UI thread
    ShellSalvageDone         = WM_APP + 0x57,   // a salvaged copy's write ended, from the CPU thread to the UI thread
    ShellHardDiskLost        = WM_APP + 0x58,   // a hard disk image whose file didn't reopen, from the CPU thread to the UI thread for its infobar
    ShellRealSpeedChanged    = WM_APP + 0x59,   // the real speed disk list changed on the CPU thread, posted to the UI thread to save the prefs
    ShellSavedDiskAsk        = WM_APP + 0x5A,   // a disk whose file changed after a state was saved, for its prompt on the UI thread
    ShellStateSaveStarted    = WM_APP + 0x5B,   // a save of the machine's state began, for its progress dialog on the UI thread
    ShellHasInspectorEdits   = WM_APP + 0x5C,   // sent from the CPU thread: the result is nonzero when a disk inspector has unsaved edits
    ShellTemporaryPrefs      = WM_APP + 0x5D,   // a machine switch on the CPU thread, for the preferences changed in a temporary machine
    ShellInputNotCut         = WM_APP + 0x5E,   // the cut for input deferred behind live failed, from the CPU thread to the UI thread to drop the input
    ShellFloppyImage         = WM_APP + 0x5F,   // a new file for a 3.5-inch disk, from the CPU thread to the UI thread to be saved
    ShellDamagedStateAsk     = WM_APP + 0x60,   // an automatic state that is damaged, for its prompt on the UI thread
    ShellBranchDiskMoved     = WM_APP + 0x61,   // a branch switch put a 5.25-inch drive on another file: wParam the slot, lParam the drive

    ExplorerReply            = WM_APP + 0x31,
    ExplorerFolderChanged    = WM_APP + 0x32,
    ExplorerRunCommand       = WM_APP + 0x33,
    ExplorerDropMenu         = WM_APP + 0x34,
    ExplorerIconsLoaded      = WM_APP + 0x35,
    ExplorerInfoTip          = WM_APP + 0x36,
    ExplorerRecycleBin       = WM_APP + 0x37,
    ExplorerShellListed      = WM_APP + 0x38,
    ExplorerContentDetails   = WM_APP + 0x39,
    ExplorerShellPreview     = WM_APP + 0x3A,
    PreviewHelperReady       = WM_APP + 0x3B,   // the preview helper's window exists, posted to the Explorer window
    PreviewHelperResult      = WM_APP + 0x3C,   // a preview handler's load finished, posted to the Explorer window
    ExplorerNewChoices       = WM_APP + 0x3D,
    ExplorerCassoLink        = WM_APP + 0x3E,
    ExplorerRunningCasso     = WM_APP + 0x3F,
    ExplorerLaunch           = WM_APP + 0x41,
    PreviewHelperRunLoad     = WM_APP + 0x42,   // to the preview helper's window
    PreviewHelperUnload      = WM_APP + 0x43,   // to the preview helper's window
    ShellPreviewLoad         = WM_APP + 0x44,   // to the shell preview's thread
    ExplorerUpdateStart      = WM_APP + 0x46,   // the automatic update check, posted to the updater's message window
    ExplorerCutPasted        = WM_APP + 0x45,   // a target pasted the files a cut put on the clipboard
    ExplorerThumbnail        = WM_APP + 0x47,   // a disk image's thumbnail is built, posted to the Explorer window
    ExplorerCardProgress     = WM_APP + 0x48,   // a storage card's initialize reported progress or ended, posted to the Explorer window
    ExplorerElevation        = WM_APP + 0x49,   // sent before the storage card broker starts: wParam bool * for OK, lParam the card's name
    ExplorerPicturesReady    = WM_APP + 0x4B,   // a disk image was booted and its picture made, posted to each Explorer window
    ExplorerVolumeFacts      = WM_APP + 0x4C,   // an image's file system and volume name were read, posted to the Explorer window
    ExplorerAssocChanged     = WM_APP + 0x4E,   // the shell's notice that a file association changed, sent to the Explorer window
    ExplorerFileSystemCheck  = WM_APP + 0x4F,   // an image's file system was checked, posted to the Explorer window
    ExplorerTreeIcons        = WM_APP + 0x50,   // the tree's icons were read, posted to the Explorer window
    ExplorerSpinnerFrame     = WM_APP + 0x54,   // a screen refresh while a tab's spinner turns
    ExplorerPasteDone        = WM_APP + 0x51,   // a paste into a PC folder finished: lParam the ExplorerClipboard::PendingPaste *
    ExplorerCardRead         = WM_APP + 0x52,   // an A2Pico card's drives and images were read for the card infobar
    BlockJobFinished         = WM_APP + 0x53,   // a block inspector job's work ended, posted to its window
};
