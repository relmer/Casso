/* Calls, recursion, and the C types the bounce demo lacks. */

#include <stdint.h>

enum color
{
    RED,
    GREEN,
    BLUE
};

union word
{
    uint16_t whole;
    uint8_t  part[2];
};

struct flags
{
    unsigned int ready : 1;
    unsigned int mode  : 3;
    unsigned int level : 4;
};

struct point
{
    uint8_t x;
    uint8_t y;
};

typedef uint8_t (* binaryOp) (uint8_t, uint8_t);

unsigned int areaOf    (uint8_t w, uint8_t h);
unsigned int areaCount (void);

static unsigned int count;

enum color   gColor = GREEN;
union word   gWord;
struct flags gFlags;
binaryOp     gOp;
uint8_t      gGrid[3][4];

__attribute__((noinline)) uint8_t add (uint8_t a, uint8_t b)
{
    return a + b;
}

__attribute__((noinline)) uint8_t mul (uint8_t a, uint8_t b)
{
    return a * b;
}

__attribute__((noinline)) void move (struct point * p, int8_t dx, int8_t dy)
{
    uint8_t nx = p->x + dx;
    uint8_t ny = p->y + dy;

    p->x = nx;
    p->y = ny;
    ++count;
}

__attribute__((noinline)) uint16_t sumTo (uint8_t n)
{
    volatile uint8_t pad[4];

    pad[0] = n;
    pad[1] = (uint8_t) (n + 1);

    if (n == 0)
    {
        return 0;
    }

    uint16_t rest = sumTo (n - 1);

    return rest + pad[0] + (pad[1] - n);
}

static void show (uint8_t column, uint16_t value)
{
    volatile char * row = (volatile char *) 0x400;

    row[column] = (char) (0xC0 | (value & 0x1F));
}

int main (void)
{
    enum color   c = BLUE;
    union word   w = { 0x1234 };
    struct flags f = { 1, 5, 9 };
    struct point p = { 10, 10 };
    binaryOp     op = add;

    for (uint8_t round = 0; ; ++round)
    {
        c       = (enum color) (round % 3);
        gColor  = c;
        w.whole = (uint16_t) (w.whole + round);
        gWord   = w;
        f.level = round;
        gFlags  = f;
        op      = (round & 1) ? mul : add;
        gOp     = op;

        for (uint8_t r = 0; r < 3; ++r)
        {
            for (uint8_t col = 0; col < 4; ++col)
            {
                gGrid[r][col] = op (r, col);
            }
        }

        move (&p, 1, -1);

        show (0, c);
        show (1, w.part[0]);
        show (2, f.level);
        show (3, gGrid[2][3]);
        show (4, sumTo (round & 7));
        show (5, areaOf (p.x, p.y));
        show (6, areaCount ());
        show (7, count);
    }
}
