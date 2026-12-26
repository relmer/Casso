/* Bounce a ball around the text screen and count the bounces. */

#include <conio.h>

struct ball
{
    unsigned char x;
    unsigned char y;
    signed char   dx;
    signed char   dy;
};

static unsigned int bounces;

static void draw (const struct ball * b, char c)
{
    cputcxy (b->x, b->y, c);
}

static void step (struct ball * b)
{
    if (b->x == 0 && b->dx < 0 || b->x == 39 && b->dx > 0)
    {
        b->dx = -b->dx;
        ++bounces;
    }

    if (b->y == 1 && b->dy < 0 || b->y == 23 && b->dy > 0)
    {
        b->dy = -b->dy;
        ++bounces;
    }

    b->x += b->dx;
    b->y += b->dy;
}

static void pause (void)
{
    unsigned int i;

    for (i = 0; i < 400; ++i)
    {
    }
}

int main (void)
{
    struct ball b = { 5, 3, 1, 1 };

    clrscr ();
    cputsxy (0, 0, "C DEMO - BOUNCES:");

    for (;;)
    {
        draw  (&b, '*');
        pause ();
        draw  (&b, ' ');
        step  (&b);

        gotoxy (18, 0);
        cprintf ("%u", bounces);
    }

    return 0;
}
