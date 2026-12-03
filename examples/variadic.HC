I64 Add(...)
{
  I64 acc = 0;
  for (I64 i = 0; i < argc; ++i) {
    acc += argv[i](I64);
  }
  return acc;
}

"%d\n", Add(1,1,1,1,1,1);
