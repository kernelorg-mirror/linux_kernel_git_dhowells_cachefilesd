/**
 * @file fsck.h
 * @author John Huston
 */
#ifndef FSCK_H
#define FSCK_H

#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include <limits.h>
#include <pthread.h>
#include <semaphore.h>
#include "cachefilesd.h"
#include "xattr.h"
#include "format_2.h"

/**
 * scan_state represents a bookmark that keeps
 * place of where we are in an index scan operation.
 */
struct scan_state {
	bool duplicate_pass;	/**< Is this our second pass? */
	bool indices_open;	/**< Are the indices open? */
	bool page_loaded;	/**< Do we have a page/mmap open? */
	bool dirty;		/**< Are our buffers dirty? */

	size_t pageno;		/**< What page number are we on? */
	slot_t index;		/**< What slot number are we looking at? */
	slot_t local_index;	/**< What slot is this relative to the page? */

	size_t fixes;		/**< How many remedial actions did we apply? */
	size_t loads;		/**< How many pageloads/mmaps did we do? */

	struct index_record *r; /**< Pointer to the entity referenced by index */

#ifndef BUFFER
	int index_fd;		/**< File descriptor for culling index */
	int atime_fd;		/**< File descriptor for atimes index */
	size_t map_delta;	/**< For atime mmap: distance to nearest page boundary. */
#else
	FILE *indexfh;		/**< open FILE structure for the index */
	FILE *atimefh;		/**< open FILE structure for the atimes */
#endif
	unsigned char *buffer;	/**< Pointer to a page's worth of entities. */
	atime_t *abuffer;	/**< Pointer to a page's worth of atimes. */
};


/* Exported Functions */
extern int format_2_light_fsck(struct cache_state *);
extern int format_2_deep_fsck(struct cache_state *, bool fork);
extern void format_2_destroy_scan_state(struct format_2_state *);

#endif /* FSCK_H */
