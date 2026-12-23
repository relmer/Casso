#pragma once

#include "Pch.h"

#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "ProgramRig.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PlacedProgramRig
//
//  A ProgramRig whose //c already runs the program: the shim starts and sends
//  its Ready, and then the program is stored at its address and run, as after
//  the last page of a load over the link. Its helpers compare a drive's
//  tracks bit for bit, one bit to a byte.
//
////////////////////////////////////////////////////////////////////////////////

struct PlacedProgramRig : ProgramRig
{
    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;


    explicit PlacedProgramRig (const std::vector<Byte> & drive1 = MakeDisk()) : ProgramRig (drive1)
    {
        Place();
    }


    //  Drive 1 as after an earlier request: its motor up to speed, and
    //  with `isArmKnown`, the arm's place known to be track 0, where the
    //  emulated drive starts. Otherwise the first request waits a second of the
    //  Apple's time for the motor, and another for the arm to come to track 0
    //  from track 40. The program clears both as it starts, so this follows
    //  the host's first request.
    void  SetDriveRunning (bool isArmKnown = true)
    {
        static constexpr Word  kMotorOn = 0xC0E9;

        std::unordered_map<std::string, Word>  symbols;



        AssertSucceeded (LinkProgram::GetProgramSymbols (LinkChip::Acia, symbols));
        Assert::IsTrue (symbols.contains ("curhalf") && symbols.contains ("spinning"), L"the program has the drive's state");

        (void) machine.GetMemoryBus().ReadByte (kMotorOn);
        machine.GetCpu()->WriteByte (symbols["spinning"], 1);

        if (isArmKnown)
        {
            machine.GetCpu()->WriteByte (symbols["curhalf"], 0);
        }
    }


    //  An empty DOS 3.3 disk's sectors, built in memory.
    static std::vector<Byte>  MakeDisk()
    {
        std::vector<Byte>  bytes (NibbleFormat::kImageByteSize, 0);



        AssertSucceeded (Dos33Skeleton::Write (bytes, 254));

        return bytes;
    }


    //  The bits of a slot of an image.
    static std::vector<uint8_t>  GetSlotBits (const DiskImage & image, int slot)
    {
        std::vector<uint8_t>  bits (image.GetTrackBitCount (slot));



        for (size_t at = 0; at < bits.size(); at++)
        {
            bits[at] = image.ReadBit (slot, at);
        }

        return bits;
    }


    //  The drive's track at a quarter-track position.
    static std::vector<uint8_t>  GetTrackBits (ProgramRig & rig, int quarterTrack)
    {
        const DiskImage  * image = rig.machine.GetDiskStore().GetImage (kSlot, 0);



        return GetSlotBits (*image, image->ResolveQuarterTrack (quarterTrack));
    }


    //  Where `bits` start in `track`, which repeats, or -1.
    static ptrdiff_t  FindBits (const std::vector<uint8_t> & bits, const std::vector<uint8_t> & track)
    {
        std::vector<uint8_t>            twice = track;
        std::vector<uint8_t>::iterator  found;



        twice.insert (twice.end(), track.begin(), track.end());
        found = std::search (twice.begin(), twice.end(), bits.begin(), bits.end());

        return found == twice.end() ? -1 : found - twice.begin();
    }


private:
    void  Place()
    {
        static constexpr int     kMaxSteps   = 600;     // ten seconds of frames
        static constexpr size_t  kDrainBytes = 256;

        std::vector<Byte>  program;
        std::string        errors;
        Byte               ready[kDrainBytes] = {};
        size_t             got                = 0;
        size_t             total              = 0;
        Word               at                 = LinkProgram::kProgramAddress;



        //  The shim's Ready is read here, so that the host doesn't load the
        //  program in reply. A frame with no byte after it is its end.
        for (int step = 0; step < kMaxSteps && (total == 0 || got > 0); step++)
        {
            machine.GetRunner().RunCycles (SteppedByteStream::kStepCycles);
            AssertSucceeded (pcEnd->Read (ready, sizeof (ready), 0, got));
            total += got;
        }

        Assert::IsTrue (total > 0, L"the shim sends its Ready");

        AssertSucceeded (LinkProgram::AssembleProgram (program, errors));

        for (Byte b : program)
        {
            machine.GetCpu()->WriteByte (at++, b);
        }

        machine.GetCpu()->SetPC (LinkProgram::kProgramAddress);
    }
};
