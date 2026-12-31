#include "Pch.h"

#include "Core/Z80StateSection.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Z80/CpuZ80.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80StateSection::Save
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Z80StateSection::Save (StateWriter & writer, const CpuZ80 & cpu)
{
    Z80State              state     = cpu.GetState();
    const Z80Registers  & registers = state.registers;



    writer.BeginSection (kStateTag, kStateVersion);

    for (Word pair : { registers.af,    registers.bc,    registers.de,    registers.hl,
                       registers.afAlt, registers.bcAlt, registers.deAlt, registers.hlAlt,
                       registers.ix,    registers.iy,    registers.sp,    registers.pc, registers.wz })
    {
        writer.WriteWord (pair);
    }

    writer.WriteByte   (registers.i);
    writer.WriteByte   (registers.r);
    writer.WriteByte   (registers.q);
    writer.WriteByte   (registers.interruptMode);
    writer.WriteBool   (registers.iff1);
    writer.WriteBool   (registers.iff2);
    writer.WriteBool   (registers.isHalted);
    writer.WriteBool   (registers.isEiPending);
    writer.WriteByte   (state.pendingPrefix);
    writer.WriteUInt64 (state.totalTStates);
    writer.WriteBool   (state.isIntAsserted);
    writer.WriteBool   (state.isNmiAsserted);
    writer.WriteBool   (state.isNmiPending);
    writer.WriteBool   (state.isIff2InParity);

    return writer.EndSection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80StateSection::Load
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Z80StateSection::Load (StateReader & reader, CpuZ80 & cpu)
{
    HRESULT         hr        = S_OK;
    uint16_t        version   = 0;
    Z80State        state;
    Z80Registers  & registers = state.registers;
    bool            isPrefix  = false;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    for (Word * pair : { &registers.af,    &registers.bc,    &registers.de,    &registers.hl,
                         &registers.afAlt, &registers.bcAlt, &registers.deAlt, &registers.hlAlt,
                         &registers.ix,    &registers.iy,    &registers.sp,    &registers.pc, &registers.wz })
    {
        reader.ReadWord (*pair);
    }

    reader.ReadByte   (registers.i);
    reader.ReadByte   (registers.r);
    reader.ReadByte   (registers.q);
    reader.ReadByte   (registers.interruptMode);
    reader.ReadBool   (registers.iff1);
    reader.ReadBool   (registers.iff2);
    reader.ReadBool   (registers.isHalted);
    reader.ReadBool   (registers.isEiPending);
    reader.ReadByte   (state.pendingPrefix);
    reader.ReadUInt64 (state.totalTStates);
    reader.ReadBool   (state.isIntAsserted);
    reader.ReadBool   (state.isNmiAsserted);
    reader.ReadBool   (state.isNmiPending);
    reader.ReadBool   (state.isIff2InParity);

    hr = reader.EndSection();
    CHR (hr);

    isPrefix = state.pendingPrefix == 0 || state.pendingPrefix == kPrefixDd || state.pendingPrefix == kPrefixFd;
    CBREx (isPrefix, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (registers.interruptMode <= kLastInterrupt, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    cpu.SetState (state);

Error:
    return hr;
}
