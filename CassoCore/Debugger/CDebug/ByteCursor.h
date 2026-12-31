#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  ByteCursor
//
//  Little-endian reads from a byte span, for ELF and DWARF. A read past the
//  end returns zero and sets the failed flag, so a caller checks once after a
//  group of reads rather than after each one.
//
////////////////////////////////////////////////////////////////////////////////

class ByteCursor
{
public:
    ByteCursor() = default;
    explicit ByteCursor (std::span<const Byte> bytes, size_t offset = 0);

    uint8_t                ReadU8         ();
    uint16_t               ReadU16        ();
    uint32_t               ReadU24        ();
    uint32_t               ReadU32        ();
    uint64_t               ReadU64        ();
    uint64_t               ReadUnsigned   (size_t size);
    uint64_t               ReadUleb128    ();
    int64_t                ReadSleb128    ();
    std::string            ReadCString    ();
    std::span<const Byte>  ReadBytes      (size_t count);
    void                   Skip           (size_t count);

    void    SetOffset    (size_t offset);
    size_t  GetOffset    () const { return m_offset; }
    size_t  GetRemaining () const { return m_offset < m_bytes.size() ? m_bytes.size() - m_offset : 0; }
    bool    IsAtEnd      () const { return m_offset >= m_bytes.size(); }
    bool    HasFailed    () const { return m_failed; }

private:
    static constexpr int  kLebPayloadBits = 7;
    static constexpr int  kU64Bits        = 64;
    static constexpr Byte kLebMore        = 0x80;
    static constexpr Byte kLebPayload     = 0x7f;
    static constexpr Byte kLebSign        = 0x40;
    static constexpr int  kBitsPerByte    = 8;

    std::span<const Byte>  m_bytes;
    size_t                 m_offset = 0;
    bool                   m_failed = false;
};
