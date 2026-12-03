// libholyc: TempleOS-native library routines.
//
// HolyC has no separate standard library: the kernel's routines live in one
// global namespace and are always available. This file mirrors that model. It
// is compiled into every program and needs no #include.
//
// Only the platform-independent natives live here. The allocator, raw memory
// primitives, console output and libm bindings are in the assembly runtime.

/* ------------------------------------------------------------------ */
/* Characters                                                          */
/* ------------------------------------------------------------------ */

U8 ToUpper(U8 ch)
{
  if (ch >= 'a' && ch <= 'z') {
    return ch - 32;
  }
  return ch;
}

U8 ToLower(U8 ch)
{
  if (ch >= 'A' && ch <= 'Z') {
    return ch + 32;
  }
  return ch;
}

Bool IsSpace(U8 ch)
{
  if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == 11 || ch == 12) {
    return 1;
  }
  return 0;
}

Bool IsDigit(U8 ch)
{
  if (ch >= '0' && ch <= '9') {
    return 1;
  }
  return 0;
}

Bool IsAlpha(U8 ch)
{
  if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')) {
    return 1;
  }
  return 0;
}

/* ------------------------------------------------------------------ */
/* Strings                                                             */
/* ------------------------------------------------------------------ */

U64 StrHash(U8 *str)
{
  U64 hash = 14695981039346656037;
  I64 i = 0;
  while (str[i] != 0) {
    hash = hash ^ str[i];
    hash = hash * 1099511628211;
    ++i;
  }
  return hash;
}

U8 *StrNew(U8 *str)
{
  if (str == NULL) {
    U8 *empty = MAlloc(1);
    empty[0] = 0;
    return empty;
  }
  I64 len = StrLen(str);
  U8 *copy = MAlloc(len + 1);
  MemCpy(copy, str, len + 1);
  return copy;
}

// Returns the offset of the first occurrence of needle, or -1.
I64 StrFind(U8 *haystack, U8 *needle)
{
  U8 *found = StrStr(haystack, needle);
  if (found == NULL) {
    return -1;
  }
  I64 i = 0;
  while (haystack + i != found) {
    ++i;
  }
  return i;
}

U8 *StrRChr(U8 *str, I64 ch)
{
  U8 *last = NULL;
  while (*str != 0) {
    if (*str == ch) {
      last = str;
    }
    ++str;
  }
  return last;
}

I64 StrOcc(U8 *str, U8 ch)
{
  I64 count = 0;
  while (*str != 0) {
    if (*str == ch) {
      ++count;
    }
    ++str;
  }
  return count;
}

I64 StrFirstOcc(U8 *str, U8 ch)
{
  I64 i = 0;
  while (str[i] != 0) {
    if (str[i] == ch) {
      return i;
    }
    ++i;
  }
  return -1;
}

I64 StrLastOcc(U8 *str, U8 ch)
{
  I64 i = 0;
  I64 found = -1;
  while (str[i] != 0) {
    if (str[i] == ch) {
      found = i;
    }
    ++i;
  }
  return found;
}

U0 StrReverse(U8 *str, I64 length)
{
  I64 i = 0;
  I64 j = length - 1;
  while (i < j) {
    U8 tmp = str[i];
    str[i] = str[j];
    str[j] = tmp;
    ++i;
    --j;
  }
}

U8 *StrNCat(U8 *dst, U8 *src, I64 n)
{
  I64 len = StrLen(dst);
  I64 i = 0;
  while (i < n && src[i] != 0) {
    dst[len + i] = src[i];
    ++i;
  }
  dst[len + i] = 0;
  return dst;
}

I64 StrICmp(U8 *a, U8 *b)
{
  while (*a != 0 && *b != 0) {
    U8 ca = ToUpper(*a);
    U8 cb = ToUpper(*b);
    if (ca != cb) {
      return ca - cb;
    }
    ++a;
    ++b;
  }
  return ToUpper(*a) - ToUpper(*b);
}

I64 StrNICmp(U8 *a, U8 *b, I64 n)
{
  I64 i = 0;
  while (i < n && a[i] != 0 && b[i] != 0) {
    U8 ca = ToUpper(a[i]);
    U8 cb = ToUpper(b[i]);
    if (ca != cb) {
      return ca - cb;
    }
    ++i;
  }
  if (i >= n) {
    return 0;
  }
  return ToUpper(a[i]) - ToUpper(b[i]);
}

I64 I64ToStr(U8 *buf, I64 num)
{
  Bool neg = 0;
  U64 value;
  if (num < 0) {
    neg = 1;
    value = 0 - num;
  } else {
    value = num;
  }
  I64 len = 0;
  if (value == 0) {
    buf[len] = '0';
    ++len;
  }
  while (value != 0) {
    buf[len] = '0' + value % 10;
    value = value / 10;
    ++len;
  }
  if (neg) {
    buf[len] = '-';
    ++len;
  }
  buf[len] = 0;
  return len;
}

I64 U64ToStr(U8 *buf, U64 num)
{
  I64 len = 0;
  if (num == 0) {
    buf[len] = '0';
    ++len;
  }
  while (num != 0) {
    buf[len] = '0' + num % 10;
    num = num / 10;
    ++len;
  }
  buf[len] = 0;
  return len;
}

I64 StrIntToHex(U8 *dst, I64 num)
{
  U8 digits[16] = {'0', '1', '2', '3', '4', '5', '6', '7',
                   '8', '9', 'A', 'B', 'C', 'D', 'E', 'F'};
  U64 value = num;
  I64 len = 0;
  if (value == 0) {
    dst[len] = '0';
    ++len;
  }
  while (value != 0) {
    dst[len] = digits[value & 15];
    value = value >> 4;
    ++len;
  }
  dst[len] = 0;
  return len;
}

// Removes the first occurrence of marker, writing the removed prefix to dst
// when dst is not NULL. Mutates src.
U8 *StrFirstRem(U8 *src, U8 *marker, U8 *dst = NULL)
{
  U8 *found = StrStr(src, marker);
  if (found == NULL) {
    if (dst != NULL) {
      dst[0] = 0;
    }
    return NULL;
  }
  I64 removed = 0;
  while (src + removed != found) {
    ++removed;
  }
  if (dst != NULL) {
    MemCpy(dst, src, removed);
    dst[removed] = 0;
  }
  I64 mark_len = StrLen(marker);
  U8 *tail = found + mark_len;
  U8 *write = src;
  while (*tail != 0) {
    *write = *tail;
    ++write;
    ++tail;
  }
  *write = 0;
  return dst;
}

// Removes the last occurrence of marker. Mutates src.
U8 *StrLastRem(U8 *src, U8 *marker, U8 *dst = NULL)
{
  U8 *found = NULL;
  U8 *scan = src;
  while (1) {
    U8 *next = StrStr(scan, marker);
    if (next == NULL) {
      break;
    }
    found = next;
    scan = next + 1;
  }
  if (found == NULL) {
    if (dst != NULL) {
      dst[0] = 0;
    }
    return NULL;
  }
  if (dst != NULL) {
    U8 *tail = found + StrLen(marker);
    I64 n = 0;
    while (tail[n] != 0) {
      dst[n] = tail[n];
      ++n;
    }
    dst[n] = 0;
  }
  *found = 0;
  return dst;
}

/* ------------------------------------------------------------------ */
/* Random                                                              */
/* ------------------------------------------------------------------ */

U64 seed = 0x2545F4914F6CDD1D;

U0 SeedRand(U64 s)
{
  seed = s;
}

U64 Rand()
{
  seed = seed * 6364136223846793005 + 1442695040888963407;
  return seed >> 33;
}

/* ------------------------------------------------------------------ */
/* File I/O                                                            */
/* ------------------------------------------------------------------ */

extern "c" U8 *fopen(U8 *path, U8 *mode);
extern "c" I64 fclose(U8 *file);
extern "c" I64 fseek(U8 *file, I64 offset, I64 whence);
extern "c" I64 ftell(U8 *file);
extern "c" I64 fread(U8 *buf, I64 size, I64 count, U8 *file);
extern "c" I64 fwrite(U8 *buf, I64 size, I64 count, U8 *file);
extern "c" I64 unlink(U8 *path);
extern "c" I64 rmdir(U8 *path);
extern "c" I64 mkdir(U8 *path, I64 mode);
extern "c" I64 chdir(U8 *path);

// Reads a whole file, NUL terminated. Returns NULL if it cannot be opened.
U8 *FileRead(U8 *path, I64 *size = NULL)
{
  U8 *file = fopen(path, "rb");
  if (file == NULL) {
    if (size != NULL) {
      *size = 0;
    }
    return NULL;
  }
  fseek(file, 0, 2);
  I64 len = ftell(file);
  fseek(file, 0, 0);
  U8 *buf = MAlloc(len + 1);
  if (len > 0) {
    fread(buf, 1, len, file);
  }
  buf[len] = 0;
  fclose(file);
  if (size != NULL) {
    *size = len;
  }
  return buf;
}

Bool FileWrite(U8 *filename, U8 *buf, I64 size)
{
  U8 *file = fopen(filename, "wb");
  if (file == NULL) {
    return 0;
  }
  I64 written = fwrite(buf, 1, size, file);
  fclose(file);
  return written == size;
}

I32 Rm(U8 *path)
{
  if (unlink(path) == 0) {
    return 0;
  }
  return rmdir(path);
}

Bool MkDir(U8 *path)
{
  return mkdir(path, 511) == 0;
}

I32 Cd(U8 *path)
{
  return chdir(path);
}
