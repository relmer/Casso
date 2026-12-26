#include "Pch.h"

#include "CassoLink/Diagnostics/TestDiskId.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/Diagnostics/DiagnosticCatalogModel.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskId::TestDiskId
//
////////////////////////////////////////////////////////////////////////////////

TestDiskId::TestDiskId (const KnownDisk & lastDisk)
    : m_lastDisk (lastDisk),
      m_id       (Make())
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskId::Choose
//
//  The first check sets the ID. A later check of the run writes the same ID
//  to its request.
//
////////////////////////////////////////////////////////////////////////////////

bool TestDiskId::Choose (
    const DiskCheckResult                  & result,
    Byte                                     command,
    std::vector<Byte>                      & ioRequest,
    IDiskCheckPrompt                       & prompt,
    const IDiskCheckPrompt::KeepWaitingFn  & keepWaiting)
{
    DiskId          lastId     = {};
    bool            hasLast    = TryParse (m_lastDisk.id, lastId);
    bool            hasId      = command == CassoLinkCodec::kDriveTestVerify && ioRequest.size() >= TrackVerifyTest::kRequestSize;
    SameDiskAnswer  answer     = SameDiskAnswer::Different;



    if (!m_isChosen && result.hasDiskId)
    {
        m_id = result.diskId;
    }
    else if (!m_isChosen && hasLast && IsPromptNeeded (result))
    {
        answer = prompt.AskSameDisk (GetPromptText (m_lastDisk.label), keepWaiting);
        m_id   = (answer == SameDiskAnswer::Same) ? lastId : m_id;
    }

    if (answer == SameDiskAnswer::Canceled)
    {
        return false;
    }

    m_isChosen = true;

    if (hasId)
    {
        std::copy (m_id.begin(), m_id.end(), ioRequest.begin() + (ptrdiff_t) TrackVerifyTest::kRequestDiskId);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskId::IsPromptNeeded
//
//  A disk with no address fields, or with fields of an unknown format, whose
//  ID sector didn't read. It may be the last disk with a bad spot there, or a
//  new one. A last disk that has no ID on it yet can be any disk with no ID.
//
////////////////////////////////////////////////////////////////////////////////

bool TestDiskId::IsPromptNeeded (const DiskCheckResult & result) const
{
    bool  isUnknown = result.IsBlank() || result.format == DiskCheckFormat::Unknown;



    return m_lastDisk.isByName || (isUnknown && !result.isIdSectorRead);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskId::GetText
//
////////////////////////////////////////////////////////////////////////////////

std::string TestDiskId::GetText() const
{
    return m_isChosen ? ToText (m_id) : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskId::Make
//
//  A random ID. Its first byte is never 0, so the ID is never all zeros,
//  which the Apple doesn't take as an ID.
//
////////////////////////////////////////////////////////////////////////////////

DiskId TestDiskId::Make()
{
    DiskId              diskId;
    std::random_device  source;



    for (Byte & value : diskId)
    {
        value = (Byte) source();
    }

    diskId[0] |= 1;

    return diskId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskId::ToText
//
////////////////////////////////////////////////////////////////////////////////

std::string TestDiskId::ToText (const DiskId & id)
{
    std::string  text;



    for (Byte value : id)
    {
        text += std::format ("{:02X}", value);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskId::TryParse
//
//  False for text that isn't 32 hex digits.
//
////////////////////////////////////////////////////////////////////////////////

bool TestDiskId::TryParse (const std::string & text, DiskId & outId)
{
    constexpr int  kHexBase   = 16;
    constexpr int  kHexDigits = 2;
    bool           isValid    = text.size() == TestDisk::kIdHexLength;



    outId = {};

    for (size_t index = 0; index < outId.size() && isValid; index++)
    {
        const char              * first  = text.data() + index * kHexDigits;
        std::from_chars_result    result = std::from_chars (first, first + kHexDigits, outId[index], kHexBase);



        isValid = result.ec == std::errc() && result.ptr == first + kHexDigits;
    }

    return isValid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskId::GetPromptText
//
////////////////////////////////////////////////////////////////////////////////

std::string TestDiskId::GetPromptText (const std::string & label)
{
    return std::format ("Casso Explorer can't read the ID on this disk. Is it the same disk as \"{}\"?", label);
}
