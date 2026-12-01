#include <core>

new g[10][4];

fib(n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }

main()
{
	new sum = 0;
	for (new i = 0; i < sizeof g; i++)
		for (new j = 0; j < sizeof g[]; j++) {
			g[i][j] = i * j + fib(j + 3);
			sum += g[i][j];
		}
	switch (sum % 3) {
		case 0: sum += heapspace() & 1;
		case 1: sum -= numargs();
		default: sum ^= 0x55;
	}
	return sum;
}
