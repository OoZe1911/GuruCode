/* Only if the user says FPU or coprocessor: how to compile for it. */

/* Compile: vc -cpu=68020 -fpu=68881 fpu.c -o fpu -lm881 -lauto -lamiga

   -lm881 replaces -lmieee: never use both. Same options for a 68882, 68040 or 68060.
   Calculations with double are several times faster, but the program crashes on an
   Amiga without FPU: tell the user. If the user did not say FPU or coprocessor,
   not even for speed, compile as usual: the program must run everywhere.

   An existing source needs no change: only compile it with this command.
   In a new program, main checks the FPU first, as below. Keep every calculation with
   float or double out of main: the compiler may use the FPU as soon as a function
   begins. */

#include <stdio.h>
#include <math.h>
#include <exec/execbase.h>
#include <proto/exec.h>

static void calculate(void)
{
    double sum = 0.0;
    int i;

    for (i = 1; i <= 10000; i++) sum += sqrt(i);
    printf("Sum of the square roots: %.6f\n", sum);
}

int main(void)
{
    if (!(SysBase->AttnFlags & AFF_68881)) {    /* also set by a 68882, 68040, 68060 */
        printf("This program needs an FPU.\n");
        return 20;
    }
    calculate();
    return 0;
}
