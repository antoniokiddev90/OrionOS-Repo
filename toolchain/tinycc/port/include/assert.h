#ifndef ORION_TINYCC_ASSERT_H
#define ORION_TINYCC_ASSERT_H
void __assert_fail(const char *expression, const char *file, unsigned line, const char *function);
#define assert(expression) ((expression) ? (void)0 : __assert_fail(#expression, __FILE__, __LINE__, __func__))
#endif
