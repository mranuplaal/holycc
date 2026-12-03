// Exercises the TempleOS-native libholyc routines that are always in scope.
U8 number[32];
U8 part[32];
U8 cat[32];

I64 len = I64ToStr(number, 12345);
StrReverse(number, len);
"%s %d %d\n", number, len, StrFind("hello world", "world");

"%d %d %d\n", StrICmp("AbC", "abc"), StrNICmp("AbC", "abd", 2),
    StrNICmp("AbC", "abd", 3);

"%d %d %d\n", StrOcc("banana", 'a'), StrFirstOcc("banana", 'a'),
    StrLastOcc("banana", 'n');

"%c %c %d %d %d\n", ToUpper('q'), ToLower('Q'), IsSpace(' '), IsDigit('7'),
    IsAlpha('x');

U8 *copy = StrNew("hello");
StrCpy(cat, "ab");
StrNCat(cat, "cdef", 3);
"%s %s %c\n", copy, cat, *StrRChr(cat, 'b');

U8 *list = StrNew("a,b,c");
StrFirstRem(list, ",", part);
"%s %s\n", part, list;

U8 *last = StrNew("a.b.c");
StrLastRem(last, ".", part);
"%s %s\n", part, last;

"%d\n", StrHash("holyc") & 1023;

U8 *zeroed = CAlloc(4);
U8 source[8];
U8 moved[8];
StrCpy(source, "abcdef");
MemCpy(moved, source, 7);
MemMove(source + 1, source, 5);
"%ld %d %d %s\n", MSize(zeroed), zeroed[0] + zeroed[3],
    MemCmp("abc", "abd", 3), source;

"%d %d %d\n", Abs(-7), MinI64(2, 9), MaxI64(2, 9);
"%f %f %f %f\n", Sqrt(9.0), Pow(2.0, 3.0), Floor(2.9), Ceil(2.1);
"%f %f %f\n", Round(2.5), Trunc(2.9), Fmod(7.0, 2.0);
"%f %f %f %f\n", Sin(0.0), Cos(0.0), Tan(0.0), Log(1.0);

SeedRand(1);
I64 r1 = Rand();
I64 r2 = Rand();
"%ld %ld\n", r1, r2;

FileWrite("native_lib.tmp", "hello file", 10);
I64 file_size = 0;
U8 *file_data = FileRead("native_lib.tmp", &file_size);
"%s %d\n", file_data, file_size;
Rm("native_lib.tmp");

Free(file_data);
Free(zeroed);
Free(copy);
Free(list);
Free(last);
