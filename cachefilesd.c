/* CacheFiles userspace management daemon
 *
 * Copyright (C) 2006-2007 Red Hat, Inc. All Rights Reserved.
 * Written by David Howells (dhowells@redhat.com)
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version
 * 2 of the License, or (at your option) any later version.
 *
 *
 * Configuration file goes in /etc/cachefiles.conf and is of the form:
 *
 *	dir /var/cache/fscache
 *	tag mycache
 *	brun 10%
 *	bcull 7%
 *	bstop 3%
 *	frun 10%
 *	fcull 7%
 *	fstop 3%
 *
 * Only "dir" is mandatory
 * Blank lines and lines beginning with a hash are comments
 * Trailing spaces are significant
 * There is no character escaping mechanism
 * NUL characters are cause for error
 */

#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/statfs.h>

#include "common/cachefilesd.h"
#include "common/debug.h"

bool jumpstart_scan, stop, reap;

int cachefd = -1, graveyardfd = -1;

/* Current kernel state */
struct kernel_state kernel;

/*****************************************************************************/
/*
 * termination request
 */
static void sigterm(int sig)
{
	stop = true;
}

/*****************************************************************************/
/*
 * the graveyard was populated
 */
void sigio(int sig)
{
	reap = true;
}

/*****************************************************************************/
/*
 * signal to refresh the queue
 */
void sigalrm(int sig)
{
	jumpstart_scan = true;
}

/*****************************************************************************/
/*
 * write the PID file
 */
static void write_pidfile(void)
{
	FILE *pf;

	pf = fopen(cfg.pid_file, "w");
	if (!pf)
		oserror("Unable to open PID file: %s", cfg.pid_file);

	if (fprintf(pf, "%d\n", getpid()) < 0 ||
	    fclose(pf) == EOF)
		oserror("Unable to write PID file: %s", cfg.pid_file);
}

/*****************************************************************************/
/*
 * start up the cache and go
 */
int main(int argc, char *argv[])
{
	struct cache_variant *variant = &format_1_cache;
	struct cache_state *state;
	int nullfd, loop, rc;

	parse_arguments(argc, argv);

	/* read various parameters */
	cfg.page_size = sysconf(_SC_PAGESIZE);
	if (cfg.page_size < 0)
		oserror("Unable to get page size");

	cfg.open_max = sysconf(_SC_OPEN_MAX);
	if (cfg.open_max < 0)
		oserror("Unable to get max open files");

	parse_config_file();

	/* become owned by root */
	if (setresuid(0, 0, 0) < 0)
		oserror("Unable to set UID to 0");

	if (setresgid(0, 0, 0) < 0)
		oserror("Unable to set GID to 0");

	/* just in case... */
	sync();

	/* open the devfile or the procfile on fd 3 */
	cachefd = open(cfg.dev_file, O_RDWR);
	if (cachefd < 0) {
		if (errno != ENOENT)
			oserror("Unable to open %s", cfg.dev_file);

		cachefd = open(cfg.proc_file, O_RDWR);
		if (cachefd < 0) {
			if (errno == ENOENT)
				oserror("Unable to open %s", cfg.dev_file);
			oserror("Unable to open %s", cfg.proc_file);
		}
	}

	read_cache_state();

	switch (kernel.format) {
	case 1:
		variant = &format_1_cache;
		break;
	case 2:
		variant = &format_2_cache;
		break;
	default:
		error("Unsupported cache format %d reported by kernel\n", kernel.format);
	}

	info("Kernel is expecting a format %u cache", variant->format);

	/* If we're only doing a scan, we don't keep the connection to the
	 * kernel module open.  We needed it to find out what version of cache
	 * the kernel is going to do, but we if we aren't going to actually
	 * bind the cache, there's no point in keeping it further.
	 */
	if (cfg.scan_only) {
		close(cachefd);
		cachefd = -1;
	}

	/* open /dev/null */
	nullfd = open("/dev/null", O_RDWR);
	if (nullfd < 0)
		oserror("Unable to open /dev/null");

	/* leave stdin, stdout, stderr and cachefd open only */
	if (nullfd != 0)
		dup2(nullfd, 0);
	if (nullfd != 1)
		dup2(nullfd, 1);

	for (loop = 3; loop < cfg.open_max; loop++)
		if (loop != cachefd)
			close(loop);

	/* set up a connection to syslog whilst we still can (the bind command
	 * will give us our own namespace with no /dev/log */
	open_syslog();

	/* pass the config options over to the kernel module */
	info("Configuring cache");
	while (cfg.commands) {
		struct command *cmd = cfg.commands;
		unsigned lineno = cmd->line;

		if (!cfg.scan_only) {
			if (write(cachefd, cmd->data, cmd->len) < 0) {
				if (errno == -ENOMEM || errno == -EIO)
					oserror("CacheFiles");
				cfgerror("CacheFiles gave config error: %m");
			}
		}
		cfg.commands = cmd->next;
		free(cmd);
	}

	state = variant->init_cache(cfg.cache_root);

	if (cfg.force_scan || cfg.scan_only) {
		if (!state->light_fsck) {
			info("No fsck available for variant");
			if (cfg.scan_only)
				exit(0);
		} else {
			/* Perform a quick scan. If problems are identified,
			 * need_fsck will be set to true, and we can handle
			 * this with a deep scan after we bind the cache.
			 */
			if ((rc = state->light_fsck(state))) {
				debug(0, "Error during preliminary sanity check.");
				return rc;
			}

			if (!state->need_fsck) {
				info("No problems detected.");
				if (cfg.force_scan)
					info("If you wish to FORCE a thorough scan, re-run with -F.");
			}

			/* Don't clobber problems if they were already found */
			if (!state->need_fsck)
				state->need_fsck = cfg.force_scan;

			/* We intend to scan-only, then jump ship. */
			if (cfg.scan_only) {
				if (state->need_fsck) {
					/* needed for deleting files while detached from kernel. */
					open_graveyard();

					/* kick off the party; do not fork/detach. */
					rc = state->deep_fsck(state, false);
					if (rc)
						debug(0, "Encountered issues during deep scan.");
					else
						info("cull_index fsck completed successfully.");
				}
				if (state->cleanup)
					state->cleanup(state);
				return rc;
			}
		}
	}

	info("About to bind cache");

	/* now issue the bind command */
	if (write(cachefd, "bind", 4) < 0)
		oserror("CacheFiles bind failed");
	state->bound = true;
	info("Bound cache");

	signal(SIGTERM, sigterm);
	signal(SIGINT, sigterm);

	/* we now have a live cache - daemonise the process */
	if (!cfg.no_daemonise) {
		if (!cfg.debug_level)
			dup2(1, 2);

		switch (fork()) {
		case -1:
			oserror("fork");

		case 0:
			if (cfg.debug_level)
				fprintf(stderr, "Daemon PID %d\n", getpid());

			signal(SIGTTIN, SIG_IGN);
			signal(SIGTTOU, SIG_IGN);
			signal(SIGTSTP, SIG_IGN);
			setsid();
			write_pidfile();
			variant->cachefilesd(state);

		default:
			break;
		}
	}
	else {
		variant->cachefilesd(state);
	}

	exit(0);
}

/*****************************************************************************/
/*
 * read the cache state
 */
void read_cache_state(void)
{
	char buffer[4096 + 1], *tok, *next, *arg;
	int n;

	n = read(cachefd, buffer, sizeof(buffer) - 1);
	if (n < 0)
		oserror("Unable to read cache state");
	buffer[n] = '\0';

	kernel.format = 1;

	tok = buffer;
	do {
		next = strpbrk(tok, " \t");
		if (next)
			*next++ = '\0';

		arg = strchr(tok, '=');
		if (arg) {
			*arg++ = '\0';
		} else {
			debug(0, "Warning: malformed output from kernel, missing arg to [%s]", tok);
			continue;
		}

		if (strcmp(tok, "cull") == 0)
			kernel.cull = strtoul(arg, NULL, 0);
		else if (strcmp(tok, "fsck") == 0)
			kernel.need_fsck |= strtoul(arg, NULL, 0);
		else if (strcmp(tok, "brun") == 0)
			kernel.brun = strtoull(arg, NULL, 16);
		else if (strcmp(tok, "bcull") == 0)
			kernel.bcull = strtoull(arg, NULL, 16);
		else if (strcmp(tok, "bstop") == 0)
			kernel.bstop = strtoull(arg, NULL, 16);
		else if (strcmp(tok, "frun") == 0)
			kernel.frun = strtoull(arg, NULL, 16);
		else if (strcmp(tok, "fcull") == 0)
			kernel.fcull = strtoull(arg, NULL, 16);
		else if (strcmp(tok, "fstop") == 0)
			kernel.fstop = strtoull(arg, NULL, 16);
		else if (strcmp(tok, "format") == 0)
			kernel.format = strtoul(arg, NULL, 10);

	} while ((tok = next));
}

/*
 * Open the graveyard
 */
void open_graveyard(void)
{
	struct statfs sfs;
	int tmp;

	/* open the graveyard so we can set a notification on it */
	if (asprintf(&cfg.graveyard_path, "%s/graveyard", cfg.cache_root) < 0)
		oserror("Unable to copy graveyard name");

	tmp = open(cfg.graveyard_path, O_DIRECTORY);
	if (tmp < 0)
		oserror("Unable to open graveyard directory");

	if (fstatfs(tmp, &sfs) < 0)
		oserror("Unable to stat cache filesystem");

	if (sfs.f_bsize == -1 ||
	    sfs.f_blocks == -1 ||
	    sfs.f_bfree == -1 ||
	    sfs.f_bavail == -1)
		error("Backing filesystem returns unusable statistics through fstatfs()");

	graveyardfd = tmp;
}

/*****************************************************************************/
/*
 * recursively remove dead stuff from the graveyard
 */
static void reap_graveyard_aux(const char *dirname)
{
	struct dirent dirent, *de;
	DIR *dir;
	int deleted, ret;

	if (chdir(dirname) < 0)
		oserror("chdir failed");

	dir = opendir(".");
	if (!dir)
		oserror("Unable to open grave dir %s", dirname);

	do {
		/* removing directory entries may cause us to skip when reading
		 * them */
		rewinddir(dir);
		deleted = 0;

		while (ret = readdir_r(dir, &dirent, &de),
		       ret == 0 && de != NULL
		       ) {
			/* ignore "." and ".." */
			if (dirent.d_name[0] == '.') {
				if (dirent.d_name[1] == '\0')
					continue;
				if (dirent.d_name[1] == '.' ||
				    dirent.d_name[1] == '\0')
					continue;
			}

			deleted = 1;

			/* attempt to unlink non-directory files */
			if (dirent.d_type != DT_DIR) {
				debug(1, "unlink %s", dirent.d_name);
				if (unlink(dirent.d_name) == 0)
					continue;
				if (errno != EISDIR)
					oserror("Unable to unlink file %s",
						dirent.d_name);
			}

			/* recurse into directories */
			memcpy(&dirent, de, sizeof(dirent));

			reap_graveyard_aux(dirent.d_name);

			/* which we then attempt to remove */
			debug(1, "rmdir %s", dirent.d_name);
			if (rmdir(dirent.d_name) < 0)
				oserror("Unable to remove dir %s", dirent.d_name);
		}

		if (ret < 0)
			oserror("Unable to read dir %s", dirname);
	} while (deleted);

	closedir(dir);

	if (chdir("..") < 0)
		oserror("Unable to chdir to ..");
}

/*****************************************************************************/
/*
 * check the graveyard directory for graves to delete
 */
void reap_graveyard(void)
{
	/* set a one-shot notification to catch more graves appearing */
	reap = 0;
	signal(SIGIO, sigio);
	if (fcntl(graveyardfd, F_NOTIFY, DN_CREATE) < 0)
		oserror("unable to set notification on graveyard");

	reap_graveyard_aux(cfg.graveyard_path);
}
