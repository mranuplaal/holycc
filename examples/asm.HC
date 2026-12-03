asm {
_ADD::
    ADD   RDI, RSI
    MOV   RAX, RDI
    RET
}

_extern _ADD I64 Add(I64 a, I64 b);

"%d\n", Add(10,12);
