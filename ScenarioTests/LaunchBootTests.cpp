#include "Pch.h"

#include "LaunchBootRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchBootScenarioTests
//
//  A 3.5-inch image opened on a //c as `--launch` opens it, in a UniDisk 3.5
//  on the disk port. The //c's ROM waits for a disk in the internal drive
//  before it starts the UniDisk, which is why these are here and not beside
//  the other models in the unit suite's LaunchBootTests.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (LaunchBootScenarioTests)
{
public:

    TEST_METHOD (An800KDisk_BootsOnTheIIc)
    {
        LaunchBootRig::Boot800K ("Apple2c");
    }


    TEST_METHOD (A35InchWoz_BootsOnTheIIc)
    {
        LaunchBootRig::BootWoz ("Apple2c");
    }
};
