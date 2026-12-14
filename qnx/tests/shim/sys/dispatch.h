/* HOST TEST SHIM, see neutrino.h. */
#ifndef SHIM_SYS_DISPATCH_H
#define SHIM_SYS_DISPATCH_H

typedef struct {
    int chid;
} name_attach_t;

name_attach_t *name_attach(void *dpp, const char *path, unsigned flags);
int name_open(const char *name, int flags);
int name_close(int coid);

#endif
