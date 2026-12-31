/*
 * disc.c: finds the player's disc image, for the game and for the launcher.
 *
 * Names do not matter: in a folder, the first .cue whose .bin is there, else the
 * largest .bin (with a file for each track, the first one has the game and is the
 * largest). A folder in it is looked into as well, for a copy moved with its folder.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "disc.h"

#define FIRST_DISC "SLUS_011.51" /* only disc 1 has it */

static DWORD attributes(const char *path)
{
    return GetFileAttributesA(path);
}

static int is_file(const char *path)
{
    DWORD a = attributes(path);

    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static int is_folder(const char *path)
{
    DWORD a = attributes(path);

    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static int has_extension(const char *path, const char *ext)
{
    size_t n = strlen(path);

    return n > 4 && _stricmp(path + n - 4, ext) == 0;
}

/* The path's folder, with a \ at its end; empty when it has none. */
static void folder_of(const char *path, char *out, int size)
{
    char *a, *b;

    snprintf(out, size, "%s", path);
    a = strrchr(out, '\\');
    b = strrchr(out, '/');
    if (b != NULL && (a == NULL || b > a))
    {
        a = b;
    }
    *(a != NULL ? a + 1 : out) = 0;
}

/* `dir` ends with a \ in these. */
static int largest_bin(const char *dir, char *out, int size)
{
    char path[MAX_PATH];
    WIN32_FIND_DATAA found;
    HANDLE h;
    unsigned long long best = 0;

    if (snprintf(path, sizeof(path), "%s*.bin", dir) >= (int)sizeof(path) ||
        (h = FindFirstFileA(path, &found)) == INVALID_HANDLE_VALUE)
    {
        return 0;
    }
    do
    {
        unsigned long long n = (unsigned long long)found.nFileSizeHigh << 32 | found.nFileSizeLow;

        if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && has_extension(found.cFileName, ".bin") && n > best &&
            snprintf(path, sizeof(path), "%s%s", dir, found.cFileName) < (int)sizeof(path))
        {
            best = n;
            snprintf(out, size, "%s", path);
        }
    } while (FindNextFileA(h, &found));
    FindClose(h);
    return best > 0;
}

/* The name in a FILE line, between its quotes. Counts the lines. */
static int cue_files(const char *cue, char *first, int size)
{
    char line[512];
    FILE *f = fopen(cue, "r");
    int n = 0;

    if (f == NULL)
    {
        return 0;
    }
    while (fgets(line, sizeof(line), f) != NULL)
    {
        char *p = line + strspn(line, " \t"), *a = strchr(p, '"'), *b = a ? strchr(a + 1, '"') : NULL;

        if (_strnicmp(p, "FILE", 4) == 0 && b != NULL && n++ == 0 && first != NULL)
        {
            *b = 0;
            snprintf(first, size, "%s", a + 1);
        }
    }
    fclose(f);
    return n;
}

int disc_cue_file(const char *cue, const char *name, char *out, int size)
{
    char dir[MAX_PATH], bare[MAX_PATH];

    folder_of(name, dir, sizeof(dir));
    snprintf(bare, sizeof(bare), "%s", name + strlen(dir));
    if (strchr(name, ':') != NULL || name[0] == '\\' || name[0] == '/')
    {
        snprintf(out, size, "%s", name);
        if (is_file(out))
        {
            return 1;
        }
    }
    folder_of(cue, dir, sizeof(dir));
    if (snprintf(out, size, "%s%s", dir, name) < size && is_file(out))
    {
        return 1;
    }
    /* moved without its folder, or renamed: then it is clear which only if it has all the tracks */
    if (snprintf(out, size, "%s%s", dir, bare) < size && is_file(out))
    {
        return 1;
    }
    if (cue_files(cue, NULL, 0) == 1 && largest_bin(dir, out, size))
    {
        return 1;
    }
    snprintf(out, size, "%s%s", dir, name); /* for the message */
    return 0;
}

/* A .cue in the folder whose first file is there; with `bin`, whose first file is that. */
static int find_cue(const char *dir, const char *bin, char *out, int size)
{
    char path[MAX_PATH], name[MAX_PATH], file[MAX_PATH];
    WIN32_FIND_DATAA found;
    HANDLE h;
    int ok = 0;

    if (snprintf(path, sizeof(path), "%s*.cue", dir) >= (int)sizeof(path) ||
        (h = FindFirstFileA(path, &found)) == INVALID_HANDLE_VALUE)
    {
        return 0;
    }
    do
    {
        if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && has_extension(found.cFileName, ".cue") &&
            snprintf(path, sizeof(path), "%s%s", dir, found.cFileName) < (int)sizeof(path) &&
            cue_files(path, name, sizeof(name)) > 0 && disc_cue_file(path, name, file, sizeof(file)))
        {
            ok = bin == NULL || _stricmp(file, bin) == 0;
        }
    } while (!ok && FindNextFileA(h, &found));
    FindClose(h);
    if (ok)
    {
        snprintf(out, size, "%s", path);
    }
    return ok;
}

static int find_in(const char *dir, int deeper, char *out, int size)
{
    char path[MAX_PATH];
    WIN32_FIND_DATAA found;
    HANDLE h;
    int ok = find_cue(dir, NULL, out, size) || largest_bin(dir, out, size);

    if (ok || !deeper || snprintf(path, sizeof(path), "%s*", dir) >= (int)sizeof(path) ||
        (h = FindFirstFileA(path, &found)) == INVALID_HANDLE_VALUE)
    {
        return ok;
    }
    do
    {
        if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && found.cFileName[0] != '.' &&
            snprintf(path, sizeof(path), "%s%s\\", dir, found.cFileName) < (int)sizeof(path))
        {
            ok = find_in(path, 0, out, size);
        }
    } while (!ok && FindNextFileA(h, &found));
    FindClose(h);
    return ok;
}

static int find_with(const char *dir, const char *name, int deeper, char *out, int size);

int disc_find_at(const char *base, const char *setting, char *out, int size)
{
    char name[MAX_PATH], path[MAX_PATH], dir[MAX_PATH];
    size_t n;

    /* quotes around the path are allowed */
    setting += strspn(setting, " \t\"");
    snprintf(name, sizeof(name), "%s", setting);
    n = strlen(name);
    while (n > 0 && strchr(" \t\"\r\n", name[n - 1]) != NULL)
    {
        name[--n] = 0;
    }
    if (n == 0 || snprintf(path, sizeof(path), "%s%s", name[0] == '\\' || name[0] == '/' || name[1] == ':' ? "" : base,
                           name) >= (int)sizeof(path) - 1)
    {
        return 0;
    }
    if (is_folder(path))
    {
        n = strlen(path);
        if (path[n - 1] != '\\' && path[n - 1] != '/')
        {
            strcat(path, "\\");
        }
        /* disc 1 when both are there: the game changes to the other by itself */
        return find_with(path, FIRST_DISC, 1, out, size) || find_in(path, 1, out, size);
    }
    if (!is_file(path))
    {
        return 0;
    }
    if (has_extension(path, ".cue"))
    {
        if (cue_files(path, name, sizeof(name)) == 0 || !disc_cue_file(path, name, dir, sizeof(dir)))
        {
            return 0;
        }
    }
    else
    {
        /* given the .bin, the .cue beside it tells where the music is */
        folder_of(path, dir, sizeof(dir));
        if (find_cue(dir, path, out, size))
        {
            return 1;
        }
    }
    snprintf(out, size, "%s", path);
    return 1;
}

/* ---- which disc an image is ---------------------------------------------- */

static int read_sector(FILE *f, unsigned lba, unsigned char *data)
{
    return _fseeki64(f, (long long)lba * 2352 + 24, SEEK_SET) == 0 && fread(data, 1, 2048, f) == 2048;
}

int disc_has(const char *image, const char *name)
{
    char bin[MAX_PATH], first[MAX_PATH];
    unsigned char data[2048];
    FILE *f;
    unsigned lba, left;
    int ok = 0;

    snprintf(bin, sizeof(bin), "%s", image);
    if (has_extension(image, ".cue") &&
        (cue_files(image, first, sizeof(first)) == 0 || !disc_cue_file(image, first, bin, sizeof(bin))))
    {
        return 0;
    }
    f = fopen(bin, "rb");
    if (f == NULL)
    {
        return 0;
    }
    if (read_sector(f, 16, data) && memcmp(data + 1, "CD001", 5) == 0)
    {
        memcpy(&lba, data + 158, 4);
        memcpy(&left, data + 166, 4);
        for (left = left / 2048 < 16 ? left / 2048 : 16; left > 0 && !ok && read_sector(f, lba++, data); left--)
        {
            unsigned at = 0;

            while (at < 2048 - 34 && data[at] != 0)
            {
                ok = ok || (data[at + 32] >= strlen(name) && _strnicmp((char *)data + at + 33, name, strlen(name)) == 0);
                at += data[at];
            }
        }
    }
    fclose(f);
    return ok;
}

static int find_with(const char *dir, const char *name, int deeper, char *out, int size)
{
    static const char *const kinds[] = {".cue", ".bin"};
    char path[MAX_PATH];
    WIN32_FIND_DATAA found;
    HANDLE h;
    int ok = 0;

    for (int kind = 0; kind < (deeper ? 3 : 2) && !ok; kind++)
    {
        if (snprintf(path, sizeof(path), "%s*%s", dir, kind < 2 ? kinds[kind] : "") >= (int)sizeof(path) ||
            (h = FindFirstFileA(path, &found)) == INVALID_HANDLE_VALUE)
        {
            continue;
        }
        do
        {
            int is_dir = (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;

            if (kind == 2 && is_dir && found.cFileName[0] != '.' &&
                snprintf(path, sizeof(path), "%s%s\\", dir, found.cFileName) < (int)sizeof(path))
            {
                ok = find_with(path, name, 0, out, size);
            }
            else if (kind < 2 && !is_dir && has_extension(found.cFileName, kinds[kind]) &&
                     snprintf(path, sizeof(path), "%s%s", dir, found.cFileName) < (int)sizeof(path) && disc_has(path, name))
            {
                snprintf(out, size, "%s", path);
                ok = 1;
            }
        } while (!ok && FindNextFileA(h, &found));
        FindClose(h);
    }
    return ok;
}

int disc_find_other(const char *base, const char *current, const char *name, char *out, int size)
{
    char dir[MAX_PATH], up[MAX_PATH];
    size_t n;

    folder_of(current, dir, sizeof(dir));
    if (find_with(dir, name, 1, out, size))
    {
        return 1;
    }
    if (snprintf(up, sizeof(up), "%s" DISC_FOLDER "\\", base) < (int)sizeof(up) && find_with(up, name, 1, out, size))
    {
        return 1;
    }
    /* each disc in a folder of its own, one beside the other */
    n = strlen(dir);
    if (n < 4)
    {
        return 0;
    }
    dir[n - 1] = 0;
    folder_of(dir, up, sizeof(up));
    return strlen(up) > 3 && find_with(up, name, 1, out, size);
}

int disc_find(const char *base, const char *setting, char *out, int size)
{
    return disc_find_at(base, setting, out, size) || disc_find_at(base, DISC_FOLDER, out, size);
}

void disc_make_folder(const char *base)
{
    char path[MAX_PATH];

    if (snprintf(path, sizeof(path), "%s" DISC_FOLDER, base) < (int)sizeof(path))
    {
        CreateDirectoryA(path, NULL);
    }
}
