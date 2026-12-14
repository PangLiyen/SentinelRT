#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    /* Fail loudly so a stub is never mistaken for a running service. */
    fputs("sentinel_actuator_guard: not implemented\n", stderr);
    return EXIT_FAILURE;
}
