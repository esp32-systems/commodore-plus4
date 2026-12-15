// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      storage.c
//      Purpose :   Storage : files and directories, through the C library, on both
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      On the board ESP-IDF mounts the card at /sd, so the C library's file functions work
//      on it as they do on the PC : the only difference is where the top of the card is
//      (_STGRoot()).
//
// *******************************************************************************************
// *******************************************************************************************

#include "platform.h"
#include "storage_private.h"
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>

#ifdef _WIN32
#include <direct.h>
#define MAKE_DIRECTORY(path)    _mkdir(path)
#else
#define MAKE_DIRECTORY(path)    mkdir(path,0777)
#endif

struct _stgdirectory {
    DIR *dir;
    char path[STG_MAX_PATH];                                                        // The directory, for stat()
};

static bool available = false;

/**
 * @brief      Make the storage ready. Can be called more than once.
 */
void STGInitialise(void) {
    static bool started = false;
    if (started) return;
    started = true;
    available = _STGMount();
    LOG("Storage %s (%s)",available ? "ready" : "not available",_STGRoot());
}

bool STGAvailable(void) {
    return available;
}

/**
 * @brief      The host's path for a name on the card.
 *
 * @param[in]  name  The name : relative to the top, / between directories
 * @param      path  Where to put it : STG_MAX_PATH bytes
 *
 * @return     path
 */
const char *STGPath(const char *name,char *path) {
    if (*name == '!') {                                                             // (The host's own path : the PC's
        snprintf(path,STG_MAX_PATH,"%s",name[1] != '\0' ? name + 1 : "/");          // command line.)
        return path;
    }
    while (*name == '/') name++;
    snprintf(path,STG_MAX_PATH,"%s/%s",_STGRoot(),name);
    return path;
}

FILE *STGOpen(const char *name,const char *mode) {
    char path[STG_MAX_PATH];
    if (!available) return NULL;
    return fopen(STGPath(name,path),mode);
}

/**
 * @brief      Is there a file or directory with this name ?
 *
 * @param[in]  name   The name
 * @param      entry  If not NULL, filled in
 *
 * @return     true if there is.
 */
bool STGExists(const char *name,STGENTRY *entry) {
    char path[STG_MAX_PATH];
    struct stat info;
    if (!available || stat(STGPath(name,path),&info) != 0) return false;
    if (entry != NULL) {
        const char *last = strrchr(name,'/');
        snprintf(entry->name,STG_MAX_NAME,"%s",(last != NULL) ? last + 1 : name);
        entry->isDirectory = S_ISDIR(info.st_mode);
        entry->size = entry->isDirectory ? 0 : (uint32_t)info.st_size;
    }
    return true;
}

bool STGDelete(const char *name) {
    char path[STG_MAX_PATH];
    return available && remove(STGPath(name,path)) == 0;
}

bool STGRename(const char *oldName,const char *newName) {
    char oldPath[STG_MAX_PATH],newPath[STG_MAX_PATH];
    return available && rename(STGPath(oldName,oldPath),STGPath(newName,newPath)) == 0;
}

bool STGMakeDirectory(const char *name) {
    char path[STG_MAX_PATH];
    return available && MAKE_DIRECTORY(STGPath(name,path)) == 0;
}

bool STGRemoveDirectory(const char *name) {
    char path[STG_MAX_PATH];
    return available && rmdir(STGPath(name,path)) == 0;
}

/**
 * @brief      Open a directory to read its entries.
 *
 * @param[in]  name  The directory : "" is the top
 *
 * @return     It, or NULL if it can't be.
 */
STGDIRECTORY *STGOpenDirectory(const char *name) {
    if (!available) return NULL;
    STGDIRECTORY *d = calloc(1,sizeof(STGDIRECTORY));
    if (d == NULL) return NULL;
    STGPath(name,d->path);
    d->dir = opendir(d->path);
    if (d->dir == NULL) { free(d);return NULL; }
    return d;
}

/**
 * @brief      The next entry of a directory, leaving out . and ..
 *
 * @return     false when there are no more.
 */
bool STGReadDirectory(STGDIRECTORY *d,STGENTRY *entry) {
    struct dirent *e;
    while ((e = readdir(d->dir)) != NULL) {
        if (strcmp(e->d_name,".") == 0 || strcmp(e->d_name,"..") == 0) continue;
        char path[STG_MAX_PATH * 2];
        struct stat info;
        snprintf(path,sizeof(path),"%s/%s",d->path,e->d_name);
        snprintf(entry->name,STG_MAX_NAME,"%s",e->d_name);
        entry->isDirectory = false;entry->size = 0;
        if (stat(path,&info) == 0) {
            entry->isDirectory = S_ISDIR(info.st_mode);
            entry->size = entry->isDirectory ? 0 : (uint32_t)info.st_size;
        }
        return true;
    }
    return false;
}

void STGCloseDirectory(STGDIRECTORY *d) {
    if (d == NULL) return;
    closedir(d->dir);
    free(d);
}
