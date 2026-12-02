U0 Main() {
    I64 values[4];
    I64 i;
    for (i = 0; i < 4; ++i) {
        values[i] = i * i;
    }

    I64* p = values;
    I64 sum = 0;
    for (i = 0; i < 4; ++i) {
        sum += p[i];
    }
    Printf("sum=%ld\n", sum);
}

Main;
