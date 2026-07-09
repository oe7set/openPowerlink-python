/**
 * @file    shm.c
 * @brief   POSIX shared-memory management for the POWERLINK daemon.
 */

#include "shm.h"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>

pl_shm_t* shm_create(void)
{
    int      fd;
    pl_shm_t* pShm;

    /* Create the object with world rw so an unprivileged client can attach
     * even though the daemon typically runs as root. The umask may still mask
     * bits, so we additionally fchmod() below. */
    fd = shm_open(PL_SHM_NAME, O_CREAT | O_RDWR, 0666);
    if (fd < 0)
    {
        fprintf(stderr, "shm_open(%s) failed: %s\n", PL_SHM_NAME, strerror(errno));
        return NULL;
    }

    if (fchmod(fd, 0666) != 0)
    {
        /* Non-fatal: log and continue. */
        fprintf(stderr, "fchmod(%s) failed: %s\n", PL_SHM_NAME, strerror(errno));
    }

    if (ftruncate(fd, (off_t)sizeof(pl_shm_t)) != 0)
    {
        fprintf(stderr, "ftruncate(%s) failed: %s\n", PL_SHM_NAME, strerror(errno));
        close(fd);
        return NULL;
    }

    pShm = (pl_shm_t*)mmap(NULL,
                           sizeof(pl_shm_t),
                           PROT_READ | PROT_WRITE,
                           MAP_SHARED,
                           fd,
                           0);
    close(fd); /* mapping stays valid after close */

    if (pShm == MAP_FAILED)
    {
        fprintf(stderr, "mmap(%s) failed: %s\n", PL_SHM_NAME, strerror(errno));
        return NULL;
    }

    /* Initialise: zero everything, then stamp identity fields. Clients only
     * trust the region once magic == PL_SHM_MAGIC. */
    memset(pShm, 0, sizeof(*pShm));
    pShm->version = PL_SHM_VERSION;
    __atomic_thread_fence(__ATOMIC_RELEASE);
    pShm->magic = PL_SHM_MAGIC;

    return pShm;
}

void shm_destroy(pl_shm_t* pShm)
{
    if (pShm != NULL)
    {
        /* Invalidate magic so late readers know the region is gone. */
        pShm->magic = 0;
        munmap(pShm, sizeof(pl_shm_t));
    }
    shm_unlink(PL_SHM_NAME);
}
