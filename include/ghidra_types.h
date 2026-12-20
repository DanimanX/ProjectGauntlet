#ifndef PROJECTGAUNTLET_GHIDRA_TYPES_H
#define PROJECTGAUNTLET_GHIDRA_TYPES_H

#include "sh2.h"

typedef u8  undefined;
typedef u8  undefined1;
typedef u16 undefined2;
typedef u32 undefined3;
typedef u32 undefined4;
typedef u64 undefined8;
typedef u8  byte;
typedef u16 ushort;
typedef u32 uint;
typedef u32 uint3;
typedef s32 int3;
typedef u32 ulong;
typedef s64 longlong;
typedef u64 ulonglong;
typedef u8  bool;
typedef u32 code();

#ifndef true
#define true 1
#endif
#ifndef false
#define false 0
#endif

#define CONCAT11(a, b) ((u16)(((u16)(u8)(a) << 8) | (u8)(b)))
#define CONCAT13(a, b) ((u32)(((u32)(u8)(a) << 24) | ((u32)(b) & 0x00FFFFFFu)))
#define CONCAT21(a, b) ((u32)(((u32)(u16)(a) << 8) | (u8)(b)))
#define CONCAT22(a, b) ((u32)(((u32)(u16)(a) << 16) | (u16)(b)))
#define CONCAT31(a, b) ((u32)(((u32)(a) << 8) | (u8)(b)))
#define CONCAT44(a, b) ((u64)(((u64)(u32)(a) << 32) | (u32)(b)))
#define ZEXT48(a)      ((u64)(u32)(a))
typedef u8 BADSPACEBASE;
static u8 *register0x0000003c;

static inline void halt_baddata(void) { for (;;) {} }
static inline void swi(int x) { (void)x; }
static inline u32  trap(int x) { (void)x; return 0; }

#endif /* PROJECTGAUNTLET_GHIDRA_TYPES_H */
