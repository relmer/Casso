#pragma once

#include "Pch.h"

class IHostDialogs;





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorImagePicker
//
//  "Compare with..." in the disk and block inspectors: the image to compare
//  with, picked in Casso's disk image picker when the app has one, and
//  otherwise in Windows' Open dialog.
//
////////////////////////////////////////////////////////////////////////////////

class InspectorImagePicker
{
public:
    //  `dialogs` is the app's, or null for Windows'. The picker opens in the
    //  folder of `nearPath`. `isBlocks` lists images of blocks, and
    //  otherwise disk images. `outPicked` is false when the user cancels.
    static HRESULT  PickImageToCompare (IHostDialogs * dialogs, HWND owner, const std::wstring & nearPath, bool isBlocks, std::wstring & outPath, bool & outPicked);
};