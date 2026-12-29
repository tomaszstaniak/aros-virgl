/*
    Copyright (C) 2026, The AROS Development Team. All rights reserved.

    Setup CHECK | INSTALL | ROLLBACK for the VirGL package.

    INSTALL accepts only a system whose OpenGL modules are, byte for byte, a set
    this package was tested with. It checks that before it writes anything.
    Then it saves every file it is going to change in KEEP, together with the
    sum of what it will write there, and only then changes the system.

    ROLLBACK (also run by INSTALL when a step fails) puts a file back only when
    the present one is what INSTALL wrote. If anything else is found, it changes
    nothing, names the file and leaves the saved files alone.
*/

#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "package.h"    /* PACKAGE_VIRGL, PACKAGE_VIRTIOGFX, SYSTEMS: sizes and CRCs */

const char version[] = "$VER: Setup 0.2 (29.12.2026) VirGL 0.2.0-r11";

#define KEEP "SYS:VirGL-rollback-0.2.0-r11"

enum { GALLIUM, GL, GALLIUMHIDD, MESA262, VIRGL, VIRTIOGFX, GLDEFAULT, NFILES };


struct sum { LONG state; ULONG size, crc; };
enum { ABSENT, PRESENT, UNREADABLE };

/* r8, r9 and r10 share the four system files. */
static const struct { const char *path, *name; struct sum old; } files[NFILES] =
{
    { "SYS:Libs/gallium.library",        "gallium.library",      { PRESENT, 37848,    0xe2569787 } },
    { "SYS:Libs/gl.library",             "gl.library",           { PRESENT, 11912,    0x92cd74f2 } },
    { "SYS:Devs/Drivers/gallium.hidd",   "gallium.hidd",         { PRESENT, 17608,    0x9e96f336 } },
    { "SYS:Libs/mesa3dgl26-2.library",   "mesa3dgl26-2.library", { PRESENT, 24368680, 0x04c7bb2f } },
    { "SYS:Devs/Drivers/virgl.hidd",     "virgl.hidd",           { ABSENT, 0, 0 } },
    { "SYS:Devs/Drivers/virtiogfx.hidd", "virtiogfx.hidd",       { ABSENT, 0, 0 } },
    { "ENVARC:SYS/GL.default",           "GL.default",           { ABSENT, 0, 0 } },
};

/* The modules that exchange Mesa's structures. Version numbers do not identify
 * those structures, so the files themselves have to match. */
enum { S_GALLIUM, S_GL, S_GALLIUMHIDD, S_SOFTPIPE, S_MESA, NSYSTEM };
static const char *systemnames[NSYSTEM] =
{
    "gallium.library", "gl.library", "gallium.hidd", "softpipe.hidd", "mesa3dgl26-3.library"
};
static const struct { const char *name; struct sum file[NSYSTEM]; } systems[] = { SYSTEMS };

static const struct sum package[2] = { PACKAGE_VIRGL, PACKAGE_VIRTIOGFX };
static const char *packagepath[2] =
{
    "PROGDIR:Devs/Drivers/virgl.hidd", "PROGDIR:Devs/Drivers/virtiogfx.hidd"
};

static const char *olddrawers[] =
{
    "SYS:VirGL-rollback-0.2.0-r10", "SYS:VirGL-rollback-0.2.0-r9", "SYS:VirGL-rollback-0.2.0-r8"
};

#define GLNAME "mesa3dgl26-3\n"
#define NEWFILE ".virgl-r11-new"
#define OLDFILE ".virgl-r11-old"

static ULONG table[256];
static UBYTE buffer[65536];
static struct sum now[NFILES];      /* the files on SYS: before INSTALL */
static struct sum plan[NFILES];     /* the files INSTALL leaves there */
static char source[NFILES][128];    /* where it takes them from, "" for GLNAME */
static const char *old;             /* rollback drawer of an installed older revision */
static int failed;

static void no(const char *what, const char *detail)
{
    printf("  NOT OK  %s: %s\n", what, detail);
    failed++;
}

static ULONG crcadd(ULONG c, const UBYTE *p, LONG n)
{
    while (n-- > 0)
        c = (c >> 8) ^ table[(c ^ *p++) & 255];
    return c;
}

/* ABSENT only when the file system says so. A file that exists but cannot be
 * opened or read to its end is UNREADABLE; an empty one is PRESENT, size 0. */
static struct sum sum(const char *path)
{
    struct sum s = { UNREADABLE, 0, 0xffffffff };
    BPTR lock, fh;
    LONG n;

    if (!(lock = Lock(path, SHARED_LOCK)))
    {
        if (IoErr() == ERROR_OBJECT_NOT_FOUND)
            s.state = ABSENT;
        s.crc = 0;
        return s;
    }
    UnLock(lock);
    if (!(fh = Open(path, MODE_OLDFILE)))
        return s;
    while ((n = Read(fh, buffer, sizeof(buffer))) > 0)
    {
        s.crc = crcadd(s.crc, buffer, n);
        s.size += n;
    }
    Close(fh);
    s.crc ^= 0xffffffff;
    if (n == 0)
        s.state = PRESENT;
    return s;
}

/* The same known content; two unreadable files are never the same. */
static BOOL same(struct sum a, struct sum b)
{
    if (a.state != b.state || a.state == UNREADABLE)
        return FALSE;
    return a.state == ABSENT || (a.size == b.size && a.crc == b.crc);
}

static BOOL is(const char *path, LONG state)
{
    return sum(path).state == state;
}

static void kept(char *to, const char *name, const char *suffix)
{
    sprintf(to, "%s/%s%s", KEEP, name, suffix);
}

static BOOL text(const char *path, const char *what)
{
    BPTR fh = Open(path, MODE_NEWFILE);
    LONG len = strlen(what);
    BOOL ok;

    if (!fh)
        return FALSE;
    ok = Write(fh, what, len) == len;
    return Close(fh) && ok;
}

/* Puts the finished file at part in the place of to. The present file is only
 * deleted when the new one is there, and comes back when it is not. */
static BOOL swap(const char *part, const char *to)
{
    char aside[256];
    BOOL had = !is(to, ABSENT);

    sprintf(aside, "%s%s", to, OLDFILE);
    if (had && !Rename(to, aside))
        return FALSE;
    if (!Rename(part, to))
    {
        if (had)
            Rename(aside, to);
        return FALSE;
    }
    if (had)
    {
        SetProtection(aside, 0);
        DeleteFile(aside);
    }
    return TRUE;
}

/* Copies and reads the copy back before it takes the place of to. */
static BOOL copy(const char *from, const char *to)
{
    char part[256];
    BPTR in, out;
    LONG n = -1;
    struct sum want = sum(from);
    struct FileInfoBlock *fib;
    BOOL ok = FALSE;

    sprintf(part, "%s%s", to, NEWFILE);
    if (want.state == PRESENT && (in = Open(from, MODE_OLDFILE)))
    {
        if ((out = Open(part, MODE_NEWFILE)))
        {
            while ((n = Read(in, buffer, sizeof(buffer))) > 0)
                if (Write(out, buffer, n) != n)
                {
                    n = -1;
                    break;
                }
            if (!Close(out))
                n = -1;
            if (n == 0 && same(sum(part), want))
            {
                if ((fib = AllocDosObject(DOS_FIB, NULL)))
                {
                    if (ExamineFH(in, fib))
                    {
                        SetFileDate(part, &fib->fib_Date);
                        SetProtection(part, fib->fib_Protection);
                    }
                    FreeDosObject(DOS_FIB, fib);
                }
                ok = swap(part, to);
            }
            if (!ok)
                DeleteFile(part);
        }
        Close(in);
    }
    if (!ok)
        printf("  could not write %s\n", to);
    return ok;
}

/* Takes a file away; only called for one whose content is known and saved. */
static BOOL drop(const char *path)
{
    if (is(path, ABSENT))
        return TRUE;
    SetProtection(path, 0);
    if (DeleteFile(path))
        return TRUE;
    printf("  could not delete %s\n", path);
    return FALSE;
}

/* Everything INSTALL depends on, and what it would do. Writes nothing. */
static BOOL check(void)
{
    static const char *paths[2] = { "SYS:Devs/Drivers/softpipe.hidd", "SYS:Libs/mesa3dgl26-3.library" };
    struct sum have[NSYSTEM];
    char tmp[256];
    int i, k, set, best = -1, hits = 0;

    printf("Checking this system:\n");
    for (i = 0; i < 2; i++)
        if (!same(sum(packagepath[i]), package[i]))
            no(packagepath[i], "missing or damaged, unpack the archive again");
    for (i = 0; i < NFILES; i++)
    {
        now[i] = plan[i] = sum(files[i].path);
        source[i][0] = 0;
        if (now[i].state == UNREADABLE)
            no(files[i].path, "exists but cannot be read");
    }
    for (i = 0; i < 3 && !old; i++)
    {
        sprintf(tmp, "%s/INSTALLED", olddrawers[i]);
        if (!is(tmp, ABSENT))
            old = olddrawers[i];
    }
    if (old)
    {
        printf("  found   an older revision, its saved files are in %s\n", old);
        sprintf(tmp, "%s/BACKUP_COMPLETE", old);
        if (!is(tmp, PRESENT))
            no(old, "the saved files are not complete");
    }

    /* The system's own files: on SYS:, or saved by the older revision. */
    for (i = GALLIUM; i <= GALLIUMHIDD; i++)
    {
        if (now[i].state == PRESENT && same(now[i], files[i].old))
        {
            if (!old)
                no(files[i].path, "belongs to an older VirGL package whose saved files are gone");
            else
            {
                sprintf(source[i], "%s/%s", old, files[i].name);
                plan[i] = sum(source[i]);
            }
        }
        have[S_GALLIUM + i - GALLIUM] = plan[i];
    }
    for (i = 0; i < 2; i++)
        have[S_SOFTPIPE + i] = sum(paths[i]);
    for (set = 0; set < sizeof(systems) / sizeof(systems[0]); set++)
    {
        for (i = k = 0; i < NSYSTEM; i++)
            k += same(have[i], systems[set].file[i]);
        if (best < 0 || k > hits)
        {
            best = set;
            hits = k;
        }
    }
    if (hits == NSYSTEM)
        printf("  ok      the OpenGL modules are those of %s\n", systems[best].name);
    else
        for (i = 0; i < NSYSTEM; i++)
            if (!same(have[i], systems[best].file[i]))
            {
                sprintf(tmp, "%s, not the file of %s", have[i].state == ABSENT ? "missing" :
                        have[i].state == UNREADABLE ? "cannot be read" : "a different build", systems[best].name);
                no(systemnames[i], tmp);
            }

    if (old && now[MESA262].state == PRESENT && same(now[MESA262], files[MESA262].old))
    {
        sprintf(tmp, "%s/mesa3dgl26-2.library.absent", old);
        plan[MESA262].state = ABSENT;
        if (is(tmp, ABSENT))
        {
            sprintf(source[MESA262], "%s/mesa3dgl26-2.library", old);
            plan[MESA262] = sum(source[MESA262]);
            if (plan[MESA262].state != PRESENT)
                no(source[MESA262], "the saved file cannot be read");
        }
    }
    for (i = 0; i < 2; i++)
    {
        plan[VIRGL + i] = package[i];
        strcpy(source[VIRGL + i], packagepath[i]);
    }
    plan[GLDEFAULT].state = PRESENT;
    plan[GLDEFAULT].size = strlen(GLNAME);
    plan[GLDEFAULT].crc = crcadd(0xffffffff, (const UBYTE *)GLNAME, strlen(GLNAME)) ^ 0xffffffff;
    return failed == 0;
}

/* Saves one file and notes what INSTALL will put there. */
static BOOL keep(int i)
{
    char tmp[256], line[64];

    if (now[i].state == ABSENT)
    {
        kept(tmp, files[i].name, ".absent");
        if (!text(tmp, "absent\n"))
            return FALSE;
    }
    else
    {
        kept(tmp, files[i].name, "");
        if (!copy(files[i].path, tmp) || !same(sum(tmp), now[i]))
            return FALSE;
    }
    if (plan[i].state == ABSENT)
        strcpy(line, "absent 0 0\n");
    else
        sprintf(line, "present %u %x\n", (unsigned int)plan[i].size, (unsigned int)plan[i].crc);
    kept(tmp, files[i].name, ".installed");
    return text(tmp, line);
}

/* What was saved and what INSTALL meant to write. FALSE if a note is missing. */
static BOOL notes(int i, struct sum *before, struct sum *written)
{
    char tmp[256], line[64], word[16] = "";
    unsigned int size = 0, crc = 0;
    BPTR fh;
    LONG n;

    kept(tmp, files[i].name, ".installed");
    if (!(fh = Open(tmp, MODE_OLDFILE)))
        return FALSE;
    n = Read(fh, line, sizeof(line) - 1);
    Close(fh);
    line[n > 0 ? n : 0] = 0;
    if (sscanf(line, "%15s %u %x", word, &size, &crc) != 3)
        return FALSE;
    written->state = strcmp(word, "absent") ? PRESENT : ABSENT;
    written->size = size;
    written->crc = crc;
    kept(tmp, files[i].name, "");
    *before = sum(tmp);
    if (before->state != ABSENT)
        return before->state == PRESENT;
    kept(tmp, files[i].name, ".absent");
    return is(tmp, PRESENT);
}

/* ENV: holds a copy of ENVARC:SYS/GL.default. It is changed only while it is
 * still the copy of what was there before; otherwise somebody set it. */
static void env(struct sum before)
{
    const char *path = "ENV:SYS/GL.default";

    if (!same(sum(path), before))
        printf("  ENV:SYS/GL.default was set separately and stays as it is.\n");
    else if (is(files[GLDEFAULT].path, PRESENT))
        copy(files[GLDEFAULT].path, path);
    else
        drop(path);
}

/* Back to the state before INSTALL, or no change at all. */
static BOOL restore(void)
{
    static const char *suffix[] = { "", ".absent", ".installed" };
    struct sum before[NFILES], written[NFILES], present;
    BOOL todo[NFILES], ok = TRUE;
    char tmp[256];
    int i, k;

    for (i = 0; i < NFILES; i++)
    {
        todo[i] = FALSE;
        kept(tmp, files[i].name, ".untouched");
        if (is(tmp, PRESENT))
            continue;
        present = sum(files[i].path);
        if (!notes(i, &before[i], &written[i]))
        {
            printf("  %s: the note about it in %s is missing or damaged\n", files[i].path, KEEP);
            ok = FALSE;
        }
        else if (same(present, before[i]))
            continue;
        else
        {
            sprintf(tmp, "%s%s", files[i].path, OLDFILE);
            /* a swap that was cut short leaves the place empty */
            if (same(present, written[i]) || (present.state == ABSENT && same(sum(tmp), before[i])))
                todo[i] = TRUE;
            else
            {
                printf("  %s: changed since the installation\n", files[i].path);
                ok = FALSE;
            }
        }
    }
    if (!ok)
        return FALSE;

    for (i = 0; i < NFILES; i++)
        if (todo[i])
        {
            present = sum(files[i].path);
            kept(tmp, files[i].name, "");
            ok = (before[i].state == ABSENT ? drop(files[i].path) : copy(tmp, files[i].path)) && ok;
            if (i == GLDEFAULT && ok)
                env(present);
        }
    for (i = 0; i < NFILES; i++)
    {
        kept(tmp, files[i].name, ".untouched");
        if (is(tmp, ABSENT) && !same(sum(files[i].path), before[i]))
            ok = FALSE;
    }
    if (!ok)
        return FALSE;

    /* Everything is back and was read again: the saved copies may go. */
    for (i = 0; i < NFILES; i++)
    {
        kept(tmp, files[i].name, ".untouched");
        if (is(tmp, ABSENT))
        {
            sprintf(tmp, "%s%s", files[i].path, OLDFILE);
            if (same(sum(tmp), before[i]))
                drop(tmp);
        }
        for (k = 0; k < 3; k++)
        {
            kept(tmp, files[i].name, suffix[k]);
            drop(tmp);
        }
        kept(tmp, files[i].name, ".untouched");
        drop(tmp);
    }
    drop(KEEP "/INSTALLED");
    drop(KEEP "/BACKUP_COMPLETE");
    DeleteFile(KEEP);
    return TRUE;
}

static BOOL put(void)
{
    char part[256];
    BPTR lock;
    int i;

    for (i = 0; i < NFILES; i++)
    {
        if (same(now[i], plan[i]))
            continue;
        if (plan[i].state == ABSENT)
        {
            if (!drop(files[i].path))
                return FALSE;
        }
        else if (i == GLDEFAULT)
        {
            if ((lock = CreateDir("ENVARC:SYS")))
                UnLock(lock);
            sprintf(part, "%s%s", files[i].path, NEWFILE);
            if (!text(part, GLNAME) || !swap(part, files[i].path))
                return FALSE;
            env(now[i]);
        }
        else if (!copy(source[i], files[i].path))
            return FALSE;
        if (!same(sum(files[i].path), plan[i]))
            return FALSE;
    }
    return text(KEEP "/INSTALLED", "installed\n");
}

static int install(void)
{
    BPTR lock;
    BOOL ok;
    char tmp[256];
    int i;

    if (!is(KEEP "/INSTALLED", ABSENT))
    {
        printf("Revision 11 is already installed. Nothing written.\n");
        return RETURN_WARN;
    }
    if ((lock = Lock(KEEP, SHARED_LOCK)))
    {
        UnLock(lock);
        printf("%s is left from an installation that did not finish.\n"
               "Run Rollback first. Nothing written.\n", KEEP);
        return RETURN_FAIL;
    }
    if (!check())
    {
        printf("This package was not tested with this system. Nothing written.\n");
        return RETURN_FAIL;
    }
    if ((lock = CreateDir(KEEP)))
        UnLock(lock);
    ok = lock != BNULL;
    for (i = 0; ok && i < NFILES; i++)
        if (same(now[i], plan[i]))
        {
            kept(tmp, files[i].name, ".untouched");
            ok = text(tmp, "untouched\n");
        }
        else
            ok = keep(i);
    ok = ok && text(KEEP "/BACKUP_COMPLETE", "complete\n");
    if (!ok)
    {
        printf("Could not save the present files in %s. The system is unchanged.\n", KEEP);
        return RETURN_FAIL;
    }
    if (!put())
    {
        if (restore())
            printf("Installation failed. The previous state is back.\n");
        else
            printf("Installation failed. The saved files are in %s; run Rollback again\n"
                   "when the cause is gone.\n", KEEP);
        return RETURN_FAIL;
    }
    printf("Installed. The previous files are in %s.\n", KEEP);
    printf("Add the line from grub-entry.txt to the boot menu if it is not there yet, then cold reboot.\n");
    return RETURN_OK;
}

/* An installation that stopped while it was saving: nothing on SYS: was
 * changed, so only the copies it made are removed. */
static BOOL unfinished(void)
{
    static const char *suffix[] = { "", ".absent", ".installed", ".untouched", NEWFILE };
    char tmp[256];
    struct sum copyof;
    int i, k;

    for (i = 0; i < NFILES; i++)
    {
        kept(tmp, files[i].name, "");
        copyof = sum(tmp);
        if (copyof.state != ABSENT && !same(copyof, sum(files[i].path)))
        {
            printf("  %s differs from the present file and stays\n", tmp);
            return FALSE;
        }
    }
    for (i = 0; i < NFILES; i++)
        for (k = 0; k < 5; k++)
        {
            kept(tmp, files[i].name, suffix[k]);
            drop(tmp);
        }
    return DeleteFile(KEEP) != 0;
}

static int rollback(void)
{
    BPTR lock = Lock(KEEP, SHARED_LOCK);

    if (!lock)
    {
        printf("Revision 11 is not installed: no %s. Nothing changed.\n", KEEP);
        return RETURN_FAIL;
    }
    UnLock(lock);
    if (is(KEEP "/BACKUP_COMPLETE", ABSENT))
    {
        if (!is(KEEP "/INSTALLED", ABSENT) || !unfinished())
        {
            printf("The saved files in %s are not complete. Nothing on the system changed.\n", KEEP);
            return RETURN_FAIL;
        }
        printf("The installation had stopped before it changed the system. Its copies are removed.\n");
        return RETURN_OK;
    }
    if (!restore())
    {
        printf("Not rolled back. The saved files stay in %s.\n", KEEP);
        printf("Files that were changed since the installation have to be sorted out by hand.\n");
        return RETURN_FAIL;
    }
    printf("The state before the installation is back. Cold reboot.\n");
    if (is(files[VIRTIOGFX].path, ABSENT))
        printf("First remove the virtiogfx.hidd line from the boot menu: an entry that names a missing file does not boot.\n");
    return RETURN_OK;
}

int main(int argc, char **argv)
{
    struct Process *me = (struct Process *)FindTask(NULL);
    APTR window = me->pr_WindowPtr;
    ULONG c;
    int i, k, rc = RETURN_FAIL;

    for (i = 0; i < 256; i++)
    {
        for (c = i, k = 0; k < 8; k++)
            c = (c >> 1) ^ ((c & 1) ? 0xedb88320 : 0);
        table[i] = c;
    }
    me->pr_WindowPtr = (APTR)-1;
    if (argc == 2 && !strcasecmp(argv[1], "INSTALL"))
        rc = install();
    else if (argc == 2 && !strcasecmp(argv[1], "ROLLBACK"))
        rc = rollback();
    else if (argc == 2 && !strcasecmp(argv[1], "CHECK"))
    {
        rc = check() ? RETURN_OK : RETURN_FAIL;
        printf(rc ? "This package was not tested with this system.\n" : "This package fits this system.\n");
    }
    else
        printf("Usage: Setup CHECK | INSTALL | ROLLBACK\n");
    me->pr_WindowPtr = window;
    return rc;
}
