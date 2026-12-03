/* sim build: force-included into the sources of the app only (never into the simulator or the scenarios).
 * 2.0: the heap of the app is counted. Every malloc() / free() of the app goes through the simulator (sim_impl.c, "the heap of the
 * app"), which keeps what the firmware's heap would give each block live and at its peak; the objects the firmware allocates for
 * the app (threads and their stacks, mutexes, views and models, the dispatcher, the stream buffer, files, strings) are counted at
 * their firmware sizes there too. <stdlib.h> comes first, so its own declarations are not renamed. */
#pragma once
#include <stdlib.h>
#include <string.h>
void* sim_app_malloc(size_t size);
void sim_app_free(void* block);
#define malloc(size) sim_app_malloc(size)
#define free(block) sim_app_free(block)
