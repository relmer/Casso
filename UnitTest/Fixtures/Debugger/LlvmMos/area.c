/* A second compilation unit for the calls program. */

#include <stdint.h>

static unsigned int count;

__attribute__((noinline)) unsigned int areaOf (uint8_t w, uint8_t h)
{
    unsigned int result = (unsigned int) w * h;

    ++count;

    return result;
}

__attribute__((noinline)) unsigned int areaCount (void)
{
    return count;
}
