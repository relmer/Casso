#include "Pch.h"

#include "Debugger/CSoftRegisters.h"
#include "Debugger/IDebugTarget.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CSoftRegisters::TryRead
//
////////////////////////////////////////////////////////////////////////////////

bool CSoftRegisters::TryRead (const IDebugTarget & target, const CRegisterMap & map, Bytes & out)
{
    Word  rc0    = map.GetRc0();
    bool  isRead = true;



    for (size_t i = 0; i < kRcCount && isRead; i++)
    {
        isRead = target.TryPeek ((Word) (rc0 + i), out[i]);
    }

    return isRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CSoftRegisters::TryReadRegister
//
//  An RS register is the pair of bytes at its address, low byte first.
//
////////////////////////////////////////////////////////////////////////////////

bool CSoftRegisters::TryReadRegister (const IDebugTarget & target, const CRegisterMap & map, const CRegister & reg, Word & value)
{
    Word  address = 0;
    Byte  low     = 0;
    Byte  high    = 0;
    bool  isRead  = false;



    if ((reg.kind == CRegisterKind::Rc || reg.kind == CRegisterKind::Rs) && map.TryGetAddress (reg, address))
    {
        isRead = target.TryPeek (address, low);
        value  = low;

        if (isRead && reg.kind == CRegisterKind::Rs)
        {
            isRead = target.TryPeek ((Word) (address + 1), high);
            value  = (Word) (low | (high << kBitsPerByte));
        }
    }

    return isRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CSoftRegisters::TryReadNamed
//
////////////////////////////////////////////////////////////////////////////////

bool CSoftRegisters::TryReadNamed (const IDebugTarget & target, const CRegisterMap & map, std::string_view name, Word & value)
{
    CRegister  reg;



    return CRegisterMap::TryParseName (name, reg) && TryReadRegister (target, map, reg, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CSoftRegisters::TryWriteRegister
//
////////////////////////////////////////////////////////////////////////////////

bool CSoftRegisters::TryWriteRegister (IDebugTarget & target, const CRegisterMap & map, const CRegister & reg, Word value)
{
    Word  address   = 0;
    bool  isWritten = false;



    if ((reg.kind == CRegisterKind::Rc || reg.kind == CRegisterKind::Rs) && map.TryGetAddress (reg, address))
    {
        isWritten = target.TryPoke (address, (Byte) (value & kByteMask));

        if (isWritten && reg.kind == CRegisterKind::Rs)
        {
            isWritten = target.TryPoke ((Word) (address + 1), (Byte) (value >> kBitsPerByte));
        }
    }

    return isWritten;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CSoftRegisters::GetPair
//
////////////////////////////////////////////////////////////////////////////////

Word CSoftRegisters::GetPair (const Bytes & bytes, size_t index)
{
    return (Word) (bytes[index * 2] | (bytes[index * 2 + 1] << kBitsPerByte));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CSoftRegisters::IsWordName
//
////////////////////////////////////////////////////////////////////////////////

bool CSoftRegisters::IsWordName (std::string_view name)
{
    CRegister  reg;



    return CRegisterMap::TryParseName (name, reg) && reg.kind == CRegisterKind::Rs;
}
