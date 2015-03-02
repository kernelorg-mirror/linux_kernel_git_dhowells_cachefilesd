/* Format 2 cache definitions
 *
 * Copyright (C) 2013 Red Hat, Inc. All Rights Reserved.
 * Written by John Snow (jsnow@redhat.com)
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public Licence
 * as published by the Free Software Foundation; either version
 * 2 of the Licence, or (at your option) any later version.
 */

#ifndef FORMAT_2_H
#define FORMAT_2_H

#include <limits.h>
#include "common/xattr.h"

/*
 * In case the xattr representation of time is changed to accommodate
 * caches in use for longer than 136 years
 */
typedef uint32_t atime_t;
typedef uint32_t slot_t;

/**
 * The format of an entity in the culling index.
 * It is similar to a struct file_handle,
 * except we use uint8_t instead of uint32_t,
 * and we pack this record tightly for disk storage.
 */
struct index_record {
	uint8_t	len;   /**< Size in bytes of the fh array only. */
	uint8_t	type;  /**< The type of file referenced. */
	uint8_t	fh[0]; /**< The file handle data. */
} __attribute__ ((packed));


/**
 * The format of the xattr stored on a cache object.
 */
struct cache_xattr {
	slot_t	cullslot;  /**< Which cull slot the object is associated with. */
	uint8_t	type;	  /**< The type of file (@see struct index_record) */
	uint8_t	data[];	  /**< The remaining xattr data, including file handle.) */
} __attribute__ ((packed));


/**
 * An extension of generic_xattr to include the cache_xattr type specifically.
 */
struct cache_xattr_usr {
	struct generic_xattr xattr;	/**< File Descriptor, Buffer Length, then Data [as below] */
	struct cache_xattr cachedata;	/**< Cullslot, File Type, then remaining xattr data. */
} __attribute__ ((packed));

/* xattr attribute names. */
#define index_xattr "user.CacheFiles.cull_index" /**< The cull_index xattr name. */
#define atime_xattr "user.CacheFiles.atime_base" /**< The cull_atimes xattr name. */
#define slot_xattr "user.CacheFiles.cache"	 /**< Cache object xattr name. */


/**
 * Represents the state of a particular cache.
 * Includes statistics about the cache indices,
 * used in cache verification and culling queue building.
 */
struct format_2_state {
	struct cache_state state;
	size_t index_size;	  /**< size of the cull_index file. */
	size_t atime_size;	  /**< size of the cull_atimes file. */
	unsigned long atime_base; /**< What's the relative atime base of the atimes file? */
	unsigned int ent_size;	  /**< What's the size of an entity in the cull_index file? */
	unsigned int pagesize;	  /**< What's the size of one page of memory? */
	unsigned int num_indices; /**< How many indices do we have in the cull_index file? */
	unsigned int num_atimes;  /**< How many indices do we have in the cull_atimes file? */
	unsigned int num_perpage; /**< How many entities can we fit per-page? */

	const char *rootdir;	  /**< path to the root of the cache */
	char *indexfile;	  /**< path to the cull_index file */
	char *atimefile;	  /**< path to the cull_atimes file */

	struct scan_state *scan;  /**< Scanning state, to be used for a deep scan. */

	bool read;		  /**< Have we successfully read the state yet? */
	bool fsck_running;	  /**< Are we running an index check right now? */
};

/*
 * Some special values for cullslots.
 */
enum cullslot {
	CACHEFILES_NO_CULL_SLOT = UINT_MAX,
	CACHEFILES_PINNED	= (UINT_MAX - 1)
};

/*
 * Inline functions for getting byte-offsets into cull_index and
 * cull_atimes
 */
__attribute__((pure))
static inline size_t foffset(slot_t slot,
			     unsigned pagesize,
			     unsigned perpage,
			     unsigned entsize)
{
	div_t offset = div(slot, perpage);
	return (offset.quot * pagesize) + (offset.rem * entsize);
}

__attribute__((pure))
static inline size_t fpageno(slot_t slot, unsigned perpage)
{
	return slot / perpage;
}


#endif /* FORMAT_2_H */
