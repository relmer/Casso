#pragma once

#include "Pch.h"

#include "DiskCheck/BootCheck.h"

class DiskImage;





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureBootHelper
//
//  A game image captured raw over the link from an emulated //c, and the
//  capture booted, for the capture test classes.
//
////////////////////////////////////////////////////////////////////////////////

class CaptureBootHelper
{
public:
    //  A track, a bit to a byte. Empty for a position with no track.
    static std::vector<uint8_t>  GetBits                (const DiskImage & image, int quarterTrack);

    static HRESULT               BuildFromFixtures      (const std::string & machineId, BootCheck::Built & outBuilt, std::string & outError);
    static void                  CaptureGame            (const wchar_t * name, uint32_t seed, int & outFound, int & outTracks, BootVerdict & outVerdict);
    static void                  AssertCapturedAndBoots (const wchar_t * name, uint32_t seed = 0);
};
