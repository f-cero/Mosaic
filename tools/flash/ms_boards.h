/* SPDX-License-Identifier: Apache-2.0 */
/* Board registry: the boards you own, what each one runs, and where it was
 * last seen. A board keeps its identity across replugs and COM-port changes. */
#ifndef MS_BOARDS_H
#define MS_BOARDS_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    char name[32];
    char chip[16];
    char modules[256];
    char port[64];
    char image[64];
    int node;
} ms_board_t;

/* $MOSAIC_HOME/boards, else $HOME/.mosaic/boards */
int ms_boards_path(char *out, size_t cap);

int ms_boards_add(const ms_board_t *b, char *err, size_t errcap);
int ms_boards_find(const char *name, ms_board_t *out);
int ms_boards_remove(const char *name, char *err, size_t errcap);
/* Calls fn for each record; returns the count. */
int ms_boards_each(void (*fn)(const ms_board_t *, void *), void *ctx);
int ms_boards_set_image(const char *name, const char *image, const char *port);

#endif
