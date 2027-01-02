#include "Pch.h"

#include "Machines/Apple2/Common/UltimaFields.h"
#include "Machines/Apple2/Common/Ultima1981Save.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFields::IsText
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaFields::IsText (UltimaField::Encoding encoding)
{
    return encoding == UltimaField::Encoding::Text || encoding == UltimaField::Encoding::HighText || encoding == UltimaField::Encoding::HighTextEnd;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFields::GetByteCount
//
////////////////////////////////////////////////////////////////////////////////

size_t UltimaFields::GetByteCount (const UltimaField & field)
{
    constexpr size_t  kWordBytes  = 2;
    constexpr size_t  kFloatBytes = 5;



    switch (field.encoding)
    {
        case UltimaField::Encoding::Word:
        case UltimaField::Encoding::Bcd2:
            return kWordBytes;

        case UltimaField::Encoding::Float:
            return kFloatBytes;

        case UltimaField::Encoding::Text:
        case UltimaField::Encoding::HighText:
        case UltimaField::Encoding::HighTextEnd:
            return field.textBytes;

        default:
            return 1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFields::GetMost
//
////////////////////////////////////////////////////////////////////////////////

int64_t UltimaFields::GetMost (UltimaField::Encoding encoding)
{
    constexpr int64_t  kMostBcd1   = 99;
    constexpr int64_t  kMostBcd2   = 9999;
    constexpr int64_t  kMostLetter = 0x7F;



    switch (encoding)
    {
        case UltimaField::Encoding::Word:
            return std::numeric_limits<Word>::max();

        case UltimaField::Encoding::Bcd1:
            return kMostBcd1;

        case UltimaField::Encoding::Bcd2:
            return kMostBcd2;

        case UltimaField::Encoding::Float:
            return std::numeric_limits<uint32_t>::max();

        case UltimaField::Encoding::Letter:
            return kMostLetter;

        case UltimaField::Encoding::Bit:
        case UltimaField::Encoding::Flag:
            return 1;

        default:
            return std::numeric_limits<Byte>::max();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFields::IsInBuffer
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaFields::IsInBuffer (size_t bufferBytes, const UltimaField & field)
{
    return field.offset <= bufferBytes && bufferBytes - field.offset >= GetByteCount (field);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFields::ReadBcd
//
//  Binary-coded decimal, the high byte first. A digit above 9 fails with
//  ERROR_INVALID_DATA. `outValue` is then the number the save decoders
//  display for the same bytes: 1A as 20.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UltimaFields::ReadBcd (std::span<const Byte> bytes, int64_t & outValue)
{
    HRESULT  hr      = S_OK;
    bool     isValid = true;



    outValue = 0;

    for (Byte b : bytes)
    {
        int  high = b >> kNibble;
        int  low  = b & kLowMask;

        isValid  = isValid && high < kTen && low < kTen;
        outValue = outValue * kHundred + high * kTen + low;
    }

    CBREx (isValid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFields::ReadFloat
//
//  An Applesoft number without its fraction. One too large for `outValue`
//  fails.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UltimaFields::ReadFloat (std::span<const Byte> bytes, int64_t & outValue)
{
    constexpr double  kLimit = (double) std::numeric_limits<int64_t>::max();
    HRESULT           hr     = S_OK;
    double            value  = Ultima1981Save::ReadFloat (bytes, 0);



    CBREx (value > -kLimit && value < kLimit, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outValue = (int64_t) value;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFields::Read
//
//  The field's value as a whole number: a letter's ASCII code without the high
//  bit, 0 or 1 for a bit or a flag, and the entry's number for an index. Fails with
//  ERROR_HANDLE_EOF for a field past the end of the buffer, and with
//  ERROR_INVALID_DATA for bytes that aren't a number in the field's encoding.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UltimaFields::Read (std::span<const Byte> buffer, const UltimaField & field, int64_t & outValue)
{
    HRESULT                hr         = S_OK;
    bool                   isText     = IsText     (field.encoding);
    bool                   isInBuffer = IsInBuffer (buffer.size(), field);
    std::span<const Byte>  bytes;



    outValue = 0;

    CBRAEx (!isText,    E_INVALIDARG);
    CBREx  (isInBuffer, HRESULT_FROM_WIN32 (ERROR_HANDLE_EOF));

    bytes = buffer.subspan (field.offset, GetByteCount (field));

    switch (field.encoding)
    {
        case UltimaField::Encoding::Word:
            outValue = bytes[0] | (bytes[1] << kByteBits);
            break;

        case UltimaField::Encoding::Bcd1:
        case UltimaField::Encoding::Bcd2:
            hr = ReadBcd (bytes, outValue);
            CHR (hr);
            break;

        case UltimaField::Encoding::Float:
            hr = ReadFloat (bytes, outValue);
            CHR (hr);
            break;

        case UltimaField::Encoding::Letter:
            outValue = bytes[0] & ~kHighBit;
            break;

        case UltimaField::Encoding::Bit:
            CBRAEx (field.bit >= 0 && field.bit < kByteBits, E_INVALIDARG);
            outValue = (bytes[0] >> field.bit) & 1;
            break;

        case UltimaField::Encoding::Mask:
            outValue = bytes[0] & field.mask;
            break;

        case UltimaField::Encoding::Flag:
            outValue = bytes[0] != 0 ? 1 : 0;
            break;

        default:
            outValue = bytes[0];
            break;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFields::Write
//
//  Changes only the field's bytes, and for a bit only that bit. After a failure
//  the buffer is as it was. Fails for a field whose place isn't confirmed, a
//  field past the end of the buffer, and a value the encoding can't store. The
//  field's range isn't checked here, since a value outside of it can be the one
//  already on the disk.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UltimaFields::Write (std::span<Byte> buffer, const UltimaField & field, int64_t value)
{
    constexpr Byte   kFlagSet   = 0xFF;
    HRESULT          hr         = S_OK;
    bool             isText     = IsText     (field.encoding);
    bool             isInBuffer = IsInBuffer (buffer.size(), field);
    int64_t          most       = GetMost    (field.encoding);
    std::span<Byte>  bytes;
    Byte             mask       = 0;



    CBRAEx (!isText,                     E_INVALIDARG);
    CBREx  (field.isConfirmed,           HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));
    CBREx  (isInBuffer,                  HRESULT_FROM_WIN32 (ERROR_HANDLE_EOF));
    CBREx  (value >= 0 && value <= most, HRESULT_FROM_WIN32 (ERROR_ARITHMETIC_OVERFLOW));

    bytes = buffer.subspan (field.offset, GetByteCount (field));

    switch (field.encoding)
    {
        case UltimaField::Encoding::Word:
            bytes[0] = (Byte) value;
            bytes[1] = (Byte) (value >> kByteBits);
            break;

        case UltimaField::Encoding::Bcd1:
        case UltimaField::Encoding::Bcd2:
            WriteBcd (bytes, value);
            break;

        case UltimaField::Encoding::Float:
            hr = Ultima1981Save::WriteFloat (bytes, 0, value);
            CHRA (hr);
            break;

        case UltimaField::Encoding::Letter:
            bytes[0] = (Byte) (value | kHighBit);
            break;

        case UltimaField::Encoding::Bit:
            CBRAEx (field.bit >= 0 && field.bit < kByteBits, E_INVALIDARG);
            mask     = (Byte) (1 << field.bit);
            bytes[0] = (Byte) (value != 0 ? bytes[0] | mask : bytes[0] & ~mask);
            break;

        case UltimaField::Encoding::Mask:
            CBREx ((value & ~(int64_t) field.mask) == 0, HRESULT_FROM_WIN32 (ERROR_ARITHMETIC_OVERFLOW));
            bytes[0] = (Byte) ((bytes[0] & ~field.mask) | value);
            break;

        case UltimaField::Encoding::Flag:
            bytes[0] = value != 0 ? kFlagSet : 0;
            break;

        default:
            bytes[0] = (Byte) value;
            break;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFields::ReadText
//
//  The characters up to a zero, the end of the field, or in HighTextEnd the
//  first one with the high bit clear.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UltimaFields::ReadText (std::span<const Byte> buffer, const UltimaField & field, std::wstring & outText)
{
    HRESULT  hr         = S_OK;
    bool     isText     = IsText     (field.encoding);
    bool     isInBuffer = IsInBuffer (buffer.size(), field);



    outText.clear();

    CBRAEx (isText,     E_INVALIDARG);
    CBREx  (isInBuffer, HRESULT_FROM_WIN32 (ERROR_HANDLE_EOF));

    for (Byte b : buffer.subspan (field.offset, field.textBytes))
    {
        if (b == 0)
        {
            break;
        }

        outText += (wchar_t) (field.encoding == UltimaField::Encoding::Text ? b : b & ~kHighBit);

        if (field.encoding == UltimaField::Encoding::HighTextEnd && (b & kHighBit) == 0)
        {
            break;
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFields::WriteText
//
//  Writes every byte of the field, with zeros after the text. After a failure
//  the buffer is as it was. Fails for a field whose place isn't confirmed, a
//  field past the end of the buffer, text longer than the field, and a
//  character that isn't printable ASCII.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UltimaFields::WriteText (std::span<Byte> buffer, const UltimaField & field, std::wstring_view text)
{
    HRESULT          hr          = S_OK;
    bool             isText      = IsText      (field.encoding);
    bool             isInBuffer  = IsInBuffer  (buffer.size(), field);
    bool             isFitting   = text.size() <= field.textBytes;
    bool             isPrintable = std::all_of (text.begin(), text.end(), [] (wchar_t ch) { return ch >= L' ' && ch <= L'~'; });
    Byte             highBit     = field.encoding == UltimaField::Encoding::Text ? (Byte) 0 : kHighBit;
    std::span<Byte>  bytes;



    CBRAEx (isText,            E_INVALIDARG);
    CBREx  (field.isConfirmed, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));
    CBREx  (isInBuffer,        HRESULT_FROM_WIN32 (ERROR_HANDLE_EOF));
    CBREx  (isFitting,         HRESULT_FROM_WIN32 (ERROR_ARITHMETIC_OVERFLOW));
    CBREx  (isPrintable,       HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    bytes = buffer.subspan (field.offset, field.textBytes);
    std::fill (bytes.begin(), bytes.end(), (Byte) 0);

    for (size_t i = 0; i < text.size(); i++)
    {
        bytes[i] = (Byte) (text[i] | highBit);
    }

    if (field.encoding == UltimaField::Encoding::HighTextEnd && !text.empty())
    {
        bytes[text.size() - 1] &= (Byte) ~kHighBit;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFields::WriteBcd
//
////////////////////////////////////////////////////////////////////////////////

void UltimaFields::WriteBcd (std::span<Byte> bytes, int64_t value)
{
    for (size_t i = bytes.size(); i > 0; i--)
    {
        int  pair = (int) (value % kHundred);

        bytes[i - 1] = (Byte) (((pair / kTen) << kNibble) | (pair % kTen));
        value       /= kHundred;
    }
}





