/*
 * game.h — game-specific types (grows as the decompilation progresses)
 *
 * Nothing here is guessed: structs are added only after their layout is
 * confirmed against the binary (field offsets read from code) or against a
 * validated Ghidra structure. Until then, keep signatures in the .c files.
 */
#ifndef FIREHEARTH_GAME_H
#define FIREHEARTH_GAME_H

#include "sh2.h"
#include "saturn_hw.h"

/* TODO: fill in when the first structs are recovered, e.g.
 *
 *   typedef struct {
 *       u16 mode;
 *       u16 frame;
 *       ...
 *   } GameState;
 */

#endif /* FIREHEARTH_GAME_H */
