#include "Pch.h"

#include "CassoExplorer/Model/DiskImageBackup.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/IDiskFileIo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageBackup::GetPath
//
//  "<name> backup <date> <time><extension>" in the image's folder.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskImageBackup::GetPath (const std::string & image, std::chrono::local_seconds now)
{
    std::filesystem::path  path = TextEncoding::NarrowToWide (image);



    return TextEncoding::WideToNarrow ((path.parent_path() / (path.stem().wstring() + std::format (L" backup {:%Y-%m-%d %H%M%S}", now) + path.extension().wstring())).wstring());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageBackup::Save
//
//  Nothing is written when the image can't be read.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageBackup::Save (IDiskFileIo & io, const std::string & image, std::chrono::local_seconds now)
{
    HRESULT            hr = S_OK;
    std::vector<Byte>  bytes;



    hr = io.ReadAllBytes (image, bytes);
    CHR (hr);

    hr = io.WriteAllBytes (GetPath (image, now), bytes);
    CHR (hr);

Error:
    return hr;
}





