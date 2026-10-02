// Alice: fib 正确实现 (第 N 个斐波那契数, 1-indexed)
#include <cstdio>
int main()
{
	int n;
	FILE *in = fopen("source.in", "r");
	if (!in)
		return 1;
	if (fscanf(in, "%d", &n) != 1)
	{
		fclose(in);
		return 1;
	}
	fclose(in);
	int a = 1, b = 1;
	for (int i = 2; i < n; ++i)
	{
		int t = a + b;
		a = b;
		b = t;
	}
	FILE *out = fopen("source.out", "w");
	if (!out)
		return 1;
	fprintf(out, "%d", b);
	fclose(out);
	return 0;
}
