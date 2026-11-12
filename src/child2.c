#include "shared.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <semaphore.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define BUFF_SIZE 4096

int main(void) {
    sem_t *sem_buff_1 = sem_open("/sem_buff_1", 0);
    if (sem_buff_1 == SEM_FAILED) {
        perror("child2: sem_open");
        exit(EXIT_FAILURE);
    }
    sem_t *sem_buff_3 = sem_open("/sem_buff_3", 0);
    if (sem_buff_3 == SEM_FAILED) {
        perror("child2: sem_open");
        sem_close(sem_buff_1);
        exit(EXIT_FAILURE);
    }

    int shm_fd = shm_open("/shm_ipc", O_RDWR, 0);
    if (shm_fd == -1) {
        perror("child2: shm_open");
        sem_close(sem_buff_1);
        sem_close(sem_buff_3);
        exit(EXIT_FAILURE);
    }

    SharedMemory *shared_memory = mmap(NULL, sizeof(SharedMemory), PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);
    if (shared_memory == MAP_FAILED) {
        perror("child2: mmap");
        sem_close(sem_buff_1);
        sem_close(sem_buff_3);
        close(shm_fd);
        exit(EXIT_FAILURE);
    }

    if (close(shm_fd) == -1) {
        perror("child2: close");
        sem_close(sem_buff_1);
        sem_close(sem_buff_3);
        munmap(shared_memory, sizeof(SharedMemory));
        exit(EXIT_FAILURE);
    }

    while (true) {
        size_t i;
        sem_wait(sem_buff_3);

        if (shared_memory->EOF_3) {
            shared_memory->EOF_1 = true;
            shared_memory->len_1 = 0;
            sem_post(sem_buff_1);
            break;
        }

        for (i = 0; i < shared_memory->len_3; ++i) {
            if (isspace((unsigned char)shared_memory->buff_3[i])) {
                shared_memory->buff_1[i] = '_';
            } else {
                shared_memory->buff_1[i] = shared_memory->buff_3[i];
            }
        }

        shared_memory->len_1 = shared_memory->len_3;
        sem_post(sem_buff_1);
    }

    if (sem_close(sem_buff_1) == -1) {
        perror("child2: sem_close");
        sem_close(sem_buff_3);
        munmap(shared_memory, sizeof(SharedMemory));
        exit(EXIT_FAILURE);
    }
    if (sem_close(sem_buff_3) == -1) {
        perror("child2: sem_close");
        munmap(shared_memory, sizeof(SharedMemory));
        exit(EXIT_FAILURE);
    }
    if (munmap(shared_memory, sizeof(*shared_memory)) == -1) {
        perror("child2: munmap");
        exit(EXIT_FAILURE);
    }

    return EXIT_SUCCESS;
}
