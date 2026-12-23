// 选手程序 (输入驱动三态, 覆盖 checker 的 AC / 部分分 / WA):
//   a%3==0 → 输出 a+b (AC)
//   a%3==1 → 输出 a+b+1 (差 1 → checker 给半分)
//   a%3==2 → 输出 a+b+999 (WA)
#include <cstdio>

int main()
{
	FILE *in = fopen("chk.in", "r");
	if (!in)
		return 1;
	int a = 0, b = 0;
	if (fscanf(in, "%d %d", &a, &b) != 2)
	{
		fclose(in);
		return 1;
	}
	fclose(in);
	const int s = a + b;
	int outv = s;
	if (a % 3 == 1) outv = s + 1;
	else if (a % 3 == 2) outv = s + 999;
	FILE *out = fopen("chk.out", "w");
	if (!out)
		return 1;
	fprintf(out, "%d", outv);
	fclose(out);
	return 0;
}
