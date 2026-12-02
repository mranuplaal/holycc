I64 Fib(I64 n) {
    if (n < 2) {
        return n;
    }
    return Fib(n - 1) + Fib(n - 2);
}

U0 Main() {
    I64 i;
    for (i = 0; i < 10; ++i) {
        Printf("%ld\n", Fib(i));
    }
}

Main;
