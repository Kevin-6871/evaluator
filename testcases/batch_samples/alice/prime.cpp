// Alice: prime 正确实现 (判断是否为质数)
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
	if (n <= 1)
	{
		FILE *out = fopen("source.out", "w");
		if (!out)
			return 1;
		fprintf(out, "NO");
		fclose(out);
		return 0;
	}
	for (int i = 2; i * i <= n; ++i)
	{
		if (n % i == 0)
		{
			FILE *out = fopen("source.out", "w");
			if (!out)
				return 1;
			fprintf(out, "NO");
			fclose(out);
			return 0;
		}
	}
	FILE *out = fopen("source.out", "w");
	if (!out)
		return 1;
	fprintf(out, "YES");
	fclose(out);
	return 0;
}
