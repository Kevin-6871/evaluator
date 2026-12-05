#include <cstdio>
int main() {
freopen("aplusb.in", "r", stdin);    // 评测器会改写为 aplusb.in
freopen("aplusb.out", "w", stdout);  // 改写为 aplusb.out
int a, b;
while (scanf("%d%d", &a, &b) == 2)
printf("%d\n", a + b);
return 0;
}