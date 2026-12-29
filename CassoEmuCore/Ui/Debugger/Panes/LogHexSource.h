#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexSource
//
//  The bytes of some of a log's rows, one row's after another's, for a hex
//  view. The rows' bytes are shared, not copied.
//
////////////////////////////////////////////////////////////////////////////////

class LogHexSource : public IDxuiHexSource
{
public:
    using Bytes = std::shared_ptr<const std::vector<Byte>>;

    //  Replaces the bytes; false when they are the ones it already had. Null
    //  entries are omitted.
    bool      SetParts     (const std::vector<Bytes> & parts);

    uint64_t  GetByteCount () const override { return m_count; }
    void      ReadBytes    (uint64_t offset, std::span<uint8_t> out) const override;

private:
    struct Part
    {
        uint64_t  offset = 0;
        Bytes     bytes;
    };

    std::vector<Part>  m_parts;
    uint64_t           m_count = 0;
};
