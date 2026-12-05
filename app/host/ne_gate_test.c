/* Prism on non-BC consoles: src/ne_gate.c for every model family, game kind, place and install state.
 * The BC half is a session's condition (12-03): a BC or unknown console never takes the netemu route. Run by ne_test.sh. */
#include <stdio.h>
#include <string.h>
#include "ne_gate.h"

int main(void)
{
	int fam, inst, kind, where, r, checks = 0, fails = 0;
	const char *why;

	for (fam = 0; fam <= 3; fam++)
		for (inst = 0; inst <= 1; inst++)
			for (kind = 0; kind <= 6; kind++)
				for (where = 0; where <= 13; where++)
				{
					int want = NE_ROUTE_NATIVE;

					if (fam == 3 && kind <= 2 && (where == 2 || (where >= 3 && where <= 10)))
						want = inst ? NE_ROUTE_NE : NE_ROUTE_REFUSE;
					r = ne_route(fam, inst, kind, where, &why);
					checks++;
					if (r != want || (r == NE_ROUTE_REFUSE) != (why[0] != 0))
					{
						fails++;
						printf("FAIL family %d installed %d kind %d where %d: route %d, want %d (why \"%s\")\n", fam, inst, kind, where, r, want, why);
					}
				}
	r = ne_route(1, 1, 0, 2, NULL);
	checks++;
	if (r != NE_ROUTE_NATIVE)
		fails++, printf("FAIL a NULL why\n");
	printf("ne_gate: %d checks, %d failed (families 0-2 = BC / unknown: always NATIVE)\n", checks, fails);
	return fails ? 1 : 0;
}
