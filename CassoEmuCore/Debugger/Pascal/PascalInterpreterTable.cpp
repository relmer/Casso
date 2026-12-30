#include "Pch.h"

#include "Debugger/Pascal/PascalInterpreterTable.h"
#include "Debugger/Pascal/IPascalMemory.h"





static constexpr PascalInterpreterTable::Row s_kRows[] =
{
    //  version, build, 128K, opcodes, fetch, second, error, loader, segments, counts, BASE, MP, JTAB, SEG, IPC, NP, KP
    { { PascalVersion::Apple2_10, PascalBuild::Development, false, 0xD000, 0xD245, 0,      0xD1BB, 0xE426, 0xBD9E, 0xBD1E, 0x50, 0x52, 0x54, 0x56, 0x58, 0x5A, 0x5C }, { 0x85, 0x86, 0x0A, 0xA8, 0xB9, 0x1E, 0xBD } },
    { { PascalVersion::Apple2_11, PascalBuild::Development, false, 0xD000, 0xD255, 0,      0xD1FB, 0xE4A5, 0xBD9E, 0xBD1E, 0x50, 0x52, 0x54, 0x56, 0x58, 0x5A, 0x5C }, { 0x85, 0x86, 0x0A, 0xA8, 0xB9, 0x1E, 0xBD } },
    { { PascalVersion::Apple2_12, PascalBuild::Development, false, 0xD000, 0xD266, 0,      0xD1FB, 0xE4BA, 0xBD9E, 0xBD1E, 0x50, 0x52, 0x54, 0x56, 0x58, 0x5A, 0x5C }, { 0x85, 0x90, 0x0A, 0xA8, 0xB9, 0x1E, 0xBD } },
    { { PascalVersion::Apple2_12, PascalBuild::Development, true,  0xD000, 0xD284, 0,      0xD210, 0xE77B, 0xBC9E, 0xBB9E, 0x50, 0x52, 0x54, 0x56, 0x58, 0x5A, 0x5C }, { 0x85, 0x90, 0x0A, 0xA8, 0xB9, 0x9E, 0xBB } },
    { { PascalVersion::Apple2_13, PascalBuild::Development, false, 0xD000, 0xD28F, 0xD27C, 0xD213, 0xE500, 0xBD9E, 0xBD1E, 0x50, 0x52, 0x54, 0x56, 0x58, 0x5A, 0x5C }, { 0x85, 0x90, 0x0A, 0xA8, 0xB9, 0x1E, 0xBD } },
    { { PascalVersion::Apple2_13, PascalBuild::Development, true,  0xD000, 0xD2B9, 0xD2A0, 0xD231, 0xE7CD, 0xBC9E, 0xBB9E, 0x50, 0x52, 0x54, 0x56, 0x58, 0x5A, 0x5C }, { 0x85, 0x90, 0x0A, 0xA8, 0xB9, 0x9E, 0xBB } },
    { { PascalVersion::Apple2_11, PascalBuild::RunTime,     false, 0x9600, 0x9895, 0,      0x97FB, 0xA6F6, 0x948A, 0x940A, 0x50, 0x52, 0x54, 0x56, 0x58, 0x5A, 0x5C }, { 0x85, 0x86, 0x0A, 0xA8, 0xB9, 0x0A, 0x94 } },
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalInterpreterTable::GetRows
//
////////////////////////////////////////////////////////////////////////////////

std::span<const PascalInterpreterTable::Row> PascalInterpreterTable::GetRows()
{
    return s_kRows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalInterpreterTable::Matches
//
////////////////////////////////////////////////////////////////////////////////

bool PascalInterpreterTable::Matches (const Row & row, const IPascalMemory & memory)
{
    bool  matches = true;



    for (size_t i = 0; i < kSignatureBytes && matches; i++)
    {
        Byte  value = 0;
        bool  read  = memory.TryPeekData ((Word) (row.info.loader + i), value);

        matches = read && value == row.signature[i];
    }

    return matches;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalInterpreterTable::Find
//
////////////////////////////////////////////////////////////////////////////////

const PascalInterpreterInfo * PascalInterpreterTable::Find (const IPascalMemory & memory)
{
    for (const Row & row : s_kRows)
    {
        if (Matches (row, memory))
        {
            return &row.info;
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalInterpreterTable::GetText
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalInterpreterTable::GetText (const PascalInterpreterInfo & info)
{
    std::string  text = "Pascal interpreter not in Casso's table";



    switch (info.version)
    {
        case PascalVersion::Apple2_10: text = "Apple Pascal 1.0"; break;
        case PascalVersion::Apple2_11: text = "Apple Pascal 1.1"; break;
        case PascalVersion::Apple2_12: text = "Apple Pascal 1.2"; break;
        case PascalVersion::Apple2_13: text = "Apple Pascal 1.3"; break;
        default:                                                  break;
    }

    if (info.build == PascalBuild::RunTime)
    {
        text += " run-time system";
    }

    if (info.is128K)
    {
        text += ", 128K";
    }

    return text;
}
