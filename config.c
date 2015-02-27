/* Parse arguments and configuration
 *
 * Copyright (C) 2015 Red Hat, Inc. All Rights Reserved.
 * Written by David Howells (dhowells@redhat.com)
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public Licence
 * as published by the Free Software Foundation; either version
 * 2 of the Licence, or (at your option) any later version.
 */

#include <stdio.h>
#include <string.h>
#include <getopt.h>

#include "version.h"
#include "common/cachefilesd.h"
#include "common/debug.h"

struct config cfg = {
	.config_file	= "/etc/cachefilesd.conf",
	.dev_file	= "/dev/cachefiles",
	.proc_file	= "/proc/fs/cachefiles",
	.pid_file	= "/var/run/cachefilesd.pid",
};

static __attribute__((noreturn))
void version(void)
{
	printf("cachefilesd version " CACHEFILESD_VERSION "\n");
	exit(0);
}

static __attribute__((noreturn))
void help(void)
{
	fprintf(stderr,
		"Format:\n"
		"  /sbin/cachefilesd [-d]* [-s] [-n] [-p <pidfile>] [-f <configfile>]\n"
		"  /sbin/cachefilesd -v\n"
		"\n"
		"Options:\n"
		"  -d\tIncrease debugging level (cumulative)\n"
		"  -n\tDon't daemonise the process\n"
		"  -s\tMessage output to stderr instead of syslog\n"
		"  -p <pidfile>\tWrite the PID into the file\n"
		"  -f <configfile>\n"
		"  -v\tPrint version and exit\n"
		"\tRead the specified configuration file instead of"
		" /etc/cachefiles.conf\n");

	exit(2);
}

/*
 * Parse the command line arguments.
 */
void parse_arguments(int argc, char *argv[])
{
	int opt;

	/* handle help request */
	if (argc == 2 && strcmp(argv[1], "--help") == 0)
		help();

	if (argc == 2 && strcmp(argv[1], "--version") == 0)
		version();

	/* parse the arguments */
	while (opt = getopt(argc, argv, "dsnf:p:v"),
	       opt != EOF
	       ) {
		switch (opt) {
		case 'd':
			/* turn on debugging */
			cfg.debug_level++;
			break;

		case 's':
			/* disable syslog writing */
			cfg.no_sys_log = true;
			break;

		case 'n':
			/* don't daemonise */
			cfg.no_daemonise = true;
			break;

		case 'f':
			/* use a specific config file */
			cfg.config_file = optarg;
			break;

		case 'p':
			/* use a specific PID file */
			cfg.pid_file = optarg;
			break;

		case 'v':
			/* print the version and exit */
			version();

		default:
			opterror("Unknown commandline option '%c'", optopt);
		}
	}
}
