#pragma once

#include "Pch.h"

#include "TestZ80Bus.h"
#include "Z80/Z80Registers.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80VectorFile
//
//  The per-instruction vectors that scripts/GenerateZ80Vectors.py packs. The
//  reduced set is a resource in the test DLL. RunHarteTests.ps1 -Cpu z80 sets
//  CASSO_HARTE_DIR, and the full set is then read from there.
//
////////////////////////////////////////////////////////////////////////////////

class Z80VectorFile
{
public:
    static constexpr int  kGroupCount = 7;

    struct State
    {
        Z80Registers                          registers;
        std::vector<std::pair<Word, Byte>>    ram;
    };

    struct Vector
    {
        Byte                                   tStates = 0;
        State                                  before;
        State                                  after;
        std::vector<TestZ80Bus::PortAccess>    ports;
    };

    struct Opcode
    {
        int       group       = 0;
        Byte      opcode      = 0;
        int       vectorCount = 0;
        size_t    offset      = 0;    // of the first vector
    };

    // False when the data is missing, has another format, or ends early.
    bool                            TryLoad      ();
    const std::vector<Opcode>     & GetOpcodes   () const { return m_opcodes; }
    bool                            IsFullSet    () const { return !m_fileBytes.empty(); }

    // Reads the vector at offset and moves offset to the next one.
    void                            ReadVector   (size_t & offset, Vector & vector) const;

    static const char             * GetGroupName (int group);

private:
    bool       TryIndex   ();
    size_t     SkipVector (size_t offset) const;
    Byte       GetByte    (size_t offset) const { return m_bytes[offset]; }
    Word       GetWord    (size_t offset) const { return (Word) (m_bytes[offset] | (m_bytes[offset + 1] << 8)); }
    void       ReadState  (size_t & offset, State & state) const;

    std::vector<Byte>        m_fileBytes;
    std::span<const Byte>    m_bytes;
    std::vector<Opcode>      m_opcodes;
};
