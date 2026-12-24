#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ExprOp
//
//  The operators of an expression in a cc65 object file.
//
////////////////////////////////////////////////////////////////////////////////

struct Cc65ExprOp
{
    static constexpr Byte  kAdd               = 0x01;
    static constexpr Byte  kSubtract          = 0x02;
    static constexpr Byte  kMultiply          = 0x03;
    static constexpr Byte  kDivide            = 0x04;
    static constexpr Byte  kModulo            = 0x05;
    static constexpr Byte  kOr                = 0x06;
    static constexpr Byte  kXor               = 0x07;
    static constexpr Byte  kAnd               = 0x08;
    static constexpr Byte  kShiftLeft         = 0x09;
    static constexpr Byte  kShiftRight        = 0x0A;
    static constexpr Byte  kEqual             = 0x0B;
    static constexpr Byte  kNotEqual          = 0x0C;
    static constexpr Byte  kLess              = 0x0D;
    static constexpr Byte  kGreater           = 0x0E;
    static constexpr Byte  kLessEqual         = 0x0F;
    static constexpr Byte  kGreaterEqual      = 0x10;
    static constexpr Byte  kBoolAnd           = 0x11;
    static constexpr Byte  kBoolOr            = 0x12;
    static constexpr Byte  kBoolXor           = 0x13;
    static constexpr Byte  kMax               = 0x14;
    static constexpr Byte  kMin               = 0x15;

    static constexpr Byte  kNegate            = 0x41;
    static constexpr Byte  kNot               = 0x42;
    static constexpr Byte  kSwap              = 0x43;
    static constexpr Byte  kBoolNot           = 0x44;
    static constexpr Byte  kBank              = 0x45;
    static constexpr Byte  kByte0             = 0x48;
    static constexpr Byte  kByte1             = 0x49;
    static constexpr Byte  kByte2             = 0x4A;
    static constexpr Byte  kByte3             = 0x4B;
    static constexpr Byte  kWord0             = 0x4C;
    static constexpr Byte  kWord1             = 0x4D;
    static constexpr Byte  kFarAddress        = 0x4E;
    static constexpr Byte  kDword             = 0x4F;
    static constexpr Byte  kNearAddress       = 0x50;
};
