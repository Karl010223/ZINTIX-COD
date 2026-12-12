// g++ -std=c++20 -I<shim fuer intrin.h> -IZintixCod/SDK tests/cull_test.cpp && ./a.out
#include "Entities.h"
#include <cassert>
#include <cstdio>
using namespace cod;
int main()
{
	assert(!plausible_pos({0, 0, 0}));
	assert(!plausible_pos({NAN, 1, 1}));
	assert(!plausible_pos({2.0e6f, 1, 1}));
	assert(plausible_pos({100, -50, 10}));
	assert(std::fabs(dist_m({0, 0, 0}, {393.7008f, 0, 0}) - 10.0f) < 0.01f); // 393.7 Zoll = 10 m

	CullTracker off(0);                                   // Filter aus: nie stale
	off.Update(3, {1, 1, 1}, 1000);
	assert(!off.Update(3, {1, 1, 1}, 999999).stale);

	CullTracker t(2000);
	assert(!t.Update(5, {1, 1, 1}, 1000).stale);          // erster Treffer
	assert(!t.Update(5, {1, 1, 1}, 2500).stale);          // 1500 ms alt
	assert(t.Update(5, {1, 1, 1}, 3500).stale);           // 2500 ms ohne Bewegung
	assert(!t.Update(5, {2, 1, 1}, 3600).stale);          // bewegt sich wieder
	t.Forget(5);
	assert(t.Update(5, {2, 1, 1}, 90000).ageMs == 0);     // nach Forget von vorn
	std::puts("cull_test ok");
}
