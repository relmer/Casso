#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ByteReader
//
//  Reads cc65's file encodings from a buffer. A read past the end returns zero
//  and sets the failure flag, which stays set.
//
////////////////////////////////////////////////////////////////////////////////

class Cc65ByteReader
{
public:
    explicit Cc65ByteReader (std::span<const Byte> data);

    Byte         Read8      ();
    uint16_t     Read16     ();
    uint32_t     Read32     ();
    uint32_t     ReadVar    ();
    std::string  ReadString ();
    bool         ReadBytes  (size_t count, std::vector<Byte> & bytes);

    //  A count of entries that follow. More entries than bytes left is a failure.
    uint32_t     ReadCount  ();

    void    Seek         (size_t position);
    size_t  GetPosition  () const { return m_position; }
    size_t  GetRemaining () const { return m_data.size() - m_position; }
    bool    HasFailed    () const { return m_hasFailed; }
    void    Fail         ()       { m_hasFailed = true; }

private:
    static constexpr int  kVarBits     = 7;
    static constexpr int  kMaxVarBytes = 5;

    std::span<const Byte>  m_data;
    size_t                 m_position  = 0;
    bool                   m_hasFailed = false;
};
