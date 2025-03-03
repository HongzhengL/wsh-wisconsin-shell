#pragma once

#include <stdbool.h>

#include "wsh.h"

int CompareDirName(const void *dir_1_, const void *dir_2_);
int ListCurrDir(void);
char *GetLocalVar(struct EnhancedLinkedList *list, char *token);
bool NeedSubstitution(const char *command);