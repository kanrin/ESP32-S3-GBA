#include "save_file.h"

#include <errno.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

void save_file_init(save_file_t *save, const char *dir, const char *name, size_t stem)
{
    snprintf(save->current, sizeof(save->current), "%s/%.*s.sav", dir, (int)stem, name);
    snprintf(save->backup, sizeof(save->backup), "%s/%.*s.bak", dir, (int)stem, name);
    snprintf(save->temp, sizeof(save->temp), "%s/%.*s.tmp", dir, (int)stem, name);
}

bool save_file_load(const save_file_t *save, void *memory, size_t length)
{
    FILE *file = fopen(save->current, "rb");
    if (!file && errno == ENOENT) {
        file = fopen(save->backup, "rb");
    }
    if (!file) {
        return errno == ENOENT;
    }
    bool ok = fread(memory, 1, length, file) > 0 && !ferror(file);
    return fclose(file) == 0 && ok;
}

bool save_file_write(const save_file_t *save, const void *memory, size_t length)
{
    FILE *file = fopen(save->temp, "wb");
    if (!file) {
        return false;
    }
    bool ok = fwrite(memory, 1, length, file) == length && fflush(file) == 0 && fsync(fileno(file)) == 0;
    if (fclose(file) != 0 || !ok) {
        unlink(save->temp);
        return false;
    }

    // Keep the old save recoverable while replacing it on FAT.
    struct stat status;
    if (stat(save->current, &status) == 0) {
        if (!S_ISREG(status.st_mode) || (unlink(save->backup) != 0 && errno != ENOENT) ||
            rename(save->current, save->backup) != 0) {
            return false;
        }
    } else if (errno != ENOENT) {
        return false;
    }
    return rename(save->temp, save->current) == 0;
}
