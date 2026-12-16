#ifndef _SPHERA_STDLIB_H
#define _SPHERA_STDLIB_H
#include <stddef.h>
void *malloc(size_t sz);
void free(void *p);
void *calloc(size_t n, size_t sz);
void *realloc(void *p, size_t sz);
int atoi(const char *s);
double atof(const char *s);
long atol(const char *s);
long strtol(const char *s, char **endp, int base);
unsigned long strtoul(const char *s, char **endp, int base);
int abs(int x);
void exit(int code);
int atexit(void (*fn)(void));
char *getenv(const char *name);
int system(const char *cmd);
void qsort(void *base, size_t nmemb, size_t size, int (*cmp)(const void *, const void *));
#endif
