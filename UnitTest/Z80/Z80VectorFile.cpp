#include "Pch.h"

#include "Z80VectorFile.h"

#include "../EmuTests/DemoAssets.h"
#include "../HarteTestRunner.h"





static constexpr size_t  s_kHeaderBytes      = 8;
static constexpr size_t  s_kOpcodeBytes      = 4;
static constexpr size_t  s_kStateWords       = 13;
static constexpr size_t  s_kStateFixedBytes  = 34;    // the words, seven bytes, and the RAM count
static constexpr size_t  s_kRamEntryBytes    = 3;
static constexpr size_t  s_kPortBytes        = 4;
static constexpr Word    s_kFormatVersion    = 1;





////////////////////////////////////////////////////////////////////////////////
//
//  GetGroupName
//
////////////////////////////////////////////////////////////////////////////////

const char * Z80VectorFile::GetGroupName (int group)
{
    static constexpr const char  * kNames[kGroupCount] = { "", "CB", "ED", "DD", "FD", "DD CB", "FD CB" };



    return kNames[group];
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryLoad
//
////////////////////////////////////////////////////////////////////////////////

bool Z80VectorFile::TryLoad()
{
    std::string    folder = GetHarteTestDataDir ("z80");
    std::ifstream  file;



    if (folder.empty())
    {
        m_bytes = DemoAssets::Bytes (IDR_Z80_VECTORS);
        return TryIndex();
    }

    file.open (folder + "\\z80.bin", std::ios::binary | std::ios::ate);

    if (!file.is_open())
    {
        return false;
    }

    m_fileBytes.resize ((size_t) file.tellg());
    file.seekg (0);
    file.read (reinterpret_cast<char *> (m_fileBytes.data()), (std::streamsize) m_fileBytes.size());
    m_bytes = m_fileBytes;

    return file.good() && TryIndex();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryIndex
//
//  Finds each opcode's vectors. The walk has to end exactly at the end of the
//  data, so a truncated file or a different layout isn't accepted.
//
////////////////////////////////////////////////////////////////////////////////

bool Z80VectorFile::TryIndex()
{
    size_t  offset      = s_kHeaderBytes;
    int     opcodeCount = 0;



    if (m_bytes.size() < s_kHeaderBytes ||
        memcmp (m_bytes.data(), "Z80V", 4) != 0 ||
        GetWord (4) != s_kFormatVersion)
    {
        return false;
    }

    opcodeCount = GetWord (6);

    for (int i = 0; i < opcodeCount; i++)
    {
        Opcode  entry;



        if (offset + s_kOpcodeBytes > m_bytes.size())
        {
            return false;
        }

        entry.group       = GetByte (offset);
        entry.opcode      = GetByte (offset + 1);
        entry.vectorCount = GetWord (offset + 2);
        entry.offset      = offset + s_kOpcodeBytes;
        offset            = entry.offset;

        for (int v = 0; v < entry.vectorCount; v++)
        {
            offset = SkipVector (offset);

            if (offset > m_bytes.size())
            {
                return false;
            }
        }

        if (entry.group >= kGroupCount)
        {
            return false;
        }

        m_opcodes.push_back (entry);
    }

    return offset == m_bytes.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SkipVector
//
//  The offset after the vector, which is past the end when it is cut off.
//
////////////////////////////////////////////////////////////////////////////////

size_t Z80VectorFile::SkipVector (size_t offset) const
{
    size_t  end = m_bytes.size() + 1;



    offset++;

    for (int state = 0; state < 2; state++)
    {
        if (offset + s_kStateFixedBytes > m_bytes.size())
        {
            return end;
        }

        offset += s_kStateFixedBytes + s_kRamEntryBytes * GetByte (offset + s_kStateFixedBytes - 1);
    }

    if (offset >= m_bytes.size())
    {
        return end;
    }

    return offset + 1 + s_kPortBytes * GetByte (offset);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadState
//
////////////////////////////////////////////////////////////////////////////////

void Z80VectorFile::ReadState (size_t & offset, State & state) const
{
    Z80Registers  & r                    = state.registers;
    Word          * words[s_kStateWords] = { &r.af, &r.bc, &r.de, &r.hl, &r.afAlt, &r.bcAlt, &r.deAlt,
                                             &r.hlAlt, &r.ix, &r.iy, &r.sp, &r.pc, &r.wz };
    int             ramCount             = 0;



    for (Word * word : words)
    {
        *word   = GetWord (offset);
        offset += sizeof (Word);
    }

    r.i             = GetByte (offset++);
    r.r             = GetByte (offset++);
    r.q             = GetByte (offset++);
    r.interruptMode = GetByte (offset++);
    r.iff1          = GetByte (offset++) != 0;
    r.iff2          = GetByte (offset++) != 0;
    r.isEiPending   = GetByte (offset++) != 0;
    ramCount        = GetByte (offset++);

    state.ram.clear();

    for (int i = 0; i < ramCount; i++)
    {
        state.ram.push_back ({ GetWord (offset), GetByte (offset + 2) });
        offset += s_kRamEntryBytes;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadVector
//
////////////////////////////////////////////////////////////////////////////////

void Z80VectorFile::ReadVector (size_t & offset, Vector & vector) const
{
    int  portCount = 0;



    vector.tStates = GetByte (offset++);
    ReadState (offset, vector.before);
    ReadState (offset, vector.after);

    portCount = GetByte (offset++);
    vector.ports.clear();

    for (int i = 0; i < portCount; i++)
    {
        vector.ports.push_back ({ GetWord (offset), GetByte (offset + 2), GetByte (offset + 3) != 0 });
        offset += s_kPortBytes;
    }
}
