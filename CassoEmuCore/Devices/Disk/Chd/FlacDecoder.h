#pragma once

#include "Pch.h"

class ChdBitReader;





////////////////////////////////////////////////////////////////////////////////
//
//  FlacDecoder
//
//  A FLAC frame decoder written from the FLAC format specification (RFC
//  9639), for the frames libFLAC writes: constant, verbatim, fixed and LPC
//  subframes, wasted bits, residuals in Rice partitions with escapes, and
//  the stereo modes. The stream is frames only, with no `fLaC` marker or
//  metadata, as in a CHD file's `flac` hunks. Each frame's header has its
//  size; the samples are 16 bits.
//
////////////////////////////////////////////////////////////////////////////////

class FlacDecoder
{
public:
    //  `outSamples` is interleaved, one per channel for each of its
    //  `outSamples.size() / channels` frames, and is filled.
    static HRESULT  Decode (std::span<const Byte> in, int channels, std::span<int16_t> outSamples);

private:
    static constexpr int  kSampleBits = 16;
    static constexpr int  kStereo     = 2;
    static constexpr int  kLeftSide   = 8;
    static constexpr int  kSideRight  = 9;
    static constexpr int  kMidSide    = 10;

    using Channel = std::vector<int32_t>;

    struct FrameHeader
    {
        uint32_t  blockSize  = 0;
        int       assignment = 0;
        int       sampleBits = 0;
    };

    static HRESULT  ReadFrameHeader  (ChdBitReader & reader, FrameHeader & outHeader);
    static HRESULT  SkipCodedNumber  (ChdBitReader & reader);
    static HRESULT  ReadSubframe     (ChdBitReader & reader, uint32_t blockSize, int sampleBits, Channel & outSamples);
    static HRESULT  ReadFixed        (ChdBitReader & reader, int order, int sampleBits, Channel & ioSamples);
    static HRESULT  ReadLpc          (ChdBitReader & reader, int order, int sampleBits, Channel & ioSamples);
    static HRESULT  ReadResidual     (ChdBitReader & reader, int order, Channel & ioSamples, std::vector<int32_t> & outResidual);
    static void     Decorrelate      (int assignment, std::vector<Channel> & ioChannels);
    static int32_t  ReadSigned       (ChdBitReader & reader, int bits);
    static uint32_t ReadUnary        (ChdBitReader & reader);
};
