#include "Pch.h"

#include "../UnitTest/EhmTestHelper.h"
#include "FixtureProvider.h"
#include "RealDiskFixtures.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RealDiskFixtures::SeedRealDisk
//
//  Seeds the fake platform with a real disk, so the command path is
//  exercised against material nobody here authored.
//
////////////////////////////////////////////////////////////////////////////////

void RealDiskFixtures::SeedRealDisk (
    FakeDiskFileIo  & io,
    const char      * fixture,
    const char      * asPath)
{
    FixtureProvider  fixtures;
    vector<Byte>     bytes;



    AssertSucceeded (fixtures.OpenFixture (fixture, bytes));

    io.files[asPath]  = bytes;
    io.stamps[asPath] = FileStamp { bytes.size(), 100 };
}





////////////////////////////////////////////////////////////////////////////////
//
//  RealDiskFixtures::OriginalImageBytes
//
//  The image exactly as it was seeded, kept for comparison. Read from the
//  fixture rather than from the fake, so a commit that corrupted the fake's
//  copy cannot also corrupt the oracle.
//
////////////////////////////////////////////////////////////////////////////////

vector<Byte> RealDiskFixtures::OriginalImageBytes()
{
    FixtureProvider  fixtures;
    vector<Byte>     bytes;



    AssertSucceeded (fixtures.OpenFixture ("Disks/Merlin-proDos2.23.dsk", bytes));
    Assert::IsTrue (bytes.size() > 0, L"the oracle must actually have been read");

    return bytes;
}
