#pragma once

#include "Pch.h"

struct WozMetadata;





////////////////////////////////////////////////////////////////////////////////
//
//  WozRealSpeedTag
//
//  A WOZ file's META key for loading the disk at real speed while fast
//  floppies are on. The key, when present, takes precedence over the list in
//  the prefs.
//
////////////////////////////////////////////////////////////////////////////////

class WozRealSpeedTag
{
public:
    static constexpr const char *  kKey = "casso_real_speed";

    //  False when the bytes aren't a WOZ or have no key.
    static bool     TryRead     (const std::vector<Byte> & fileBytes, bool & outIsRealSpeed);

    //  Sets the key in a WOZ file's bytes, changing nothing else but the CRC.
    static HRESULT  Write       (std::vector<Byte> & fileBytes, bool isRealSpeed);

    //  Copies the file's META chunk into a loaded image's metadata, so the
    //  image's next save writes the key too.
    static void     CopyMetaTo  (const std::vector<Byte> & fileBytes, WozMetadata & ioMetadata);
};
