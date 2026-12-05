// Charlie: 只有 gcd, 没有 aplusb / fib / prime → 其他三题应显示"未找到"
#include <cstdio>
int main()
{
	int a, b;
	FILE *in = fopen("gcd.in", "r");
	if (!in)
		return 1;
	if (fscanf(in, "%d %d", &a, &b) != 2)
	{
		fclose(in);
		return 1;
	}
	fclose(in);
	// 输入驱动的忙碌预热: 整数运算轮数随输入 a, b 变化 (各测试点时长不同,
	// 拉长运行时间到可测区间); 不影响程序输出
	unsigned long busyIters = 25000000UL + ((unsigned long)(a % 100) + (unsigned long)(b % 100) + 1UL) * 200000UL;
	unsigned long busy = 2463534242u;
	volatile unsigned long busySink = 0;
	for (unsigned long r = 0; r < busyIters; ++r)
	{
		busy = busy * 16807u;
		busySink = busy;
	}
	(void)busySink;
	while (b)
	{
		int t = a % b;
		a = b;
		b = t;
	}
	FILE *out = fopen("gcd.out", "w");
	if (!out)
		return 1;
	fprintf(out, "%d", a);
	fclose(out);
	return 0;
}
