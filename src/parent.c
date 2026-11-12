#include "shared.h"
#include <errno.h>
#include <fcntl.h>
#include <semaphore.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define BUFF_SIZE 4096

#define INPUT_ERROR_EXIT_CODE 2
#define OUTPUT_ERROR_EXIT_CODE 3

int write_all(int fd, const char *buf, ssize_t count) {
    ssize_t total_written = 0;
    while (total_written < count) {
        ssize_t bytes_written = write(fd, buf + total_written, count - total_written);
        if (bytes_written == -1) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        total_written += bytes_written;
    }
    return 0;
}

int main(void) {
    sem_t *sem_buff_1 = sem_open("/sem_buff_1", O_CREAT | O_EXCL, 0600, 0);
    if (sem_buff_1 == SEM_FAILED) {
        perror("parent: sem_open");
        exit(EXIT_FAILURE);
    }
    sem_t *sem_buff_2 = sem_open("/sem_buff_2", O_CREAT | O_EXCL, 0600, 0);
    if (sem_buff_2 == SEM_FAILED) {
        perror("parent: sem_open");
        sem_close(sem_buff_1);
        sem_unlink("/sem_buff_1");
        exit(EXIT_FAILURE);
    }
    sem_t *sem_buff_3 = sem_open("/sem_buff_3", O_CREAT | O_EXCL, 0600, 0);
    if (sem_buff_3 == SEM_FAILED) {
        perror("parent: sem_open");
        sem_close(sem_buff_1);
        sem_unlink("/sem_buff_1");
        sem_close(sem_buff_2);
        sem_unlink("/sem_buff_2");
        exit(EXIT_FAILURE);
    }
    if (sem_close(sem_buff_3) == -1) {
        perror("parent: sem_close");
        sem_close(sem_buff_1);
        sem_unlink("/sem_buff_1");
        sem_close(sem_buff_2);
        sem_unlink("/sem_buff_2");
        sem_unlink("/sem_buff_3");
        exit(EXIT_FAILURE);
    }

    int shm_fd = shm_open("/shm_ipc", O_CREAT | O_RDWR | O_EXCL, 0600);
    if (shm_fd == -1) {
        perror("parent: shm_open");
        sem_close(sem_buff_1);
        sem_unlink("/sem_buff_1");
        sem_close(sem_buff_2);
        sem_unlink("/sem_buff_2");
        sem_unlink("/sem_buff_3");
        exit(EXIT_FAILURE);
    }

    if (ftruncate(shm_fd, sizeof(SharedMemory)) == -1) {
        perror("parent: ftruncate");
        shm_unlink("/shm_ipc");
        sem_close(sem_buff_1);
        sem_unlink("/sem_buff_1");
        sem_close(sem_buff_2);
        sem_unlink("/sem_buff_2");
        sem_unlink("/sem_buff_3");
        exit(EXIT_FAILURE);
    }

    SharedMemory *shared_memory = mmap(NULL, sizeof(SharedMemory), PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);

    if (shared_memory == MAP_FAILED) {
        perror("parent: mmap");
        shm_unlink("/shm_ipc");
        sem_close(sem_buff_1);
        sem_unlink("/sem_buff_1");
        sem_close(sem_buff_2);
        sem_unlink("/sem_buff_2");
        sem_unlink("/sem_buff_3");
        exit(EXIT_FAILURE);
    }

    if (close(shm_fd) == -1) {
        perror("parent: close");
        shm_unlink("/shm_ipc");
        munmap(shared_memory, sizeof(SharedMemory));
        sem_close(sem_buff_1);
        sem_unlink("/sem_buff_1");
        sem_close(sem_buff_2);
        sem_unlink("/sem_buff_2");
        sem_unlink("/sem_buff_3");
        exit(EXIT_FAILURE);
    }

    shared_memory->EOF_1 = false;
    shared_memory->EOF_2 = false;
    shared_memory->EOF_3 = false;
    shared_memory->len_1 = 0;
    shared_memory->len_2 = 0;
    shared_memory->len_3 = 0;

    pid_t pid_child1 = fork();
    if (pid_child1 == -1) {
        perror("parent: fork");
        sem_close(sem_buff_1);
        sem_unlink("/sem_buff_1");
        sem_close(sem_buff_2);
        sem_unlink("/sem_buff_2");
        sem_unlink("/sem_buff_3");
        shm_unlink("/shm_ipc");
        munmap(shared_memory, sizeof(SharedMemory));
        exit(EXIT_FAILURE);
    }
    if (pid_child1 == 0) {
        execl("./child1", "child1", NULL);

        perror("child1: execl");
        sem_close(sem_buff_1);
        sem_close(sem_buff_2);
        munmap(shared_memory, sizeof(SharedMemory));
        exit(EXIT_FAILURE);
    }

    pid_t pid_child2 = fork();
    if (pid_child2 == -1) {
        perror("parent: fork");
        sem_close(sem_buff_1);
        sem_unlink("/sem_buff_1");
        sem_close(sem_buff_2);
        sem_unlink("/sem_buff_2");
        sem_unlink("/sem_buff_3");
        shm_unlink("/shm_ipc");
        munmap(shared_memory, sizeof(SharedMemory));

        kill(pid_child1, SIGTERM);
        while (waitpid(pid_child1, NULL, 0) == -1) {
            if (errno == EINTR) {
                continue;
            }
            perror("parent: waitpid");
            break;
        }
        exit(EXIT_FAILURE);
    }
    if (pid_child2 == 0) {
        execl("./child2", "child2", NULL);

        perror("child2: execl");
        sem_close(sem_buff_1);
        sem_close(sem_buff_2);
        munmap(shared_memory, sizeof(SharedMemory));

        exit(EXIT_FAILURE);
    }

    ssize_t bytes_read = 0;
    int parent_error = EXIT_SUCCESS;
    int child_1_error = EXIT_SUCCESS;
    int child_2_error = EXIT_SUCCESS;

    while (true) {
        bytes_read = read(STDIN_FILENO, shared_memory->buff_2, BUFF_SIZE);

        if (bytes_read == 0) {
            shared_memory->EOF_2 = true;
        }
        if (bytes_read == -1) {
            if (errno == EINTR) {
                continue;
            }
            perror("parent: read");
            parent_error = INPUT_ERROR_EXIT_CODE;
            break;
        }

        shared_memory->len_2 = bytes_read;
        sem_post(sem_buff_2);

        sem_wait(sem_buff_1);
        if (shared_memory->EOF_1) {
            break;
        }

        if (write_all(STDOUT_FILENO, shared_memory->buff_1, shared_memory->len_1) == -1) {
            perror("parent: write");
            parent_error = OUTPUT_ERROR_EXIT_CODE;
            break;
        }
    }

    if (parent_error != EXIT_SUCCESS) {
        kill(pid_child1, SIGTERM);
        kill(pid_child2, SIGTERM);
    }

    int status_child_1 = 0;
    int status_child_2 = 0;
    pid_t res_wait_child_1;
    pid_t res_wait_child_2;

    while ((res_wait_child_1 = waitpid(pid_child1, &status_child_1, 0)) == -1) {
        if (errno == EINTR) {
            continue;
        }
        perror("parent: waitpid");
        child_1_error = EXIT_FAILURE;
        break;
    }
    if (res_wait_child_1 > 0) {
        if (WIFEXITED(status_child_1) && WEXITSTATUS(status_child_1) != 0) {
            fprintf(stderr, "parent: child1 exited with status: %d\n", WEXITSTATUS(status_child_1));
            child_1_error = EXIT_FAILURE;
        } else if (WIFSIGNALED(status_child_1)) {
            fprintf(stderr, "parent: child1 killed by signal: %d\n", WTERMSIG(status_child_1));
            child_1_error = EXIT_FAILURE;
        }
    }

    while ((res_wait_child_2 = waitpid(pid_child2, &status_child_2, 0)) == -1) {
        if (errno == EINTR) {
            continue;
        }
        perror("parent: waitpid");
        child_2_error = EXIT_FAILURE;
        break;
    }
    if (res_wait_child_2 > 0) {
        if (WIFEXITED(status_child_2) && WEXITSTATUS(status_child_2) != 0) {
            fprintf(stderr, "parent: child2 exited with status: %d\n", WEXITSTATUS(status_child_2));
            child_2_error = EXIT_FAILURE;
        } else if (WIFSIGNALED(status_child_2)) {
            fprintf(stderr, "parent: child2 killed by signal: %d\n", WTERMSIG(status_child_2));
            child_2_error = EXIT_FAILURE;
        }
    }

    if (sem_close(sem_buff_1) == -1) {
        perror("parent: sem_close");
        parent_error = EXIT_FAILURE;
    }
    if (sem_close(sem_buff_2) == -1) {
        perror("parent: sem_close");
        parent_error = EXIT_FAILURE;
    }
    if (sem_unlink("/sem_buff_1") == -1) {
        perror("parent: sem_unlink");
        parent_error = EXIT_FAILURE;
    }
    if (sem_unlink("/sem_buff_2") == -1) {
        perror("parent: sem_unlink");
        parent_error = EXIT_FAILURE;
    }
    if (sem_unlink("/sem_buff_3") == -1) {
        perror("parent: sem_unlink");
        parent_error = EXIT_FAILURE;
    }

    if (munmap(shared_memory, sizeof(*shared_memory)) == -1) {
        perror("parent: munmap");
        parent_error = EXIT_FAILURE;
    }
    if (shm_unlink("/shm_ipc") == -1) {
        perror("parent: shm_unlink");
        parent_error = EXIT_FAILURE;
    }

    if (parent_error == EXIT_SUCCESS && child_1_error == EXIT_SUCCESS && child_2_error == EXIT_SUCCESS) {
        return EXIT_SUCCESS;
    }

    return EXIT_FAILURE;
}
