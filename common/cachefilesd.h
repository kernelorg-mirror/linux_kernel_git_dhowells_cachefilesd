#ifndef CACHEFILESD_H
#define CACHEFILESD_H

#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>

/*
 * The kernel communications channel is assigned to a particular fd.
 */
#define cachefd 3

extern int graveyardfd;
extern int stop;

/*
 * Branch prediction.
 */
#define likely(x)	__builtin_expect((x), 1)
#define unlikely(x)	__builtin_expect((x), 0)

#define offsetof(a, b) __builtin_offsetof(a, b)
#define container_of(ptr, type, member) ({			\
	const typeof( ((type *)0)->member ) *__mptr = (ptr);	\
	(type *)( (char *)__mptr - offsetof(type,member) );})

#endif /* CACHEFILESD_H */
