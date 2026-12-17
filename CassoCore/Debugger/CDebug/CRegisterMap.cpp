#include "Pch.h"

#include "Debugger/CDebug/CRegisterMap.h"
#include "Debugger/CDebug/ElfImage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  GetRegister
//
//  The register for a DWARF register number, or Unmapped for a number
//  outside llvm-mos's table.
//
////////////////////////////////////////////////////////////////////////////////

CRegister CRegisterMap::GetRegister (uint32_t dwarfNumber)
{
    CRegister  reg;



    if (dwarfNumber <= kDwarfP)
    {
        reg.kind = dwarfNumber == kDwarfA ? CRegisterKind::A :
                   dwarfNumber == kDwarfX ? CRegisterKind::X :
                   dwarfNumber == kDwarfY ? CRegisterKind::Y :
                                            CRegisterKind::P;
    }
    else if (dwarfNumber >= kDwarfLsbOffset + kDwarfA && dwarfNumber <= kDwarfLsbOffset + kDwarfY)
    {
        reg       = GetRegister (dwarfNumber - kDwarfLsbOffset);
        reg.isBit = true;
    }
    else if (dwarfNumber == kDwarfFlagC || dwarfNumber == kDwarfFlagZ || dwarfNumber == kDwarfFlagV || dwarfNumber == kDwarfFlagN)
    {
        reg.kind  = CRegisterKind::P;
        reg.isBit = true;
        reg.bit   = dwarfNumber == kDwarfFlagC ? kFlagBitC :
                    dwarfNumber == kDwarfFlagZ ? kFlagBitZ :
                    dwarfNumber == kDwarfFlagV ? kFlagBitV :
                                                 kFlagBitN;
    }
    else if (dwarfNumber >= kDwarfRcBase && dwarfNumber < kDwarfRcBase + kRcCount)
    {
        reg.kind  = CRegisterKind::Rc;
        reg.index = dwarfNumber - kDwarfRcBase;
    }
    else if (dwarfNumber >= kDwarfRcLsbBase && dwarfNumber < kDwarfRcLsbBase + kRcCount)
    {
        reg.kind  = CRegisterKind::Rc;
        reg.index = dwarfNumber - kDwarfRcLsbBase;
        reg.isBit = true;
    }
    else if (dwarfNumber >= kDwarfRsBase && dwarfNumber < kDwarfRsBase + kRsCount)
    {
        reg.kind  = CRegisterKind::Rs;
        reg.index = dwarfNumber - kDwarfRsBase;
    }

    return reg;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSize
//
//  A register's size in bytes: 2 for RS, 1 for the rest. A 1-bit register
//  reads as one byte, 0 or 1.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t CRegisterMap::GetSize (const CRegister & reg)
{
    return reg.kind == CRegisterKind::Rs && !reg.isBit ? (uint32_t) sizeof (Word) : (uint32_t) sizeof (Byte);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetName
//
////////////////////////////////////////////////////////////////////////////////

std::string CRegisterMap::GetName (const CRegister & reg)
{
    std::string  name;



    switch (reg.kind)
    {
        case CRegisterKind::A:  name = "A";                               break;
        case CRegisterKind::X:  name = "X";                               break;
        case CRegisterKind::Y:  name = "Y";                               break;
        case CRegisterKind::P:  name = "P";                               break;
        case CRegisterKind::Rc: name = std::format ("RC{}", reg.index);   break;
        case CRegisterKind::Rs: name = std::format ("RS{}", reg.index);   break;
        default:                                                          break;
    }

    if (reg.isBit && !name.empty())
    {
        name += std::format (".{}", reg.bit);
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryParseName
//
//  RC0-RC31 and RS0-RS15, spelled in upper case with no leading zero.
//
////////////////////////////////////////////////////////////////////////////////

bool CRegisterMap::TryParseName (std::string_view name, CRegister & reg)
{
    bool              isRs    = name.starts_with ("RS");
    bool              isRc    = name.starts_with ("RC");
    std::string_view  digits  = (isRs || isRc) ? name.substr (2) : std::string_view();
    uint32_t          index   = 0;
    uint32_t          limit   = isRs ? kNamedRsCount : kNamedRcCount;
    bool              isValid = false;



    isValid = !digits.empty() && (digits.size() == 1 || digits[0] != '0') &&
              std::from_chars (digits.data(), digits.data() + digits.size(), index).ptr == digits.data() + digits.size() &&
              index < limit;

    if (isValid)
    {
        reg.kind  = isRs ? CRegisterKind::Rs : CRegisterKind::Rc;
        reg.index = index;
    }

    return isValid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrySetRc0FromElf
//
////////////////////////////////////////////////////////////////////////////////

bool CRegisterMap::TrySetRc0FromElf (const ElfImage & elf)
{
    const ElfSymbol  * symbol = elf.FindSymbol ("__rc0");



    m_rc0 = symbol != nullptr ? (Word) symbol->value : kDefaultRc0;
    return symbol != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryGetAddress
//
////////////////////////////////////////////////////////////////////////////////

bool CRegisterMap::TryGetAddress (const CRegister & reg, Word & address) const
{
    if (reg.kind == CRegisterKind::Rc)
    {
        address = (Word) (m_rc0 + reg.index);
        return true;
    }

    if (reg.kind == CRegisterKind::Rs)
    {
        address = (Word) (m_rc0 + reg.index * sizeof (Word));
        return true;
    }

    return false;
}
