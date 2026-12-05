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
	FILE *out = fopen("aplusb.out", "w");
	if (!out)
		return 1;
	fprintf(out, "%d", a - b); // BUG: 应该是 a + b
	fclose(out);
	return 0;
}
