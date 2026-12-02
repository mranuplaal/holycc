I64 counter = 5;

I64 Bump(I64 by) {
    counter += by;
    return counter;
}

U0 Main() {
    Printf("%ld\n", Bump(3));
    Printf("%ld\n", counter);
}

Main;
