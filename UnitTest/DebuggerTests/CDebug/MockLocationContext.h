#pragma once

#include "Debugger/CDebug/CRegisterMap.h"
#include "Debugger/CDebug/ICLocationContext.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MockLocationContext
//
//  Registers, 64 KB of memory, and a frame base, all set directly by tests.
//  RC and RS registers read from memory at their CRegisterMap address; a
//  register listed in unavailable fails, as a caller's register with no
//  history does.
//
////////////////////////////////////////////////////////////////////////////////

class MockLocationContext : public ICLocationContext
{
public:
    Byte                       a          = 0;
    Byte                       x          = 0;
    Byte                       y          = 0;
    Byte                       p          = 0;
    std::vector<Byte>          memory     = std::vector<Byte> (0x10000, 0);
    std::optional<uint32_t>    frameBase;
    std::set<CRegisterKind>    unavailable;
    CRegisterMap               map;

    bool TryReadRegister (const CRegister & reg, uint32_t & value) const override
    {
        Word  address = 0;



        if (!reg.IsMapped() || unavailable.contains (reg.kind))
        {
            return false;
        }

        switch (reg.kind)
        {
            case CRegisterKind::A: value = a; break;
            case CRegisterKind::X: value = x; break;
            case CRegisterKind::Y: value = y; break;
            case CRegisterKind::P: value = p; break;

            default:
                map.TryGetAddress (reg, address);
                value = reg.kind == CRegisterKind::Rs ? (uint32_t) (memory[address] | (memory[address + 1] << 8)) : memory[address];
                break;
        }

        if (reg.isBit)
        {
            value = (value >> reg.bit) & 1;
        }

        return true;
    }

    bool TryReadMemory (uint32_t address, Byte & value) const override
    {
        if (address >= memory.size())
        {
            return false;
        }

        value = memory[address];
        return true;
    }

    bool TryGetFrameBase (uint32_t & value) const override
    {
        if (!frameBase.has_value())
        {
            return false;
        }

        value = *frameBase;
        return true;
    }

    void SetWord (uint32_t address, Word value)
    {
        memory[address]     = (Byte) value;
        memory[address + 1] = (Byte) (value >> 8);
    }
};
