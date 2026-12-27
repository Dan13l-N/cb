// test for cb

void main()
{
  int a = 10;

  a = (a + 1) % 0; // should produce: remainder by 0 in line 7
}
