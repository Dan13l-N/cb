//
// a small benchmark:  program to calculate the sum of the first 20000 primes
//

#include <cstdio>  // for printf() and scanf(
#include <ctime>   // for clock()

enum { FALSE, TRUE = !FALSE };

int main()
{
  int k = 0;

  puts("now calculating the sum of the first 20000 primes...\n"
    "\n"
    "the result should be ...... 2137755325");

  while (k < 40)
  {
    int ts1 = clock();
    int sum = 2 + 3; // the first 2 (2 and 3) are hard-coded
    int left = 19998;
    int maybePrime = 5; // the first candidate

    while (left > 0)
    {
      int c = 3;
      int isPrime = TRUE; // we assume it's a prime at start

      while (c * c <= maybePrime)
      {
        if (maybePrime % c == 0)
        {
          isPrime = FALSE;
          break;
        }
        ++c; ++c; // faster than c = c + 2... for now
      }

      if (isPrime)
      {
        sum = sum + maybePrime;
        --left;
      }

      ++maybePrime;
      ++maybePrime;
    }

    ts1 = clock() - ts1;

    printf("sum of first 20000 primes = %d in %d ms\n", sum, ts1 * 1000 / CLOCKS_PER_SEC);
    ++k;
  }

  return 0;
}
