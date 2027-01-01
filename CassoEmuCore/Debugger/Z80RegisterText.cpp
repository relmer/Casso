#include "Pch.h"

#include "Debugger/Z80RegisterText.h"

#include "Z80/Z80RegisterNames.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80RegisterText::GetLines
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> Z80RegisterText::GetLines (const Z80Registers & registers, const std::string & only)
{
    static constexpr Word     kMostByte = 0xFF;
    const Z80Registers      & r         = registers;
    Word                      value     = 0;
    Word                      most      = 0;



    if (!only.empty() && Z80RegisterNames::TryGet (registers, only, value))
    {
        most = Z80RegisterNames::GetMost (only);

        return { (most > kMostByte)  ? std::format ("{}:{:04X}", only, value)
               : (most == kMostByte) ? std::format ("{}:{:02X}", only, value)
               :                       std::format ("{}:{}",     only, value) };
    }

    return
    {
        std::format ("AF:{:04X} BC:{:04X} DE:{:04X} HL:{:04X} IX:{:04X} IY:{:04X} SP:{:04X} PC:{:04X}  {}",
                     r.af, r.bc, r.de, r.hl, r.ix, r.iy, r.sp, r.pc, Z80RegisterNames::FormatFlags ((Byte) r.af)),
        std::format ("AF':{:04X} BC':{:04X} DE':{:04X} HL':{:04X} I:{:02X} R:{:02X} IM:{} IFF1:{} IFF2:{}",
                     r.afAlt, r.bcAlt, r.deAlt, r.hlAlt, r.i, r.r, r.interruptMode, r.iff1 ? 1 : 0, r.iff2 ? 1 : 0),
    };
}
