#include <cstdio>
#include <unordered_map>
int main(){int a,b;scanf("%d %d",&a,&b);std::unordered_map<int,int> m;m[a]=b;printf("%d",m[a]+a);return 0;}
