// ASCII number-guessing game with a fixed list of guesses.
I64 secret = 42;
I64 guesses[5] = {50, 25, 37, 43, 42};
Bool done = 0;

for (I64 i = 0; i < 5 && !done; ++i) {
  I64 guess = guesses[i];
  "%d: ", guess;

  if (guess == secret) {
    "correct!\n";
    done = 1;
  } else {
    if (guess < secret) {
      "higher\n";
    } else {
      "lower\n";
    }
  }
}
