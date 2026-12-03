#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockEditBuffer.h"
#include "Devices/Disk/Inspector/Blocks/EditedBlockStore.h"





////////////////////////////////////////////////////////////////////////////////
//
//  EditedBlockStore::ReadBlocks
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EditedBlockStore::ReadBlocks (uint32_t first, uint32_t count, std::span<Byte> outBytes)
{
    HRESULT  hr       = S_OK;
    bool     isInside = (uint64_t) first + count <= m_count && outBytes.size() >= (size_t) count * kBlockBytes;



    CBRAEx (isInside, E_INVALIDARG);

    hr = m_store.ReadBlocks (m_first + first, count, outBytes);
    CHR (hr);

    Overlay (m_edits, m_first + first, count, outBytes);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EditedBlockStore::WriteBlocks
//
//  A comparison only reads, so a write is a bug.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EditedBlockStore::WriteBlocks (uint32_t first, std::span<const Byte> bytes)
{
    HRESULT  hr = E_NOTIMPL;



    (void) first;
    (void) bytes;

    CHRA (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EditedBlockStore::Overlay
//
////////////////////////////////////////////////////////////////////////////////

void EditedBlockStore::Overlay (const BlockEditBuffer & edits, uint32_t first, uint32_t count, std::span<Byte> ioBytes)
{
    BlockEditBuffer::Block  block = {};
    size_t                  at    = 0;



    for (uint32_t i = 0; i < count; i++)
    {
        at = (size_t) i * kBlockBytes;

        if (!edits.HasChanges (first + i) || at + kBlockBytes > ioBytes.size())
        {
            continue;
        }

        std::copy_n (ioBytes.begin() + (ptrdiff_t) at, kBlockBytes, block.begin());
        edits.Overlay (first + i, block);
        std::copy (block.begin(), block.end(), ioBytes.begin() + (ptrdiff_t) at);
    }
}





