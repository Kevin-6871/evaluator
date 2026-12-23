// checker 部分分演示: 与答案一致 → AC; 数值差 1 → 半分; 其余 → WA
#include "testlib.h"

int main(int argc, char **argv)
{
	registerTestlibCmd(argc, argv);
	const std::string ans = readToken(ansStream(), "answer");
	std::string out;
	if (!(oufStream() >> out))
		quitf("output: unexpected EOF");
	if (out == ans)
		quitok("ok");
	long long a = 0, x = 0;
	if (sscanf(ans.c_str(), "%lld", &a) == 1 && sscanf(out.c_str(), "%lld", &x) == 1)
	{
		const long long d = a > x ? a - x : x - a;
		if (d == 1)
			quitp(0.5, "off by one: half score");
	}
	quitf("wrong answer: expected %s, got %s", ans.c_str(), out.c_str());
}
