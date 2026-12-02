U0 Main() {
    U8 buffer[16];
    U8* p = buffer;
    I64 i = 0;
    while (i < 5) {
        p[i] = 'a' + i;
        ++i;
    }
    p[5] = 0;
    Printf("%s\n", p);
}

Main;
