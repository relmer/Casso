#include "Pch.h"

#include "Devices/Disk/BlockImage.h"
#include "Devices/Disk/BlockBuffer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImage::size
//
////////////////////////////////////////////////////////////////////////////////

size_t BlockImage::size() const
{
    if (m_view != nullptr)
    {
        return m_view->size();
    }

    return m_buffer != nullptr ? m_buffer->size() : m_size;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImage::ToVector
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> BlockImage::ToVector() const
{
    std::vector<Byte>  bytes;



    if (m_view != nullptr)
    {
        return *m_view;
    }

    if (m_buffer != nullptr)
    {
        return m_buffer->ToVector();
    }

    bytes.resize (m_size);

    for (size_t chunk = 0; chunk * kChunkBytes < m_size; chunk++)
    {
        const std::vector<Byte> & loaded = LoadChunk (chunk);
        size_t                    first  = chunk * kChunkBytes;

        std::copy_n (loaded.begin(), std::min (kChunkBytes, m_size - first), bytes.begin() + (ptrdiff_t) first);
    }

    return bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImage::ReadStoreByte
//
////////////////////////////////////////////////////////////////////////////////

Byte BlockImage::ReadStoreByte (size_t at) const
{
    if (m_buffer != nullptr)
    {
        return at < m_buffer->size() ? (*m_buffer)[at] : 0;
    }

    if (at >= m_size)
    {
        return 0;
    }

    return LoadChunk (at / kChunkBytes)[at % kChunkBytes];
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImage::LoadChunk
//
//  A chunk past the last whole one is read as far as the store goes, and the
//  rest of it is zeros.
//
////////////////////////////////////////////////////////////////////////////////

const std::vector<Byte> & BlockImage::LoadChunk (size_t chunk) const
{
    auto                found = m_chunks.find (chunk);
    HRESULT             hr    = S_OK;
    uint32_t            first = (uint32_t) (chunk * kChunkBlocks);
    uint32_t            count = 0;
    std::vector<Byte>   bytes;



    if (found != m_chunks.end())
    {
        return found->second;
    }

    bytes.assign (kChunkBytes, 0);

    count = (uint32_t) std::min<size_t> (kChunkBlocks, m_store->GetBlockCount() - first);

    hr = m_store->ReadBlocks (first, count, std::span<Byte> (bytes.data(), (size_t) count * IBlockStore::kBlockBytes));

    if (FAILED (hr))
    {
        std::fill (bytes.begin(), bytes.end(), (Byte) 0);
        m_readError = SUCCEEDED (m_readError) ? hr : m_readError;
    }

    return m_chunks.emplace (chunk, std::move (bytes)).first->second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImage::CopyBytes
//
//  Bytes past the end read as zeros, as operator[] reads them.
//
////////////////////////////////////////////////////////////////////////////////

void BlockImage::CopyBytes (size_t at, std::span<Byte> outBytes) const
{
    size_t  end   = at + outBytes.size();
    size_t  inEnd = std::min (end, size());
    size_t  done  = 0;



    std::fill (outBytes.begin(), outBytes.end(), (Byte) 0);

    if (at >= inEnd)
    {
        return;
    }

    if (m_view != nullptr)
    {
        std::copy (m_view->begin() + (ptrdiff_t) at, m_view->begin() + (ptrdiff_t) inEnd, outBytes.begin());
        return;
    }

    if (m_buffer != nullptr)
    {
        for (size_t i = at; i < inEnd; i++)
        {
            outBytes[i - at] = (*m_buffer)[i];
        }

        return;
    }

    LoadChunks (at / kChunkBytes, (inEnd - 1) / kChunkBytes);

    while (at + done < inEnd)
    {
        size_t                     offset = (at + done) % kChunkBytes;
        size_t                     count  = std::min (kChunkBytes - offset, inEnd - (at + done));
        const std::vector<Byte>  & chunk  = LoadChunk ((at + done) / kChunkBytes);

        std::copy_n (chunk.begin() + (ptrdiff_t) offset, count, outBytes.begin() + (ptrdiff_t) done);
        done += count;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImage::LoadChunks
//
//  Each run of chunks from `first` to `last` not read yet, in one read from
//  the store. A run that fails is left for LoadChunk to read one chunk at a
//  time.
//
////////////////////////////////////////////////////////////////////////////////

void BlockImage::LoadChunks (size_t first, size_t last) const
{
    size_t             chunk  = first;
    size_t             end    = 0;
    uint32_t           block  = 0;
    uint32_t           blocks = 0;
    HRESULT            hr     = S_OK;
    std::vector<Byte>  bytes;



    while (chunk <= last)
    {
        if (m_chunks.contains (chunk))
        {
            chunk++;
            continue;
        }

        end = chunk;

        while (end + 1 <= last && !m_chunks.contains (end + 1))
        {
            end++;
        }

        block  = (uint32_t) (chunk * kChunkBlocks);
        blocks = (uint32_t) std::min<size_t> ((end - chunk + 1) * kChunkBlocks, m_store->GetBlockCount() - block);

        bytes.assign ((end - chunk + 1) * kChunkBytes, 0);
        hr = m_store->ReadBlocks (block, blocks, std::span<Byte> (bytes.data(), (size_t) blocks * IBlockStore::kBlockBytes));

        if (SUCCEEDED (hr))
        {
            for (size_t c = chunk; c <= end; c++)
            {
                auto  from = bytes.begin() + (ptrdiff_t) ((c - chunk) * kChunkBytes);

                m_chunks.emplace (c, std::vector<Byte> (from, from + (ptrdiff_t) kChunkBytes));
            }
        }

        chunk = end + 1;
    }
}
