/* Debugging bits.
 *
 * Copyright (C) 2006-2007 Red Hat, Inc. All Rights Reserved.
 * Written by David Howells (dhowells@redhat.com)
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version
 * 2 of the License, or (at your option) any later version.
 *
 */

#ifndef DEBUG_H
#define DEBUG_H

#include <stdlib.h>
#include <syslog.h>
#include <errno.h>
#include <sys/time.h>
#ifdef _USE_VALGRIND
#include <valgrind/memcheck.h>
#endif

extern void open_syslog(void);

__attribute__((noreturn, format(printf, 2, 3)))
extern void __error(int excode, const char *fmt, ...);

#define error(FMT,...)		__error(3, "Internal error: "FMT"\n" ,##__VA_ARGS__)
#define oserror(FMT,...)	__error(1, FMT": errno %d (%m)\n" ,##__VA_ARGS__ ,errno)
#define cfgerror(FMT,...)	__error(2, "%s:%d:"FMT"\n", cfg.config_file, lineno ,##__VA_ARGS__)
#define opterror(FMT,...)	__error(2, FMT"\n" ,##__VA_ARGS__)

__attribute__((format(printf, 3, 4)))
extern void __message(int dlevel, int level, const char *fmt, ...);

#define dperror(FMT,...)	__message(0,  LOG_ERR,    FMT": %m\n", ##__VA_ARGS__)
#define warning(FMT,...)	__message(0,  LOG_WARNING,FMT"\n" ,##__VA_ARGS__)
#define notice(FMT,...)		__message(0,  LOG_NOTICE, FMT"\n" ,##__VA_ARGS__)
#define info(FMT,...)		__message(0,  LOG_INFO,	  FMT"\n" ,##__VA_ARGS__)
#define debug(DL, FMT,...)	__message(DL, LOG_DEBUG,  FMT"\n" ,##__VA_ARGS__)
#define debug_nocr(DL, FMT,...)	__message(DL, LOG_DEBUG,  FMT     ,##__VA_ARGS__)

#define usrerr(cond, act, str, ...)		\
	if ((cond)) {				\
		debug(0, str, ##__VA_ARGS__);	\
		act;				\
	}
#define syserr(cond, rc, act, str, ...)		\
	if ((cond)) {				\
		rc = errno;			\
		dperror(str, ##__VA_ARGS__);	\
		act;				\
	}

#define ret_usrerr(cond, str, ...)			\
	usrerr(cond, return rc, str, ##__VA_ARGS__)
#define jmp_usrerr(cond, branch, str, ...)		\
	usrerr(cond, goto branch, str, ##__VA_ARGS__)
#define ret_syserr(cond, str, ...)			\
	syserr(cond, rc, return rc, str, ##__VA_ARGS__)
#define jmp_syserr(cond, branch, str, ...)			\
	syserr(cond, rc, goto branch, str, ##__VA_ARGS__)

/* Some duration helpers for debugging */
static inline void timer_start(struct timeval *tv)
{
	gettimeofday(tv, NULL);
}

static inline long unsigned timer_stop(const struct timeval *start)
{
	long unsigned i, j;
	struct timeval stop;

	gettimeofday(&stop, NULL);

	i = stop.tv_sec - start->tv_sec;
	j = stop.tv_usec - start->tv_usec;
	j += i * 1000000;
	return j;
}

#endif /* DEBUG_H */
