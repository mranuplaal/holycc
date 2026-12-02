Bool IsPrime(I64 n) {
    if (n < 2) {
        return false;
    }
    for (I64 d = 2; d * d <= n; ++d) {
        if (n % d == 0) {
            return false;
        }
    }
    return true;
}

U0 Main() {
    I64 count = 0;
    for (I64 n = 0; n < 50; ++n) {
        if (IsPrime(n)) {
            if (count > 0) {
                Printf(" ");
            }
            Printf("%ld", n);
            ++count;
        }
    }
    Printf("\n%ld primes\n", count);
}

Main;
