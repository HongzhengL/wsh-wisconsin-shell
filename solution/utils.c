#include "utils.h"

#include <assert.h>
#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "wsh.h"

int CompareDirName(const void *dir_1_, const void *dir_2_) {
    return strcmp(*(const char **)dir_1_, *(const char **)dir_2_);
}

extern char cwd[MAXLINE];

int ListCurrDir(void) {
    const char *dir_name = ".";
    DIR *dir = opendir(dir_name);
    if (dir == NULL) {
        perror("opendir");
        return EXIT_FAILURE;
    }

    struct dirent *entry;
    char **entries = NULL;
    size_t cnt = 0;

    while ((entry = readdir(dir)) != NULL) {
        if (entry->d_name[0] == '.') {
            continue;
        }
        char **new_entries =
            (char **)realloc((void *)entries, (cnt + 1) * sizeof(char *));
        if (!new_entries) {
            for (size_t i = 0; i < cnt; i++) {
                free(entries[i]);
            }
            free((void *)entries);
            closedir(dir);
            NonRecoverableError("realloc failed");
        }
        entries = new_entries;
        entries[cnt] = strdup(entry->d_name);
        if (!entries[cnt]) {
            perror("strdup");
            for (size_t i = 0; i < cnt; i++) {
                free(entries[i]);
            }
            free((void *)entries);
            closedir(dir);
            return EXIT_FAILURE;
        }
        cnt++;
    }

    if (closedir(dir) == -1) {
        for (size_t i = 0; i < cnt; i++) {
            free(entries[i]);
        }
        free((void *)entries);
        perror("closedir");
        return EXIT_FAILURE;
    }

    if (cnt > 0) {
        qsort((void *)entries, cnt, sizeof(char *), CompareDirName);
    }

    for (size_t i = 0; i < cnt; i++) {
        printf("%s\n", entries[i]);
        free(entries[i]);
    }

    free((void *)entries);

    return EXIT_SUCCESS;
}

char *GetLocalVar(struct EnhancedLinkedList *list, char *token) {
    struct EnhancedLinkedList *curr = list->next_;
    while (curr != NULL) {
        if (strcmp(token, curr->key_) == 0) {
            return curr->val_;
        }
        curr = curr->next_;
    }
    return NULL;
}

bool NeedSubstitution(const char *command) {
    for (size_t i = 0; i < strlen(command); ++i) {
        if (command[i] == '$') {
            return true;
        }
    }
    return false;
}
