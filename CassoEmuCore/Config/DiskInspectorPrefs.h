#pragma once

#include "Pch.h"

#include "Core/JsonValue.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockPanes
//
//  The block inspector's layout for one mode, one image or a comparison:
//  each splitter's place as a share of what it divides, 0 for the default,
//  whether the fields are collapsed, and whether the window is maximized.
//
////////////////////////////////////////////////////////////////////////////////

struct BlockPanes
{
    double  mapShare          = 0.0;
    double  tabsShare         = 0.0;
    double  hexShare          = 0.0;
    bool    isFieldsCollapsed = false;
    bool    isMaximized       = false;

    JsonValue  ToJson   () const;
    void       FromJson (const JsonValue & obj);
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskInspectorPrefs
//
//  The disk inspector window's saved state (FR-080): its placement and
//  size, its mode and timing range, the overlays and "Show deleted
//  files", Follow head and its zoom, the last kind of "Go to", where the block
//  inspector's fields go and its layout on one image and while comparing,
//  and in Casso the
//  drives whose disks had a window open at exit, as bits from drive 1. A
//  width of zero indicates the state was never saved. Prefs saved before
//  that have the last drive and whether its window was open instead.
//
////////////////////////////////////////////////////////////////////////////////

struct DiskInspectorPrefs
{
    int         x                 = 0;
    int         y                 = 0;
    int         w                 = 0;
    int         h                 = 0;
    bool        isMaximized       = false;
    bool        isTimingMode      = false;
    double      timingRange       = 0.05;
    bool        isAlignment       = false;
    bool        isFiles           = false;
    bool        isReads           = false;
    bool        isWrites          = false;
    bool        isScans           = false;
    bool        isShowDeleted     = false;
    bool        isFollowHead      = false;
    double      zoom              = 1.0;
    double      tilt              = 0.0;
    int         lastDrive         = 0;
    bool        isOpen            = false;
    int         openDrives        = -1;
    bool        isWalkthroughSeen = false;
    int         goToKind          = 0;
    int         blockFields       = 0;   // the block inspector's fields: 0 placed by the width, 1 beside the hex, 2 below it
    bool        isBlockFiles      = true;   // the block map's Files overlay, in the block inspector and the preview
    BlockPanes  blockSingle;   // the block inspector's layout on one image
    BlockPanes  blockCompare      = { .isMaximized = true };   // and while comparing

    //  Whether the window was ever opened, so there is state to write.
    bool       IsSaved  () const { return w > 0 || isWalkthroughSeen; }
    JsonValue  ToJson   (bool hasDriveState) const;
    void       FromJson (const JsonValue & obj);

private:
    static void  ReadBool   (const JsonValue & obj, const char * key, bool   & inOut);
    static void  ReadInt    (const JsonValue & obj, const char * key, int    & inOut);
    static void  ReadNumber (const JsonValue & obj, const char * key, double & inOut);
};
