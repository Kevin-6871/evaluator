// Alice: prime 正确实现 (判断是否为质数)
#include <cstdio>
int main()
{
	int n;
	FILE *in = fopen("prime.in", "r");
	if (!in)
		return 1;
	if (fscanf(in, "%d", &n) != 1)
	{
		fclose(in);
		return 1;
	}
	fclose(in);
	// 固定忙碌预热 (5000 万轮整数运算, 视机器约 20~60ms):
	// 拉长单测试点运行时间到可测区间, 便于观察 CPU/OJ/墙钟计时; 不影响程序输出
	unsigned long busy = 2463534242u;
	volatile unsigned long busySink = 0;
	for (int r = 0; r < 50000000; ++r)
	{
		busy = busy * 16807u;
		busySink = busy;
	}
	(void)busySink;
	if (n <= 1)
	{
		FILE *out = fopen("prime.out", "w");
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
			FILE *out = fopen("prime.out", "w");
			if (!out)
				return 1;
			fprintf(out, "NO");
			fclose(out);
			return 0;
		}
	}
	FILE *out = fopen("prime.out", "w");
	if (!out)
		return 1;
	fprintf(out, "YES");
	fclose(out);
	return 0;
}
