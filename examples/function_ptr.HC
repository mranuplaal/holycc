I64 CallbackFunction(I64 x)
{
  return x * x;
}

U0 MathFunc(I64 y, I64 (*proc)(I64 _val))
{
  return proc(y);
}

U0 Main()
{
  I64 x = MathFunc(10,&CallbackFunction);
  "%d\n",x;
}
Main;
