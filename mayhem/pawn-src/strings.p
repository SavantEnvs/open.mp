#include <core>
#include <string>

main()
{
	new a[64] = "hello world", b[64];
	strmid(b, a, 2, 8);
	strins(a, "xyz", 3);
	strdel(a, 0, 2);
	new p = strfind(a, "wor", true);
	new c = strcmp(a, b, false);
	strformat(b, sizeof b, true, "%d-%s-%x", p, a, c);
	return strlen(b) + p;
}
