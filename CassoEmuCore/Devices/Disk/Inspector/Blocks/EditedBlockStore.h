#pragma once

#include "Pch.h"

#include "Devices/Disk/IBlockStore.h"

class BlockEditBuffer;





////////////////////////////////////////////////////////////////////////////////
//
//  EditedBlockStore
//
//  A run of another store's blocks, as OffsetBlockStore reads them, with a
//  set of pending edits over them, so a comparison reads the blocks with
//  the edits that aren't saved yet. The edits are in the other
//  store's block numbers. Read only; the other store and the edits must
//  outlive this one.
//
////////////////////////////////////////////////////////////////////////////////

class EditedBlockStore : public IBlockStore
{
public:
    EditedBlockStore (IBlockStore & store, const BlockEditBuffer & edits, uint32_t first, uint32_t count) : m_store (store), m_edits (edits), m_first (first), m_count (count) {}

    uint32_t  GetBlockCount () const override { return m_count; }
    HRESULT   ReadBlocks    (uint32_t first, uint32_t count, std::span<Byte> outBytes) override;
    HRESULT   WriteBlocks   (uint32_t first, std::span<const Byte> bytes) override;
    HRESULT   Commit        () override { return E_NOTIMPL; }

    //  The pending edits over `count` blocks read from block `first` of the
    //  edits' numbering into `ioBytes`.
    static void  Overlay (const BlockEditBuffer & edits, uint32_t first, uint32_t count, std::span<Byte> ioBytes);

private:
    IBlockStore            & m_store;
    const BlockEditBuffer  & m_edits;
    uint32_t                 m_first = 0;
    uint32_t                 m_count = 0;
};
