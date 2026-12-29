#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/TransferFrame.h"





////////////////////////////////////////////////////////////////////////////////
//
//  KermitPacket
//
//  A Kermit packet: SOH, a length, a sequence number, a type, the data, and a
//  check of one to three characters. The ones before the data are printable. A
//  length of zero is a long packet, with two more characters for its length and
//  a check of those. A program that sends seven bits with parity sets the high
//  bit of some of them.
//
////////////////////////////////////////////////////////////////////////////////

class KermitPacket : public ITransferFrame
{
public:
    static constexpr Byte  kSoh = 0x01;

    explicit KermitPacket (const TransferContext & context) : m_context (context) {}

    static bool  IsStart     (Byte value) { return GetCharacter (value) == kSoh; }

    Status       Add         (Byte value) override;
    bool         IsTail      (Byte value) const override { return !m_hasLineEnd && IsLineEnd (value); }
    bool         IsEnded     () const override { return m_hasLineEnd; }
    bool         IsRestart   (Byte value) const override { return !m_bytes.empty() && value == m_bytes.front(); }
    Part         GetPart     () const override;
    std::string  Format      () const override;

    char         GetType     () const { return (char) GetCharacter (m_bytes[kTypeAt]); }
    int          GetSequence () const { return GetNumber (kSequenceAt); }

    //  The check type, '1' to '3' or 'B', or 0 for one that isn't found.
    char         GetCheckType () const;

    //  The characters between the type and the check.
    std::string  GetData     () const;

private:
    static constexpr size_t  kLengthAt      = 1;
    static constexpr size_t  kSequenceAt    = 2;
    static constexpr size_t  kTypeAt        = 3;
    static constexpr size_t  kLongLengthAt  = 4;
    static constexpr size_t  kLongHeadBytes = 7;

    static Byte  GetCharacter (Byte value) { return (Byte) (value & 0x7F); }
    static bool  IsLineEnd    (Byte value) { return GetCharacter (value) == 0x0D || GetCharacter (value) == 0x0A; }

    //  The number a character is, one with 32 added to it.
    int          GetNumber    (size_t at) const { return GetCharacter (m_bytes[at]) - ' '; }
    bool         IsLong       () const { return GetNumber (kLengthAt) == 0; }

    //  The packet's bytes from its SOH, or 0 before its length is there.
    size_t       GetSize      () const;
    size_t       GetCheckSize () const;
    bool         IsCheckGood  (char type, bool isMasked) const;
    bool         IsCheckGood  (char type) const { return IsCheckGood (type, false) || IsCheckGood (type, true); }
    std::string  FormatCheck  () const;
    std::string  FormatType   () const;
    std::string  Decode       (const std::string & data) const;

    TransferContext    m_context;
    std::vector<Byte>  m_bytes;
    bool               m_hasLineEnd = false;
    Status             m_status     = Status::Partial;
};
