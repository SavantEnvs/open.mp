#include <core>
#include <float>

main()
{
	new Float:x = 1.5, Float:acc = 0.0;
	for (new i = 0; i < 20; i++) {
		acc = acc + floatpower(x, float(i % 5)) - floatlog(float(i + 2), 10.0);
		x = x * 1.01;
	}
	return floatround(acc, floatround_floor) + floatcmp(acc, 3.0);
}
