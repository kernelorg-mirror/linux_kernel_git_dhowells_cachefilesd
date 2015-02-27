/* Format 2 cache handling.
 *
 * Copyright (C) 2013 Red Hat, Inc. All Rights Reserved.
 * Written by John Snow (jsnow@redhat.com)
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public Licence
 * as published by the Free Software Foundation; either version
 * 2 of the Licence, or (at your option) any later version.
 */

#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/statfs.h>
#include <sys/poll.h>

#include "common/cachefilesd.h"
#include "format_2.h"
#include "common/fsck.h"
#include "common/debug.h"
#include "format_2_cull.h"

DIR *rootdir = NULL;
static int nopendir = 0;

/* ranked order of cullable objects */
static struct queue *cullq;

static char *graveyardpath;

static int cull;
static int refresh = 0;
static int refresh_rate = 30;

/* cachefilesd currently supports a single cache. */
static struct format_2_state state;


static void open_cache(void);
static struct cache_state *format_2_init_cache(const char *cache_root);
static void format_2_cachefilesd(struct cache_state *state) __attribute__((noreturn));
static void format_2_cleanup(struct cache_state *state);

struct cache_variant format_2_cache = {
	.format		= 2,
	.init_cache	= format_2_init_cache,
	.cachefilesd	= format_2_cachefilesd,
};

/**
 * state_init initializes the cachefilesd_state structure
 * by performing the menial tasks of allocating strings
 * and so forth that point to paths of interest.
 * @param[out] state A handle to the state pointer, so we can allocate the structure.
 * @param root A const string indicating the fscache root directory.
 * @see state_destroy for cleanup.
 * @return An errno-compatible integer.
 */
/*
 * Initialise the cache state
 */
static struct cache_state *format_2_init_cache(const char *cache_root)
{
	state.rootdir = cache_root;

	if (asprintf(&state.indexfile, "%s/cull_index", cache_root) == -1)
		oserror("Unable to generate indexfile string");

	if (asprintf(&state.atimefile, "%s/cull_atimes", cache_root) == -1)
		oserror("Unable to generate atimefile string");

	state.pagesize = getpagesize();
	state.state.light_fsck = format_2_light_fsck;
	state.state.deep_fsck = format_2_deep_fsck;
	state.state.cleanup = format_2_cleanup;
	return &state.state;
}

/*****************************************************************************/
/*
 * open the cache directories
 */
static void open_cache(void)
{
	char buffer[PATH_MAX + 1];

	/* open the cache directory so we can scan it */
	snprintf(buffer, PATH_MAX, "%s/cache", cfg.cache_root);

	rootdir = opendir(buffer);
	if (!rootdir)
		oserror("Unable to open cache directory");
	nopendir++;

	if (graveyardfd < 1)
		open_graveyard();
}

/*****************************************************************************/
/*
 * manage the cache
 */
static void format_2_cachefilesd(struct cache_state *c_state)
{
	struct timeval tv;
	/* wolfram alpha tells me that an 8 byte unsigned value in usecs
	 * can span about 584.6 average gregorian millennia,
	 * so we probably don't have to worry about overflow. */
	size_t usecs;
	sigset_t sigs, osigs;
	int rc;

	struct pollfd pollfds[1] = {
		[0] = {
			.fd	= cachefd,
			.events	= POLLIN,
		},
	};

	notice("Daemon Started");

	/* Now that the scan is completed and we have state, create a
	 * culling queue associated with this state.
	 */
	if (!cfg.dont_cull)
		cullq = new_queue(cfg.culltable_shift, &state);

	/* open the cache directories */
	open_cache();

	/* we need to disable I/O and termination signals so they're only
	 * caught at appropriate times
	 */
	sigemptyset(&sigs);
	sigaddset(&sigs, SIGIO);
	sigaddset(&sigs, SIGINT);
	sigaddset(&sigs, SIGTERM);

	/* check the graveyard for graves */
	reap_graveyard();

	while (!stop) {
		read_cache_state();

		/* sleep without racing on reap and cull with the signal
		 * handlers */
		if (!jumpstart_scan && !reap && !cull &&
		    !(state.state.need_fsck && !state.fsck_running)) {
			if (sigprocmask(SIG_BLOCK, &sigs, &osigs) < 0)
				oserror("Unable to block signals");

			if (!reap && !cull) {
				if (ppoll(pollfds, 1, NULL, &osigs) < 0 &&
				    errno != EINTR)
					oserror("Unable to suspend process");
			}

			if (sigprocmask(SIG_UNBLOCK, &sigs, NULL) < 0)
				oserror("Unable to unblock signals");

			read_cache_state();
		}

		/* If we need to check the consistency of the culling index,
		 * either at request from the kernel or from an earlier
		 * preliminary scan, fork off a process to handle this.
		 */
		if (state.state.need_fsck && !state.fsck_running) {
			/* format_2_deep_fsck(..., true) will set fsck_running = true. */
			rc = format_2_deep_fsck(&state.state, true);
			if (rc)
				error("Error creating scanning process.");
		}

		if (cfg.dont_cull) {
			cull = 0;
		} else {
			/* Is our queue empty? build a new one. */
			if (jumpstart_scan || (refresh & !cullq->ready)) {
				if (cullq->ready || cullq->youngest != -1 || cullq->oldest != 0) {
					debug(2, "Warning: jumpstart_scan ordered when table non-empty.");
					refresh = 1;
					continue;
				}

				jumpstart_scan = 0;
				refresh = 0;

				if (!stop) {
					debug(2, "Building Cull Queue.");
					timer_start(&tv);
					build_cull_queue(cullq, 1);
					usecs = timer_stop(&tv);
					debug(3, "Build time: %lu; oldest: %u, youngest: %u; ready: %d",
					      usecs, cullq->oldest, cullq->youngest, cullq->ready);

					/* Order a refresh of the queue in 30 secs. */
					signal(SIGALRM, sigalrm);
					alarm(refresh_rate);
				}
			}

			/* Is it time to refresh our queue? do so. */
			if (refresh) {
				refresh = 0;

				if (!cullq->ready) {
					debug(2, "Refresh requested, but queue not ready. ordering new build.");
					jumpstart_scan = 1;
					continue;
				}

				debug(3, "Refreshing queue");
				timer_start(&tv);
				queue_refresh(cullq);
				usecs = timer_stop(&tv);
				debug(3, "Refresh time: %lu; oldest: %u, youngest: %u; ready: %d",
				      usecs, cullq->oldest, cullq->youngest, cullq->ready);

				/* And make sure to order another refresh. */
				signal(SIGALRM, sigalrm);
				alarm(refresh_rate);
			}

			/* Do we need to cull something? */
			if (cull) {
				/* We've got stuff ready to cull: */
				if (cullq->ready) {
					debug(3, "Invoking cull_objects,");
					cull_objects(cullq);
					if (cullq->thrash > cfg.thrash_limit)
						error("Error: Can't find anything to cull! Giving up.");
					else if (cullq->thrash)
						debug(0, "Warning: thrashing... (%u)", cullq->thrash);
				}
				/* We need to find things to cull: */
				else {
					debug(3, "Cull requested, but table not ready.");
					jumpstart_scan = 1;
				}
			}
		}

		if (reap) {
			debug(3, "Cleaning the graveyard ...");
			reap_graveyard();
			debug(3, "...Done cleaning the graveyard.");
		}
	}

	c_state->cleanup(&state.state);
	notice("Daemon Terminated");
	exit(0);
}

/**
 * state_destroy frees any memory and closes any open handles
 * that were opened by state_init, or the subsequent scan(s).
 * @param[in,out] state A pointer to the handle of the cachefilesd_state structure to destroy.
 * @return void. Any errors will terminate the program.
 */
static void state_destroy(void)
{
	if (state.scan) {
		format_2_destroy_scan_state(&state);
		state.scan = NULL; /* dead horse */
	}

	free(state.indexfile);
	state.indexfile = NULL;

	free(state.atimefile);
	state.atimefile = NULL;
}

/**
 * To appease valgrind, primarily.
 */
static void format_2_cleanup(struct cache_state *state)
{
	if (rootdir) {
		closedir(rootdir);
		rootdir = NULL;
	}

	state_destroy();
	free(graveyardpath);
	free(cfg.cache_root);

	if (cullq) {
		delete_queue(cullq);
		cullq = NULL;
	}

	graveyardpath = NULL;
	cfg.cache_root = NULL;
}
