#ifndef CACHEFILESD_H
#define CACHEFILESD_H

#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>

/*
 * The kernel communications channel is assigned to a particular fd.
 */
extern int cachefd, graveyardfd;
extern bool jumpstart_scan, stop, reap;

/*
 * Basic cache state
 */
struct cache_state {
	bool	need_fsck;
	bool	bound;
	int (*light_fsck)(struct cache_state *state);
	int (*deep_fsck)(struct cache_state *state, bool nofork);
	void (*cleanup)(struct cache_state *state);
};

/*
 * Cache variant definition.
 */
struct cache_variant {
	unsigned format;
	struct cache_state *(*init_cache)(const char *cache_root);
	void (*cachefilesd)(struct cache_state *state) __attribute__((noreturn));
};

/*
 * Daemon configuration
 */
struct command {
	struct command	*next;
	unsigned	len;
	unsigned	line;
	char		data[];
};

struct config {
	int		debug_level;	/* Debugging level for debug() macro */
	int		thrash_limit;	/* Max number of retries when we fail to cull anything */
	bool		no_sys_log;	/* Don't log to syslog if true */
	bool		no_daemonise;	/* Don't daemonise if true */
	bool		dont_cull;	/* Don't ever cull if true */
	bool		scan_only;	/* Only perform offline scan; don't talk to kernel */
	bool		force_scan;	/* Force a deep scan */
	unsigned	culltable_shift; /* log2(culltable_size) */
	unsigned	culltable_size;	/* Number of entries in cull table */
	char		*config_file;	/* Configuration file path */
	char		*dev_file;	/* Device file to use to interface to the kernel */
	char		*proc_file;	/* Proc file that might be used instead of dev_file */
	char		*pid_file;	/* Path of file to write pid into */
	char		*cache_root;	/* Root dir of cache */
	char		*graveyard_path; /* Path of graveyard directory */
	struct command	*commands;	/* Commands to send to the kernel */
	unsigned long	page_size;	/* Size of page */
	unsigned long	open_max;	/* Maximum number of open files */
};

extern struct config cfg;

/*
 * Kernel state
 */
struct kernel_state {
	unsigned long long brun, bcull, bstop, frun, fcull, fstop;
	bool cull;
	bool need_fsck;
	unsigned format;
};

extern struct kernel_state kernel;

/* cachefilesd.c */
extern void sigio(int sig);
extern void sigalrm(int sig);
extern void read_cache_state(void);
extern void open_graveyard(void);
extern void reap_graveyard(void);

/* config.c */
extern void parse_arguments(int argc, char *argv[]);
extern void parse_config_file(void);

/* format_1.c */
extern struct cache_variant format_1_cache;

/* format_2.c */
extern struct cache_variant format_2_cache;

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
