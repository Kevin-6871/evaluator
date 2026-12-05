// Alice: fib 正确实现 (第 N 个斐波那契数, 1-indexed)
#include <cstdio>
int main()
{
	int n;
	FILE *in = fopen("fib.in", "r");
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
	int a = 1, b = 1;
	for (int i = 2; i < n; ++i)
	{
		int t = a + b;
		a = b;
		b = t;
	}
	FILE *out = fopen("fib.out", "w");
	if (!out)
		return 1;
	fprintf(out, "%d", b);
	fclose(out);
	return 0;
}
