#include "Pch.h"

#include "Ui/DiskInspector/InspectorImagePicker.h"
#include "Seams/IHostDialogs.h"
#include "Seams/Win32HostDialogs.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorImagePicker::PickImageToCompare
//
////////////////////////////////////////////////////////////////////////////////

HRESULT InspectorImagePicker::PickImageToCompare (IHostDialogs * dialogs, HWND owner, const std::wstring & nearPath, bool isBlocks, std::wstring & outPath, bool & outPicked)
{
    HRESULT                hr      = S_OK;
    Win32HostDialogs       windows;
    IHostDialogs         & chooser = dialogs != nullptr ? *dialogs : windows;
    FileDialogSpec         spec;
    std::filesystem::path  picked;



    outPath.clear();
    outPicked = false;

    spec.title         = L"Compare with";
    spec.content       = FileDialogContent::Images;
    spec.initialFolder = std::filesystem::path (nearPath).parent_path();
    spec.filters       = isBlocks ? std::vector<FileDialogFilter> { { L"Images of blocks", L"*.po;*.hdv;*.sider;*.chd;*.2mg;*.2img;*.dc;*.dc42;*.image" }, { L"All files", L"*.*" } }
                                  : std::vector<FileDialogFilter> { { L"Disk images",      L"*.dsk;*.do;*.po;*.d13;*.nib;*.nb2;*.app;*.woz" },       { L"All files", L"*.*" } };

    hr = chooser.PickFileToOpen (owner, spec, picked, outPicked);
    CHR (hr);

    if (outPicked)
    {
        outPath = picked.wstring();
    }

Error:
    return hr;
}