#include <core>
#include <string>
#include <float>

main()
{
	new s[32];
	valstr(s, 12345);
	new n = strlen(s);
	new Float:f = floatsqroot(16.0);
	new t[16] = "abc";
	strcat(t, "defg");
	return n * 1000 + floatround(f) + strval("77") * 10 + strlen(t) * 100000;
}
