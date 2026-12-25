// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      files.c
//      Purpose :   Files and directories, as pointers, with small reads kept back
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "files_module.h"

#define BUFFER_SIZE         (512)

struct _stgfile {
    int32_t handle;
    uint32_t position;                                                              // Where the next byte read is
    uint32_t start;                                                                 // Where the buffer is from,
    int count;                                                                      // and how much is in it
    bool good;                                                                      // Nothing has gone wrong writing
    uint8_t buffer[BUFFER_SIZE];
};

struct _stgdirectory { int32_t handle; };

/**
 * @brief      A name with a / at the start.
 */
static char *_Name(const char *name,char *full) {
    while (*name == '/') name++;
    snprintf(full,STG_MAX_PATH,"/%s",name);
    return full;
}

/**
 * @brief      Open a file.
 *
 * @param[in]  name  Its name
 * @param[in]  mode  "r" to read, "r+" to change, "w" to make, "a" to add to
 *
 * @return     It, or NULL if it can't be
 */
STGFILE *STGOpen(const char *name,const char *mode) {
    char full[STG_MAX_PATH];
    const int modes = (mode[0] == 'w') ? FSMODE_WRITE | FSMODE_CREATE : (mode[0] == 'a') ? FSMODE_WRITE | FSMODE_APPEND :
                      (mode[1] == '+') ? FSMODE_READ | FSMODE_WRITE : FSMODE_READ;
    STGFILE *f = calloc(1,sizeof(STGFILE));
    if (f == NULL) return NULL;
    f->handle = FSOpenMode(_Name(name,full),modes);f->good = true;
    if (f->handle < 0) { free(f);return NULL; }
    return f;
}

/**
 * @brief      Read some bytes.
 *
 * @return     How many there were.
 */
int STGRead(STGFILE *f,void *data,int size) {
    uint8_t *to = data;
    int done = 0;
    while (done < size) {
        const int at = (int)(f->position - f->start);
        if (f->position >= f->start && at < f->count) {                             // From the buffer
            const int n = (f->count - at < size - done) ? f->count - at : size - done;
            memcpy(to + done,f->buffer + at,n);
            done += n;f->position += n;
            continue;
        }
        if (FSSeek(f->handle,f->position) < 0) break;
        if (size - done >= BUFFER_SIZE) {                                           // A lot : straight to where it goes
            const int32_t n = FSRead(f->handle,to + done,size - done);
            if (n <= 0) break;
            done += n;f->position += n;
        } else {
            f->start = f->position;f->count = 0;
            const int32_t n = FSRead(f->handle,f->buffer,BUFFER_SIZE);
            if (n <= 0) break;
            f->count = n;
        }
    }
    return done;
}

int STGGetByte(STGFILE *f) {
    uint8_t b;
    return (STGRead(f,&b,1) == 1) ? b : -1;
}

/**
 * @brief      Read a line, without its end.
 *
 * @return     false if there are no more.
 */
bool STGGetLine(STGFILE *f,char *line,int size) {
    int c,n = 0;
    while ((c = STGGetByte(f)) >= 0 && c != '\n') if (c != '\r' && n < size - 1) line[n++] = c;
    line[n] = '\0';
    return c >= 0 || n > 0;
}

/**
 * @brief      Write some bytes : where it was last, or at the end if it was opened to add to.
 */
bool STGWrite(STGFILE *f,const void *data,int size) {
    f->count = 0;
    const bool ok = FSWrite(f->handle,(void *)data,size) == size;
    f->position += size;
    if (!ok) f->good = false;
    return ok;
}

bool STGSeek(STGFILE *f,uint32_t position) {
    f->position = position;
    return FSSeek(f->handle,position) >= 0;
}

int32_t STGSize(STGFILE *f) { return FSSize(f->handle); }

bool STGClose(STGFILE *f) {
    const bool ok = FSClose(f->handle) >= 0 && f->good;
    free(f);
    return ok;
}

/**
 * @brief      Is there a file or directory with this name ?
 *
 * @param[in]  name   The name
 * @param      entry  If not NULL, filled in
 */
bool STGExists(const char *name,STGENTRY *entry) {
    char full[STG_MAX_PATH];
    FSOBJECTINFO info;
    _Name(name,full);
    if (full[1] == '\0') {                                                          // The top, which has no name
        if (entry != NULL) { entry->name[0] = '\0';entry->isDirectory = true;entry->size = 0; }
        return STGIsAvailable();
    }
    const int length = strlen(full);
    if (full[length - 1] == '/') full[length - 1] = '\0';
    if (FSStatus(full,&info) < 0) return false;
    if (entry != NULL) {
        snprintf(entry->name,STG_MAX_NAME,"%s",strrchr(full,'/') + 1);
        entry->isDirectory = info.isDirectory;entry->size = info.isDirectory ? 0 : info.size;
    }
    return true;
}

bool STGDelete(const char *name) { char full[STG_MAX_PATH];return FSDelete(_Name(name,full)) >= 0; }
bool STGMakeDirectory(const char *name) { char full[STG_MAX_PATH];return FSCreateDirectory(_Name(name,full)) >= 0; }
bool STGRemoveDirectory(const char *name) { char full[STG_MAX_PATH];return FSDeleteDirectory(_Name(name,full)) >= 0; }

bool STGRename(const char *from,const char *to) {
    char fullFrom[STG_MAX_PATH],fullTo[STG_MAX_PATH];
    return FSRename(_Name(from,fullFrom),_Name(to,fullTo)) >= 0;
}

/**
 * @brief      Open a directory, to read what is in it.
 *
 * @param[in]  name  "" is the top
 *
 * @return     It, or NULL if it can't be
 */
STGDIRECTORY *STGOpenDirectory(const char *name) {
    char full[STG_MAX_PATH];
    _Name(name,full);
    const int length = strlen(full);
    if (length > 1 && full[length - 1] == '/') full[length - 1] = '\0';
    STGDIRECTORY *d = malloc(sizeof(STGDIRECTORY));
    if (d == NULL) return NULL;
    d->handle = FSOpenDirectory(full);
    if (d->handle < 0) { free(d);return NULL; }
    return d;
}

/**
 * @brief      The next thing in it, leaving out . and .. and any whose name is too long.
 *
 * @return     false when there are no more.
 */
bool STGReadDirectory(STGDIRECTORY *d,STGENTRY *entry) {
    FSOBJECTINFO info;
    int32_t e;
    while ((e = FSReadDirectory(d->handle,&info)) == 0 || e == FSERR_BADNAME) {
        if (e != 0 || strcmp(info.name,".") == 0 || strcmp(info.name,"..") == 0) continue;
        strcpy(entry->name,info.name);
        entry->isDirectory = info.isDirectory;entry->size = info.isDirectory ? 0 : info.size;
        return true;
    }
    return false;
}

void STGCloseDirectory(STGDIRECTORY *d) {
    if (d == NULL) return;
    FSCloseDirectory(d->handle);
    free(d);
}
