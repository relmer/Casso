/* Bounce a ball around the text screen and count the bounces. */

#include <stdint.h>

struct ball
{
    uint8_t x;
    uint8_t y;
    int8_t  dx;
    int8_t  dy;
};

static const uint16_t rowBase[24] =
{
    0x400, 0x480, 0x500, 0x580, 0x600, 0x680, 0x700, 0x780,
    0x428, 0x4A8, 0x528, 0x5A8, 0x628, 0x6A8, 0x728, 0x7A8,
    0x450, 0x4D0, 0x550, 0x5D0, 0x650, 0x6D0, 0x750, 0x7D0,
};

unsigned int bounces;

static void put (uint8_t x, uint8_t y, char c)
{
    volatile char * row = (volatile char *) rowBase[y];

    row[x] = c | 0x80;
}

static void draw (const struct ball * b, char c)
{
    put (b->x, b->y, c);
}

static void step (struct ball * b)
{
    int hitX = (b->x == 0 && b->dx < 0) || (b->x == 39 && b->dx > 0);
    int hitY = (b->y == 1 && b->dy < 0) || (b->y == 23 && b->dy > 0);

    if (hitX)
    {
        b->dx = -b->dx;
        ++bounces;
    }

    if (hitY)
    {
        b->dy = -b->dy;
        ++bounces;
    }

    b->x += b->dx;
    b->y += b->dy;
}

static void pause (void)
{
    for (volatile unsigned int i = 0; i < 400; ++i)
    {
    }
}

static void showCount (unsigned int n)
{
    char digits[5];
    int  count = 0;

    do
    {
        digits[count++] = '0' + n % 10;
        n /= 10;
    } while (n != 0);

    for (int i = 0; i < count; ++i)
    {
        put ((uint8_t) (18 + i), 0, digits[count - 1 - i]);
    }
}

int main (void)
{
    struct ball b = { 5, 3, 1, 1 };

    for (uint16_t p = 0x400; p < 0x800; ++p)
    {
        *(volatile char *) p = ' ' | 0x80;
    }

    static const char title[] = "C DEMO - BOUNCES:";

    for (uint8_t i = 0; title[i] != 0; ++i)
    {
        put (i, 0, title[i]);
    }

    for (;;)
    {
        draw      (&b, '*');
        pause     ();
        draw      (&b, ' ');
        step      (&b);
        showCount (bounces);
    }
}
