/* SKIFF - patches: saved chains (effects, order, on/off, every setting).
 * Stored in patches.txt as plain text so they can be backed up or edited on a PC.
 * Effects are stored by their key, so adding new effects never breaks old patches. */
#ifndef SKIFF_PATCH_H
#define SKIFF_PATCH_H
#include <stdio.h>
#include "engine.h"

#define NPATCHES 100
#define NPRESETS 50          /* slots 1-50 hold the presets */
#define OLD_PRESETS 30       /* how many there were in preset version 2 */
#define PRESET_VERSION 3
#define PATCH_NAME 20

typedef struct {
    char name[PATCH_NAME];
    int used;
    float level_db;        /* evens out loudness between patches */
    SlotSpec slot[NSLOTS];
} Patch;

void         patch_init(const char *path);   /* loads, or writes the factory set */
const Patch *patch_get(int i);
void         patch_store(int i, const SlotSpec spec[NSLOTS], const char *name, float level_db);
void         patch_auto_name(const SlotSpec spec[NSLOTS], char *out, int n);
void         patch_rename(int i, const char *name);
int          patch_same(const Patch *p, const SlotSpec spec[NSLOTS]);
int          patch_first_free(void);         /* the first empty slot from 51 up, then any; -1 if they're all taken */
const Patch *patch_original(int i);          /* the preset that came in this slot; NULL from 51 up */
int          patch_is_original(int i);
/* Bring a slot's own preset back. A patch of yours there moves to the first
 * empty slot, so nothing is lost. Returns where it went (i if there was nothing
 * to move), or one of these, and then nothing has changed. */
enum { RESTORE_NONE = -1, RESTORE_SAME = -2, RESTORE_NO_ROOM = -3 };   /* no preset here / it's already there / no empty slot */
int          patch_restore(int i);
/* after upgrading an older patches.txt: where a patch of yours from slots
 * 1-50 went (-1 if it didn't move), and how many moved */
int          patch_moved(int old);
int          patch_moved_count(void);

/* one "slotN = ..." line, shared with state.txt */
void patch_write_slot(FILE *f, int i, const SlotSpec *s);
int  patch_parse_slot(const char *line, int *index, SlotSpec *s);

#endif
