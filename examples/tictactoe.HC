// ASCII tic-tac-toe with a scripted game: X takes the top row.
U8 board[9];

U0 Clear()
{
  for (I64 i = 0; i < 9; ++i) {
    board[i] = '.';
  }
}

U0 Show()
{
  "+-------+\n";
  for (I64 r = 0; r < 3; ++r) {
    PutChar('|');
    for (I64 c = 0; c < 3; ++c) {
      PutChar(board[r * 3 + c]);
      PutChar(' ');
    }
    "|\n";
  }
  "+-------+\n";
}

Bool Win(U8 p)
{
  if (board[0] == p && board[1] == p && board[2] == p) {
    return 1;
  }
  if (board[3] == p && board[4] == p && board[5] == p) {
    return 1;
  }
  if (board[6] == p && board[7] == p && board[8] == p) {
    return 1;
  }
  if (board[0] == p && board[3] == p && board[6] == p) {
    return 1;
  }
  if (board[1] == p && board[4] == p && board[7] == p) {
    return 1;
  }
  if (board[2] == p && board[5] == p && board[8] == p) {
    return 1;
  }
  if (board[0] == p && board[4] == p && board[8] == p) {
    return 1;
  }
  if (board[2] == p && board[4] == p && board[6] == p) {
    return 1;
  }
  return 0;
}

U0 Place(I64 cell, U8 p)
{
  board[cell] = p;
  "%c plays %d\n", p, cell;
}

Clear();
Show();

Place(0, 'X');
Place(4, 'O');
Place(1, 'X');
Place(3, 'O');
Place(2, 'X');

Show();

if (Win('X')) {
  "X wins!\n";
}
