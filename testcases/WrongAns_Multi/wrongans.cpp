#include <cstdio>
int main() {
freopen("wrongans.in", "r", stdin);    // 评测器会改写为 wrongans.in
freopen("wrongans.out", "w", stdout);  // 改写为 wrongans.out
int a, b;
while (scanf("%d%d", &a, &b) == 2)
printf("%d\n", a + b);
return 0;
}