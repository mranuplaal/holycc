// A 3-state, 2-symbol busy beaver: a tiny Turing machine.
// Transition tables are indexed by state * 2 + symbol.
static I8 tape[512];
static I8 tw[6] = {1, 1, 0, 1, 1, 1};  // symbol to write
static I8 tm[6] = {1, 1, 1, 1, -1, -1}; // head move: +1 right, -1 left
static I8 tn[6] = {1, 3, 2, 1, 2, 0};   // next state; 3 halts

I64 head = 256;
I64 state = 0;
I64 steps = 0;

while (state != 3) {
  I64 sym = tape[head];
  I64 idx = state * 2 + sym;
  tape[head] = tw[idx];
  head += tm[idx];
  state = tn[idx];
  steps++;
}

I64 ones = 0;
for (I64 i = 0; i < 512; ++i) {
  if (tape[i] == 1) {
    ones++;
  }
}

"%d %d\n", ones, steps;
