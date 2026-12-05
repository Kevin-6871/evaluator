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
	// 输入驱动的忙碌预热: 整数运算轮数随输入 n 变化 (各测试点时长不同,
	// 拉长运行时间到可测区间); 不影响程序输出
	unsigned long busyIters = 25000000UL + (unsigned long)n * 2500000UL;
	unsigned long busy = 2463534242u;
	volatile unsigned long busySink = 0;
	for (unsigned long r = 0; r < busyIters; ++r)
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
