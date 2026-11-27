#ifndef ORION_TINYCC_STDLIB_H
#define ORION_TINYCC_STDLIB_H
#include <stddef.h>
void abort(void);
void exit(int status);
void *_Exit(int status);
void *malloc(size_t size);
void *calloc(size_t count, size_t size);
void *realloc(void *pointer, size_t size);
void free(void *pointer);
int atoi(const char *text);
long strtol(const char *text, char **end, int base);
unsigned long strtoul(const char *text, char **end, int base);
unsigned long long strtoull(const char *text, char **end, int base);
long double strtold(const char *text, char **end);
char *getenv(const char *name);
char *realpath(const char *path, char *resolved);
#endif
