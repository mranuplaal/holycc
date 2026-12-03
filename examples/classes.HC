class Person
{
  U8 *name;
  I64 age;
};

auto PersonNew(U8 *name, I64 age=40)
{
  Person *p = MAlloc(sizeof(Person));
  p->name = name;
  p->age = age;
  return p;
}

auto p = PersonNew("Terry",42);
"%s %d\n", p->name, p->age;

class Dog : Person
{
  U8 *breed;
};

Dog *d = MAlloc(sizeof(Dog));
d->name = "Rex";
d->age = 3;
d->breed = "lab";
"%s %d %s\n", d->name, d->age, d->breed;

union Value
{
  I32 age;
  U8 ch;
};

Value v;
v.age = 32;
"%d\n", v.age;
