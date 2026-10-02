// Dave: aplusb 有编译错误 (缺少 #include, 应判 CE)
#include <stdio>   // 错误头文件, 故意写错
int main()
{
	int a, b;
	scanf("%d %d", &a, &b);
	printf("%d", a + b);
	return 0;
}
