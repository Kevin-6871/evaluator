// Bob: aplusb 错误实现 (做了减法, 故意 WA)
#include <cstdio>
int main()
{
	int a, b;
	FILE *in = fopen("aplusb.in", "r");
	if (!in)
		return 1;
	if (fscanf(in, "%d %d", &a, &b) != 2)
	{
		fclose(in);
		return 1;
	}
	fclose(in);
	// 输入驱动的忙碌预热: 整数运算轮数随输入差值变化 (各测试点时长不同,
	// 拉长运行时间到可测区间, 避免所有点落入同一量化桶); 不影响程序输出
	unsigned long d1 = (a >= b) ? (unsigned long)(a - b) : (unsigned long)(b - a);
	unsigned long extra = d1 * 50000UL;
	if (extra > 25000000UL)
		extra = 25000000UL;
	unsigned long busyIters = 25000000UL + extra;
	unsigned long busy = 2463534242u;
	volatile unsigned long busySink = 0;
	for (unsigned long r = 0; r < busyIters; ++r)
	{
		busy = busy * 16807u;
		busySink = busy;
	}
	(void)busySink;
	FILE *out = fopen("aplusb.out", "w");
	if (!out)
		return 1;
	fprintf(out, "%d", a - b); // BUG: 应该是 a + b
	fclose(out);
	return 0;
}
