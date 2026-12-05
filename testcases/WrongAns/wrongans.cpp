#include <cstdio>
int main() {
	int a, b;
	FILE* in = fopen("wrongans.in", "r");
	if (!in) return 1;
	if (fscanf(in, "%d %d", &a, &b) != 2) { fclose(in); return 1; }
	fclose(in);
	FILE* out = fopen("wrongans.out", "w");
	if (!out) return 1;
	fprintf(out, "%d", a - b);
	fclose(out);
	return 0;
}