#include "Pch.h"

#include "Devices/Disk/WozRealSpeedTag.h"

#include "Devices/Disk/Stamp/CassSettings.h"
#include "Devices/Disk/Stamp/FormatStampChunk.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WozRealSpeedTag::TryRead
//
////////////////////////////////////////////////////////////////////////////////

bool WozRealSpeedTag::TryRead (
    const std::vector<Byte>  & fileBytes,
    bool                     & outIsRealSpeed)
{
    std::string  text;



    return FormatStampChunk::TryGetTextInFile (fileBytes, text) && CassSettings::TryGetRealSpeed (text, outIsRealSpeed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WozRealSpeedTag::Write
//
////////////////////////////////////////////////////////////////////////////////

HRESULT WozRealSpeedTag::Write (
    std::vector<Byte>  & fileBytes,
    bool                 isRealSpeed)
{
    HRESULT      hr  = S_OK;
    std::string  old;
    std::string  text;



    if (!FormatStampChunk::TryGetTextInFile (fileBytes, old))
    {
        old.clear();
    }

    hr = CassSettings::SetRealSpeed (old, isRealSpeed, text);
    CHR (hr);

    hr = FormatStampChunk::SetTextInFile (fileBytes, text);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WozRealSpeedTag::CopyCassTo
//
////////////////////////////////////////////////////////////////////////////////

HRESULT WozRealSpeedTag::CopyCassTo (
    const std::vector<Byte>  & fileBytes,
    WozMetadata              & ioMetadata)
{
    HRESULT      hr      = S_OK;
    std::string  text;
    bool         hasText = FormatStampChunk::TryGetTextInFile (fileBytes, text);



    CBR (hasText);

    hr = FormatStampChunk::SetText (ioMetadata, text);
    CHR (hr);

Error:
    return hr;
}
