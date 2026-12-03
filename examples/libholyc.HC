// libholyc: the userspace core of the HolyC standard library.
U8 text[64];
U8 copy[64];
U8 digits[8];
U8 message[128];

StrCpy(text, "HolyC");
StrCat(text, " libholyc");

I64 n = StrLen(text);
I64 same = StrCmp(text, "HolyC libholyc");

MemCpy(copy, text, n + 1);
StrUpper(copy);

MemSet(digits, '0', 4);
digits[4] = 0;

I64 value = AtoI("  -123");
F64 ratio = AtoF("2.5");
I64 lo = MinI64(7, 3);
I64 hi = MaxI64(7, 3);

SPrint(message, "%s|%s|%s|%d", text, copy, digits, n);

"%s\n", message;
"%d %d %d\n", same, value, lo + hi;
"%f %f\n", ratio, Sqrt(81.0);

U8 *dup = StrDup(text);
"%s %d\n", dup, StrChr(dup, 'l') != 0;
Free(dup);
