#include <cstdio>
#include <algorithm>

typedef long long LL;
const int MN = 60;

int N, M, P, Sum;
inline int qPow(int b, int e) {
	int a = 1;
	for (; e; b = (LL)b * b % P, e >>= 1)
		if (e & 1) a = (LL)a * b % P;
	return a;
}

int Inv[MN], Fac[MN], iFac[MN];
inline void Init(int N) {
	Inv[1] = 1;
	for (int i = 2; i <= N; ++i) {
		Inv[i] = (LL)(P - P / i) * Inv[P % i] % P;
	}
	Fac[0] = iFac[0] = 1;
	for (int i = 1; i <= N; ++i) {
		Fac[i] = (LL)Fac[i - 1] * i % P;
		iFac[i] = (LL)iFac[i - 1] * Inv[i] % P;
	}
}

int stk[MN], t, n1, n2 = 1;
void DFS(int s, int mx, int c) {
	if (!s) {
		Sum = (Sum + (LL)qPow(M, n1) * n2) % P;
		return ;
	}
	int a = n1, b = n2;
	for (int i = 1; i <= mx; ++i) {
		stk[++t] = i;
		n1 = a + i / 2;
		for (int j = 1; j < t; ++j) n1 += std::__gcd(stk[j], i);
		n2 = (LL)b * Inv[i] % P;
		if (i == stk[t - 1]) n2 = (LL)n2 * Fac[c] % P * iFac[c + 1] % P;
		DFS(s - i, std::min(s - i, i), i == stk[t - 1] ? c + 1 : 1);
		--t;
	}
}

int main() {
	scanf("%d%d%d", &N, &M, &P);
	Init(N);
	DFS(N, N, 0);
	printf("%d\n", Sum);
	return 0;
}