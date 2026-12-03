I64 i = 7;
switch (i) {
  case:
    "zero\n";
    break;
  case 4:
    "four\n";
    break;
  case 5 ... 10:
    "range\n";
    break;
  default:
    "default\n";
    break;
}
