/* Wird per -include in elf64.c eingebunden: simulierter physischer Speicher. */
#include <stdint.h>
void *sim_ptr(uint64_t phys);
