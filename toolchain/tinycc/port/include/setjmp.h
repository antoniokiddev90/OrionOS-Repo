#ifndef ORION_TINYCC_SETJMP_H
#define ORION_TINYCC_SETJMP_H
typedef long jmp_buf[8];
int _setjmp(jmp_buf environment);
#define setjmp(environment) _setjmp(environment)
void longjmp(jmp_buf environment, int value);
#endif
