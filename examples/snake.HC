// ASCII Snake: a deterministic little terminal game.
// The compiler must handle globals, arrays, functions, char output and loops.
#define WIDTH 10
#define HEIGHT 6
#define MAX_SNAKE 32

static I64 sx[MAX_SNAKE] = {2, 1, 0};
static I64 sy[MAX_SNAKE] = {2, 2, 2};
static I64 len = 3;
static I64 fx[3] = {5, 7, 7};
static I64 fy[3] = {2, 2, 4};
static I64 food = 0;
static I64 score = 0;
static I64 over = 0;

U0 Draw()
{
  U8 grid[60];
  for (I64 i = 0; i < 60; ++i) {
    grid[i] = '.';
  }

  if (!over) {
    grid[sy[0] * WIDTH + sx[0]] = '@';
    for (I64 i = 1; i < len; ++i) {
      grid[sy[i] * WIDTH + sx[i]] = 'o';
    }
  }
  for (I64 i = food; i < 3; ++i) {
    grid[fy[i] * WIDTH + fx[i]] = '*';
  }

  "+----------+\n";
  for (I64 y = 0; y < HEIGHT; ++y) {
    PutChar('|');
    for (I64 x = 0; x < WIDTH; ++x) {
      PutChar(grid[y * WIDTH + x]);
    }
    PutChar('|');
    PutChar('\n');
  }
  "+----------+\n";
  "Score: %d\n\n", score;
}

U0 Move(I64 dx, I64 dy)
{
  if (over) {
    return;
  }

  I64 nx = sx[0] + dx;
  I64 ny = sy[0] + dy;
  if (nx < 0 || nx >= 10 || ny < 0 || ny >= 6) {
    over = 1;
    "Hit the wall!\n";
    return;
  }
  for (I64 i = 0; i < len; ++i) {
    if (sx[i] == nx && sy[i] == ny) {
      over = 1;
      "Bit yourself!\n";
      return;
    }
  }

  Bool ate = food < 3 && nx == fx[food] && ny == fy[food];
  for (I64 i = ate ? len : len - 1; i > 0; --i) {
    sx[i] = sx[i - 1];
    sy[i] = sy[i - 1];
  }
  sx[0] = nx;
  sy[0] = ny;

  if (ate) {
    len++;
    score += 10;
    food++;
    "Yum!\n";
  }
}

I64 dxs[10] = {1, 1, 1, 1, 1, 0, 0, 0, 1, 1};
I64 dys[10] = {0, 0, 0, 0, 0, 1, 1, 1, 0, 0};

Draw();
for (I64 i = 0; i < 10; ++i) {
  Move(dxs[i], dys[i]);
  Draw();
}
Move(1, 0);
Draw();
