#ifndef ORION_TINYCC_STDIO_H
#define ORION_TINYCC_STDIO_H
#include <stddef.h>
#include <stdarg.h>
typedef struct OrionFILE FILE;
extern FILE *stdin;
extern FILE *stdout;
extern FILE *stderr;
#define EOF (-1)
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
int printf(const char *format, ...);
int fprintf(FILE *stream, const char *format, ...);
int vfprintf(FILE *stream, const char *format, va_list arguments);
int snprintf(char *buffer, size_t capacity, const char *format, ...);
int sprintf(char *buffer, const char *format, ...);
int vsnprintf(char *buffer, size_t capacity, const char *format, va_list arguments);
int puts(const char *text);
int putchar(int value);
int getchar(void);
char *fgets(char *buffer, int size, FILE *stream);
FILE *fopen(const char *path, const char *mode);
FILE *fdopen(int descriptor, const char *mode);
int fclose(FILE *stream);
int fflush(FILE *stream);
size_t fread(void *buffer, size_t size, size_t count, FILE *stream);
size_t fwrite(const void *buffer, size_t size, size_t count, FILE *stream);
int fseek(FILE *stream, long offset, int origin);
long ftell(FILE *stream);
int fgetc(FILE *stream);
int fputc(int value, FILE *stream);
int fputs(const char *text, FILE *stream);
#endif
