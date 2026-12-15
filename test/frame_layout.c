/* Gibt die Offsets von struct interrupt_frame aus (Eingabe fuer check_isr_layout.py). */
#include <stdio.h>
#include "interrupts.h"
#define P(f) printf("%s %zu\n", #f, offsetof(struct interrupt_frame, f))
int main(void)
{
    P(r15); P(r14); P(r13); P(r12); P(r11); P(r10); P(r9); P(r8);
    P(rbp); P(rdi); P(rsi); P(rdx); P(rcx); P(rbx); P(rax);
    P(vector); P(error_code); P(rip); P(cs); P(rflags); P(rsp); P(ss);
    printf("SIZE %zu\n", sizeof(struct interrupt_frame));
    return 0;
}
