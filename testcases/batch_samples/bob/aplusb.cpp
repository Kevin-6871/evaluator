// Bob: aplusb 错误实现 (做了减法, 故意 WA)
#include <cstdio>
int main()
{
	int a, b;
	FILE *in = fopen("source.in", "r");
	if (!in)
		return 1;
	if (fscanf(in, "%d %d", &a, &b) != 2)
	{
		fclose(in);
		return 1;
	}
	fclose(in);
	FILE *out = fopen("source.out", "w");
	if (!out)
		return 1;
	fprintf(out, "%d", a - b); // BUG: 应该是 a + b
	fclose(out);
	return 0;
}
