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
