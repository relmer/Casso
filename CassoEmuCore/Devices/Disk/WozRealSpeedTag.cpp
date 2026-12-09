#include "Pch.h"

#include "Devices/Disk/WozRealSpeedTag.h"

#include "Machines/Apple2/Common/WozChunkWalker.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "Machines/Apple2/Common/WozMetadata.h"


static constexpr Byte  s_kMetaId[4] = { 'M', 'E', 'T', 'A' };





////////////////////////////////////////////////////////////////////////////////
//
//  WozRealSpeedTag::TryRead
//
////////////////////////////////////////////////////////////////////////////////

bool WozRealSpeedTag::TryRead (
    const std::vector<Byte>  & fileBytes,
    bool                     & outIsRealSpeed)
{
    WozLoader::Description  woz;



    WozLoader::Describe (fileBytes, woz);

    if (!woz.isWoz)
    {
        return false;
    }

    for (const WozLoader::MetaField & field : woz.meta)
    {
        if (field.key == kKey)
        {
            outIsRealSpeed = (field.value == "1" || field.value == "true");
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WozRealSpeedTag::Write
//
//  The edits restate every INFO field ApplyEdits writes, from the file
//  itself, so only the META key changes.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT WozRealSpeedTag::Write (
    std::vector<Byte>  & fileBytes,
    bool                 isRealSpeed)
{
    HRESULT                 hr      = S_OK;
    WozLoader::Description  woz;
    WozLoader::Edits        edits;
    bool                    isFound = false;



    WozLoader::Describe (fileBytes, woz);
    CBREx (woz.isWoz, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    edits.writeProtected     = woz.writeProtected;
    edits.bootSectorFormat   = woz.bootSectorFormat;
    edits.compatibleHardware = woz.compatibleHardware;
    edits.requiredRamK       = woz.requiredRamK;
    edits.meta               = woz.meta;

    for (WozLoader::MetaField & field : edits.meta)
    {
        if (field.key == kKey)
        {
            field.value = isRealSpeed ? "1" : "0";
            isFound     = true;
        }
    }

    if (!isFound)
    {
        edits.meta.push_back ({ kKey, isRealSpeed ? "1" : "0" });
    }

    hr = WozLoader::ApplyEdits (fileBytes, edits);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WozRealSpeedTag::CopyMetaTo
//
////////////////////////////////////////////////////////////////////////////////

void WozRealSpeedTag::CopyMetaTo (
    const std::vector<Byte>  & fileBytes,
    WozMetadata              & ioMetadata)
{
    std::vector<WozChunkSpan>  chunks;
    size_t                     end    = 0;
    const WozChunkSpan       * meta   = nullptr;
    WozChunk                 * target = nullptr;



    WozChunkWalker::Walk (fileBytes, chunks, end);

    for (const WozChunkSpan & chunk : chunks)
    {
        if (meta == nullptr && WozChunkWalker::IsChunk (chunk, s_kMetaId))
        {
            meta = &chunk;
        }
    }

    if (meta == nullptr)
    {
        return;
    }

    for (WozChunk & chunk : ioMetadata.passThrough)
    {
        if (target == nullptr && memcmp (chunk.id, s_kMetaId, sizeof (s_kMetaId)) == 0)
        {
            target = &chunk;
        }
    }

    if (target == nullptr)
    {
        ioMetadata.passThrough.emplace_back();
        target = &ioMetadata.passThrough.back();
        memcpy (target->id, s_kMetaId, sizeof (s_kMetaId));
    }

    target->payload.assign (fileBytes.begin() + (ptrdiff_t) meta->payload,
                            fileBytes.begin() + (ptrdiff_t) (meta->payload + meta->size));
}
