#include "Pch.h"

#include "Machines/Apple2/Common/MemoryExpansionFirmware.h"
#include "Assembler.h"
#include "Cpu.h"
#include "InstructionSetProvider.h"

#include "MemoryExpansion.s.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Build
//
//  The source ends at $CF00, so the assembled bytes run from the slot page
//  through the end of the card's expansion ROM. The bytes between the two are
//  other slots' pages and are dropped.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MemoryExpansionFirmware::Build (int slot, int memoryKB, std::string & outErrors)
{
    constexpr int     kLinesAhead = 2;
    constexpr int     kBankKB     = 64;
    static const Cpu  s_cpu;
    HRESULT           hr          = S_OK;
    std::string       source (reinterpret_cast<const char *> (s_kMemoryExpansionSource), sizeof (s_kMemoryExpansionSource) - 1);
    std::string       text        = std::format ("SLOT = {}\nBANKS = {}\n", slot, memoryKB / kBankKB) + source;
    Assembler         assembler (InstructionSetProvider (s_cpu.GetInstructionSet()));
    AssemblyResult    result;
    Word              slotStart   = static_cast<Word> (kSlotPages + slot * kSlotPageSize);
    size_t            romOffset   = kExpansionRomStart - slotStart;
    bool              isPlaced    = false;



    m_slotPage.clear();
    m_expansionRom.clear();
    outErrors.clear();

    CBRAEx (slot >= 1 && slot <= 7, E_INVALIDARG);

    result = assembler.Assemble (text);

    for (const AssemblyError & error : result.errors)
    {
        outErrors += std::format ("line {}: {}\n", error.lineNumber - kLinesAhead, error.message);
    }

    CBREx (result.success, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    isPlaced = result.startAddress == slotStart && result.bytes.size() == romOffset + kExpansionRomSize;
    CBREx (isPlaced, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    m_slotPage.assign     (result.bytes.begin(), result.bytes.begin() + kSlotPageSize);
    m_expansionRom.assign (result.bytes.begin() + romOffset, result.bytes.end());

Error:
    return hr;
}
