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
#include "common/cachefilesd.h"

struct config cfg = {
	.config_file	= "/etc/cachefilesd.conf",
	.dev_file	= "/dev/cachefiles",
	.proc_file	= "/proc/fs/cachefiles",
	.pid_file	= "/var/run/cachefilesd.pid",
};
