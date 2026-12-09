# OASIS-PATCH: the one change to the code shared with Oasis

OasisSync copies `util.c`, `util.h`, `dos13.c`, `dos13.h`, `match.c` and `match.h` from Oasis
(github.com/PaulSeibert/amiga-oasis, commit `b787858`, `src/`). SPEC section 7 says they stay unchanged
except for the one patch described here. Nothing in the Oasis repository was touched.

## Why

SPEC section 8 says nothing is allocated per file. The shared `dos_setdate()` (called for every copied
file and for every drawer whose date is set) calls `dos_packet()`, and between them they `AllocMem` and
`FreeMem` a `StandardPacket` (68 bytes), a `MsgPort` (34 bytes) and a 272 byte name buffer on every call:
about 400 bytes per file. It is harmless for the peak (the blocks are freed at once), but it is three
allocations a file, each able to fail with `ERROR_NO_FREE_STORE` in the middle of a copy on a nearly full
512 KB machine, and it breaks the rule. Test T19a counts the `AllocMem` calls of a 28-file run on the
emulator: about 3 per file before the patch, 1 after (the work area).

## What it does

`dos_packet()` and `dos_setdate()` use one static, longword-aligned packet, reply port and name buffer
(about 370 bytes of the program's data, not of the 4 KB stack) instead of allocating them per call.
Behaviour, arguments and results are the same. The only new limit is one call at a time, which holds for a
single process (Oasis and OasisSync both). `dos_space()` (an `InfoData` per call) is not used by
OasisSync and is not changed.

## The patch for Oasis 1.1

Save the block below as `OASIS-PATCH.diff` and apply it in the root of the Oasis checkout with
`patch -p1 < OASIS-PATCH.diff`. `tests/check-shared.sh` in OasisSync applies exactly this block to Oasis's
`dos13.c` and compares the result with OasisSync's copy, so the text below is the whole difference apart
from the header label.

```diff
--- a/src/dos13.c
+++ b/src/dos13.c
@@ -201,15 +201,31 @@
 
 /* ---- packets (1.3 has no DoPkt) --------------------------------------------------------- */
 
+/* One packet, one reply port and one name buffer for the whole run: dos_setdate is called for every
+ * file and nothing may be allocated per file (OasisSync SPEC section 8). Longword aligned (BSTR and
+ * BPTR arguments need it); one call at a time, which holds for a single process. */
+static struct StandardPacket pk_sp __attribute__((aligned(4)));
+static struct MsgPort pk_rp __attribute__((aligned(4)));
+static UBYTE pk_name[260 + sizeof(struct DateStamp)] __attribute__((aligned(4)));
+
+static void zero(void *p, int n)
+{
+    UBYTE *b = p;
+    while (n-- > 0)
+        *b++ = 0;
+}
+
 LONG dos_packet(struct MsgPort *port, LONG type, LONG a1, LONG a2, LONG a3, LONG a4, LONG *res2)
 {
-    struct StandardPacket *sp = AllocMem(sizeof(*sp), MEMF_PUBLIC | MEMF_CLEAR);
-    struct MsgPort *rp = AllocMem(sizeof(*rp), MEMF_PUBLIC | MEMF_CLEAR);
-    BYTE sig = -1;
+    struct StandardPacket *sp = &pk_sp;
+    struct MsgPort *rp = &pk_rp;
+    BYTE sig;
     LONG res1 = 0;
     *res2 = ERROR_NO_FREE_STORE;
-    if (sp && rp && (sig = AllocSignal(-1)) >= 0) {
+    if ((sig = AllocSignal(-1)) >= 0) {
         struct List *l = &rp->mp_MsgList;
+        zero(sp, sizeof(*sp));
+        zero(rp, sizeof(*rp));
         rp->mp_Node.ln_Type = NT_MSGPORT;
         rp->mp_Flags = PA_SIGNAL;
         rp->mp_SigBit = sig;
@@ -231,13 +247,8 @@
         GetMsg(rp);
         res1 = sp->sp_Pkt.dp_Res1;
         *res2 = sp->sp_Pkt.dp_Res2;
-    }
-    if (sig >= 0)
         FreeSignal(sig);
-    if (rp)
-        FreeMem(rp, sizeof(*rp));
-    if (sp)
-        FreeMem(sp, sizeof(*sp));
+    }
     return res1;
 }
 
@@ -245,7 +256,7 @@
 {
     static char dir[PATHMAX];        /* static: called from deep in a recursive copy */
     int i, cut = -1;
-    UBYTE *bname;
+    UBYTE *bname = pk_name;
     struct DateStamp *pds;
     BPTR lock;
     LONG err = 0, res2, n;
@@ -258,10 +269,8 @@
     n = slen(path + cut + 1);
     if (n > 255)
         return ERROR_INVALID_COMPONENT_NAME;
-    /* the name as a BSTR and the date, both in longword-aligned public memory */
-    bname = AllocMem(260 + sizeof(struct DateStamp), MEMF_PUBLIC | MEMF_CLEAR);
-    if (!bname)
-        return ERROR_NO_FREE_STORE;
+    /* the name as a BSTR and the date, both in the longword-aligned static buffer */
+    zero(bname, sizeof(pk_name));
     pds = (struct DateStamp *)(bname + 260);
     bname[0] = (UBYTE)n;
     CopyMem((APTR)(path + cut + 1), bname + 1, n);
@@ -273,7 +282,6 @@
         UnLock(lock);
     } else
         err = IoErr();
-    FreeMem(bname, 260 + sizeof(struct DateStamp));
     return err;
 }
 
```

## OasisSync only: the header label

OasisSync's copy additionally carries this label in the file header, so nobody mistakes it for a plain
copy. Oasis 1.1 does not need it.

```diffmark
--- a/src/dos13.c
+++ b/src/dos13.c
@@ -1,5 +1,7 @@
 /* Oasis - AmigaDOS helpers for Kickstart 1.3 (V33).
- * Written by Paul Seibert, (c) 2026 Desert Palms Software. */
+ * Written by Paul Seibert, (c) 2026 Desert Palms Software.
+ * Shared with Oasis b787858, patched: see docs/OASIS-PATCH.md (dos_packet and dos_setdate use one
+ * static packet, reply port and name buffer instead of allocating about 400 bytes per call). */
 #include <exec/memory.h>
 #include <dos/dos.h>
 #include <dos/dosextens.h>
```

## When Oasis takes the patch

Oasis 1.1 applies the first block. OasisSync then drops the second block, replaces its `dos13.c` with
Oasis's file, and removes the `patched` flag of `dos13.c` in `tests/shared.sha256`. Until then
`tests/check-shared.sh` checks "Oasis's file plus this patch".
