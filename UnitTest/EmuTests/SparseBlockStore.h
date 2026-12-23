#pragma once

#include "Pch.h"

#include "Devices/Disk/IBlockStore.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SparseBlockStore
//
//  A block store of any size that takes memory only for its blocks that
//  aren't zero, for a test of a volume too large to build whole. Every other
//  block reads as zeros.
//
////////////////////////////////////////////////////////////////////////////////

class SparseBlockStore : public IBlockStore
{
public:
    explicit SparseBlockStore (uint32_t blocks) : m_blockCount (blocks) {}



    uint32_t GetBlockCount() const override
    {
        return m_blockCount;
    }



    HRESULT ReadBlocks (uint32_t first, uint32_t count, std::span<Byte> outBytes) override
    {
        if (!IsInRange (first, count) || outBytes.size() < (size_t) count * kBlockBytes)
        {
            return E_INVALIDARG;
        }

        std::fill_n (outBytes.begin(), (size_t) count * kBlockBytes, (Byte) 0);

        for (auto block = m_blocks.lower_bound (first); block != m_blocks.end() && block->first - first < count; block++)
        {
            std::copy (block->second.begin(), block->second.end(), outBytes.begin() + (ptrdiff_t) ((size_t) (block->first - first) * kBlockBytes));
        }

        return S_OK;
    }



    HRESULT WriteBlocks (uint32_t first, std::span<const Byte> bytes) override
    {
        static constexpr Byte  s_kZeros[kBlockBytes] = {};

        uint32_t  count = (uint32_t) (bytes.size() / kBlockBytes);



        if (!IsInRange (first, count) || bytes.size() % kBlockBytes != 0)
        {
            return E_INVALIDARG;
        }

        for (uint32_t i = 0; i < count; i++)
        {
            std::span<const Byte>  block = bytes.subspan ((size_t) i * kBlockBytes, kBlockBytes);

            if (memcmp (block.data(), s_kZeros, kBlockBytes) == 0)
            {
                m_blocks.erase (first + i);
            }
            else
            {
                m_blocks[first + i].assign (block.begin(), block.end());
            }
        }

        return S_OK;
    }



    HRESULT Commit() override
    {
        return S_OK;
    }


private:

    bool IsInRange (uint32_t first, uint32_t count) const
    {
        return first <= m_blockCount && count <= m_blockCount - first;
    }



    uint32_t                               m_blockCount = 0;
    std::map<uint32_t, std::vector<Byte>>  m_blocks;
};
