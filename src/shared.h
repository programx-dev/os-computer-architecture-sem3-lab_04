#pragma once

#include <stdbool.h>
#include <stddef.h>

#define BUFF_SIZE 4096

typedef struct {
    char buff_1[BUFF_SIZE];
    char buff_2[BUFF_SIZE];
    char buff_3[BUFF_SIZE];

    size_t len_1;
    size_t len_2;
    size_t len_3;

    bool EOF_1;
    bool EOF_2;
    bool EOF_3;
} SharedMemory;
