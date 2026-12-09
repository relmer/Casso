#pragma once

#include "Pch.h"

struct WozMetadata;





////////////////////////////////////////////////////////////////////////////////
//
//  WozRealSpeedTag
//
//  settings.realSpeed in a WOZ file's CASS chunk: whether the disk loads at
//  real speed while fast floppies are on. When present, it takes precedence
//  over the list in the prefs.
//
////////////////////////////////////////////////////////////////////////////////

class WozRealSpeedTag
{
public:
    //  False when the bytes aren't a WOZ or have no setting.
    static bool     TryRead    (const std::vector<Byte> & fileBytes, bool & outIsRealSpeed);

    //  Sets the setting in a WOZ file's bytes, keeping any format stamp.
    static HRESULT  Write      (std::vector<Byte> & fileBytes, bool isRealSpeed);

    //  Copies the file's CASS chunk into a loaded image's metadata, so the
    //  image's next save writes the setting too.
    static HRESULT  CopyCassTo (const std::vector<Byte> & fileBytes, WozMetadata & ioMetadata);
};
