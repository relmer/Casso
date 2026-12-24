#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ByteWriter
//
//  Writes cc65's file encodings to a buffer.
//
////////////////////////////////////////////////////////////////////////////////

class Cc65ByteWriter
{
public:
    void  Write8      (Byte value);
    void  Write16     (uint16_t value);
    void  Write32     (uint32_t value);
    void  WriteVar    (uint32_t value);
    void  WriteString (const std::string & text);
    void  WriteBytes  (std::span<const Byte> bytes);

    //  Replaces four bytes that are already written.
    void  Patch32     (size_t position, uint32_t value);

    size_t                     GetPosition () const { return m_bytes.size(); }
    const std::vector<Byte> &  GetBytes    () const { return m_bytes; }

private:
    std::vector<Byte>  m_bytes;
};
