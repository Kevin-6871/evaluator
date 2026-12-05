// Bob: tle 时限夹具 (故意触发 TLE: 忙碌轮数与输入 n 成正比, 大输入必然超时)
#include <cstdio>
int main()
{
	unsigned long n = 0;
	FILE *in = fopen("tle.in", "r");
	if (!in)
		return 1;
	if (fscanf(in, "%lu", &n) != 1)
	{
		fclose(in);
		return 1;
	}
	fclose(in);
	// 忙碌预热轮数 = n × 10:
	//   tle-1 (n=10)        → 100 轮, 毫秒级, 正常 AC
	//   tle-2 (n=500000000) → 5,000,000,000 轮, 远超任何常用时限,
	//   预期被墙钟硬限终止 → TLE-WALL (实际运行时长 ≈ 墙钟上限, 由评测器杀进程)
	unsigned long busy = 2463534242u;
	volatile unsigned long busySink = 0;
	for (unsigned long long r = 0; r < (unsigned long long)n * 10ULL; ++r)
	{
		busy = busy * 16807u;
		busySink = busy;
	}
	(void)busySink;
	FILE *out = fopen("tle.out", "w");
	if (!out)
		return 1;
	fprintf(out, "%llu", (unsigned long long)n * 2ULL);
	fclose(out);
	return 0;
}
