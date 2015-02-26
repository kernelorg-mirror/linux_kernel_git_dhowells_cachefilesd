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
#define info(FMT,...)		__message(0,  LOG_INFO,   FMT"\n" ,##__VA_ARGS__)
#define debug(DL, FMT,...)	__message(DL, LOG_DEBUG,  FMT"\n" ,##__VA_ARGS__)
#define debug_nocr(DL, FMT,...)	__message(DL, LOG_DEBUG,  FMT     ,##__VA_ARGS__)

#endif /* DEBUG_H */
